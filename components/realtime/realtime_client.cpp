#include "realtime_client.h"

#include <cstring>

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/idf_additions.h>
#include <mbedtls/base64.h>

#include "realtime_json.h"

namespace realtime {

static const char *const TAG = "realtime.client";

static constexpr uint32_t SERVER_RATE = 24000;       // the PCM rate the Realtime spec takes
static constexpr uint32_t MIC_RING_SECONDS = 4;      // covers connecting
static constexpr uint32_t CHUNKS_PER_SECOND = 25;    // 40 ms of audio per event
static constexpr size_t PCM_SAMPLES = SERVER_RATE / CHUNKS_PER_SECOND + 64;
static constexpr size_t FRAME_BYTES = 4096;          // one chunk in base64, with its envelope
static constexpr size_t MESSAGE_BYTES = 256 * 1024;  // the largest server event taken

static const char SESSION_UPDATE[] =
    "{\"type\":\"session.update\",\"session\":{\"type\":\"realtime\","
    "\"audio\":{\"input\":{\"format\":{\"type\":\"audio/pcm\",\"rate\":24000}}}}}";
static const char APPEND_HEAD[] = "{\"type\":\"input_audio_buffer.append\",\"audio\":\"";
static const char APPEND_TAIL[] = "\"}";

bool Client::setup(uint32_t mic_rate) {
  if (!this->converter_.setup(mic_rate, SERVER_RATE))
    return false;
  this->chunk_bytes_ = mic_rate / CHUNKS_PER_SECOND * sizeof(int16_t);
  this->mic_ring_ = xRingbufferCreateWithCaps(MIC_RING_SECONDS * mic_rate * sizeof(int16_t), RINGBUF_TYPE_BYTEBUF,
                                              MALLOC_CAP_SPIRAM);
  this->events_ = xQueueCreate(16, sizeof(Event));
  this->message_ = static_cast<char *>(heap_caps_malloc(MESSAGE_BYTES + 1, MALLOC_CAP_SPIRAM));
  this->frame_ = static_cast<char *>(heap_caps_malloc(FRAME_BYTES, MALLOC_CAP_SPIRAM));
  this->pcm_ = static_cast<int16_t *>(heap_caps_malloc(PCM_SAMPLES * sizeof(int16_t), MALLOC_CAP_SPIRAM));
  if (this->mic_ring_ == nullptr || this->events_ == nullptr || this->message_ == nullptr || this->frame_ == nullptr ||
      this->pcm_ == nullptr)
    return false;
  return xTaskCreate(&Client::task, "rt_client", 8192, this, 5, nullptr) == pdPASS;
}

void Client::connect(const char *url) {
  xQueueReset(this->events_);
  this->sent_ = 0;
  this->dropped_ = 0;
  this->oversize_ = 0;
  this->convert_us_ = 0;
  this->url_ = url;
  this->turn_starts_at_ = this->pushed_.load();
  this->wanted_ = ++this->turns_;
}

void Client::close() { this->wanted_ = 0; }

void Client::push_audio(const uint8_t *pcm, size_t len) {
  if (xRingbufferSend(this->mic_ring_, pcm, len, 0) == pdTRUE)
    this->pushed_ += len;
  else
    this->dropped_ += len;
}

bool Client::poll(Event &event) {
  while (xQueueReceive(this->events_, &event, 0) == pdTRUE) {
    if (event.turn == this->wanted_)
      return true;
  }
  return false;
}

Stats Client::stats() const {
  return {this->sent_.load(), this->dropped_.load(), this->oversize_.load(), this->convert_us_.load() / 1000};
}

void Client::emit(EventKind kind, const char *value) {
  Event event;
  event.kind = kind;
  event.turn = this->current_;
  copy_string(value, event.text, sizeof(event.text));
  xQueueSend(this->events_, &event, 0);
}

void Client::on_ws_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
  auto *self = static_cast<Client *>(arg);
  switch (id) {
    case WEBSOCKET_EVENT_CONNECTED:
      self->connected_ = true;
      self->emit(EventKind::CONNECTED);
      break;
    case WEBSOCKET_EVENT_DISCONNECTED:
    case WEBSOCKET_EVENT_CLOSED:
      self->connected_ = false;
      self->emit(EventKind::DISCONNECTED);
      break;
    case WEBSOCKET_EVENT_DATA:
      self->on_data(static_cast<const esp_websocket_event_data_t *>(data));
      break;
    default:
      break;
  }
}

void Client::on_data(const esp_websocket_event_data_t *data) {
  if (data->op_code > 0x1)  // ping, pong or close
    return;
  if (data->payload_len <= 0)
    return;
  if (static_cast<size_t>(data->payload_len) > MESSAGE_BYTES) {
    if (data->payload_offset == 0) {
      this->oversize_++;
      ESP_LOGW(TAG, "Skipping a server event of %d bytes", data->payload_len);
    }
    return;
  }
  std::memcpy(this->message_ + data->payload_offset, data->data_ptr, data->data_len);
  if (data->payload_offset + data->data_len < data->payload_len)
    return;  // the rest is still coming
  this->message_[data->payload_len] = '\0';
  this->on_message();
}

void Client::on_message() {
  const char *type = string_value(this->message_, "\"type\"");
  if (string_is(type, "input_audio_buffer.speech_started")) {
    this->emit(EventKind::SPEECH_STARTED);
  } else if (string_is(type, "input_audio_buffer.speech_stopped")) {
    this->emit(EventKind::SPEECH_STOPPED);
  } else if (string_is(type, "conversation.item.input_audio_transcription.completed")) {
    this->emit(EventKind::USER_TRANSCRIPT, string_value(this->message_, "\"transcript\""));
  } else if (string_is(type, "response.output_audio_transcript.done")) {
    this->emit(EventKind::ASSISTANT_TRANSCRIPT, string_value(this->message_, "\"transcript\""));
  } else if (string_is(type, "response.done")) {
    this->emit(EventKind::RESPONSE_DONE);
  } else if (string_is(type, "error") || string_is(type, "conversation.item.input_audio_transcription.failed")) {
    this->emit(EventKind::ERROR, string_value(this->message_, "\"message\""));
  }
}

// Closes the connection there is and opens the one for turn, if it is not 0.
void Client::switch_to(uint32_t turn) {
  if (this->ws_ != nullptr) {
    esp_websocket_client_destroy(this->ws_);  // stops it first; its events still carry the old turn
    this->ws_ = nullptr;
  }
  this->connected_ = false;
  this->current_ = turn;
  if (turn == 0)
    return;

  // what is left of earlier turns goes
  const uint32_t starts_at = this->turn_starts_at_;
  while (static_cast<int32_t>(starts_at - this->taken_) > 0) {
    size_t len = 0;
    void *stale = xRingbufferReceiveUpTo(this->mic_ring_, &len, 0, starts_at - this->taken_);
    if (stale == nullptr)
      break;
    vRingbufferReturnItem(this->mic_ring_, stale);
    this->taken_ += len;
  }
  this->converter_.reset();
  this->configured_ = false;

  esp_websocket_client_config_t config = {};
  config.uri = this->url_;
  config.buffer_size = 4096;
  config.task_stack = 6144;
  config.disable_auto_reconnect = true;  // a session that dropped has lost its conversation
  config.network_timeout_ms = 5000;  // under the owner's wait for CONNECTED
  config.ping_interval_sec = 15;
  config.pingpong_timeout_sec = 25;
  this->ws_ = esp_websocket_client_init(&config);
  if (this->ws_ != nullptr) {
    esp_websocket_register_events(this->ws_, WEBSOCKET_EVENT_ANY, &Client::on_ws_event, this);
    if (esp_websocket_client_start(this->ws_) == ESP_OK)
      return;
  }
  this->emit(EventKind::DISCONNECTED);
}

bool Client::send_text(const char *text, size_t len) {
  return esp_websocket_client_send_text(this->ws_, text, len, pdMS_TO_TICKS(1000)) == static_cast<int>(len);
}

// Sends the next thing waiting: the session's settings first, then audio in order.
void Client::send_next() {
  if (!this->connected_ || this->ws_ == nullptr)
    return;
  if (!this->configured_) {
    this->configured_ = this->send_text(SESSION_UPDATE, sizeof(SESSION_UPDATE) - 1);
    return;
  }
  size_t len = 0;
  auto *mic = static_cast<int16_t *>(xRingbufferReceiveUpTo(this->mic_ring_, &len, 0, this->chunk_bytes_));
  if (mic == nullptr)
    return;
  const int64_t started = esp_timer_get_time();
  const size_t samples = this->converter_.convert(mic, len / sizeof(int16_t), this->pcm_, PCM_SAMPLES);
  this->convert_us_ += esp_timer_get_time() - started;
  vRingbufferReturnItem(this->mic_ring_, mic);
  this->taken_ += len;

  const size_t head = sizeof(APPEND_HEAD) - 1, tail = sizeof(APPEND_TAIL) - 1;
  std::memcpy(this->frame_, APPEND_HEAD, head);
  size_t encoded = 0;
  if (mbedtls_base64_encode(reinterpret_cast<unsigned char *>(this->frame_ + head), FRAME_BYTES - head - tail,
                            &encoded, reinterpret_cast<const unsigned char *>(this->pcm_),
                            samples * sizeof(int16_t)) != 0) {
    this->dropped_ += len;
    return;
  }
  std::memcpy(this->frame_ + head + encoded, APPEND_TAIL, tail);
  if (this->send_text(this->frame_, head + encoded + tail))
    this->sent_ += len;
  else
    this->dropped_ += len;
}

void Client::task(void *arg) {
  auto *self = static_cast<Client *>(arg);
  while (true) {
    const uint32_t wanted = self->wanted_;
    if (wanted != self->current_)
      self->switch_to(wanted);
    else
      self->send_next();
    UBaseType_t waiting = 0;
    vRingbufferGetInfo(self->mic_ring_, nullptr, nullptr, nullptr, nullptr, &waiting);
    // catch up without pausing while more than a chunk waits
    vTaskDelay(self->connected_ && waiting >= self->chunk_bytes_ ? 1 : pdMS_TO_TICKS(10));
  }
}

}  // namespace realtime
