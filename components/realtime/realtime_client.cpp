#include "realtime_client.h"

#include <cstdio>
#include <cstring>

#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <mbedtls/base64.h>

#include "realtime_json.h"

namespace realtime {

static const char *const TAG = "realtime.client";

static constexpr uint32_t MIC_RING_SECONDS = 4;      // covers connecting
static constexpr uint32_t CHUNKS_PER_SECOND = 25;    // 40 ms of audio per event
static constexpr size_t PCM_SAMPLES = REPLY_RATE / CHUNKS_PER_SECOND + 64;
static constexpr size_t REPLY_RING_BYTES = 3 * 1024 * 1024;  // a minute of reply
static constexpr size_t FRAME_BYTES = 4096;          // one chunk in base64, with its envelope
static constexpr size_t MESSAGE_BYTES = 256 * 1024;  // the largest server event taken
static constexpr size_t BASE64_PIECE = 4096;         // characters decoded at a time, a multiple of 4

static const char APPEND_HEAD[] = "{\"type\":\"input_audio_buffer.append\",\"audio\":\"";
static const char APPEND_TAIL[] = "\"}";

bool Client::setup(uint32_t mic_rate) {
  // This library's error for a request it could not write prints the request, API key and all.
  esp_log_level_set("transport_ws", ESP_LOG_NONE);
  if (!this->converter_.setup(mic_rate, REPLY_RATE))
    return false;
  this->chunk_bytes_ = mic_rate / CHUNKS_PER_SECOND * sizeof(int16_t);
  if (!this->mic_.setup(MIC_RING_SECONDS * mic_rate * sizeof(int16_t)) || !this->reply_.setup(REPLY_RING_BYTES))
    return false;
  this->events_ = xQueueCreate(16, sizeof(Event));
  this->target_lock_ = xSemaphoreCreateMutex();
  this->message_ = static_cast<char *>(heap_caps_malloc(MESSAGE_BYTES + 1, MALLOC_CAP_SPIRAM));
  this->frame_ = static_cast<char *>(heap_caps_malloc(FRAME_BYTES, MALLOC_CAP_SPIRAM));
  this->pcm_ = static_cast<int16_t *>(heap_caps_malloc(PCM_SAMPLES * sizeof(int16_t), MALLOC_CAP_SPIRAM));
  this->mic_chunk_ = static_cast<uint8_t *>(heap_caps_malloc(this->chunk_bytes_, MALLOC_CAP_SPIRAM));
  this->decoded_ = static_cast<uint8_t *>(heap_caps_malloc(BASE64_PIECE / 4 * 3, MALLOC_CAP_SPIRAM));
  if (this->events_ == nullptr || this->target_lock_ == nullptr || this->message_ == nullptr || this->frame_ == nullptr ||
      this->pcm_ == nullptr || this->mic_chunk_ == nullptr || this->decoded_ == nullptr)
    return false;
  return xTaskCreate(&Client::task, "rt_client", 8192, this, 5, nullptr) == pdPASS;
}

void Client::connect(const Target &target) {
  xQueueReset(this->events_);
  this->sent_ = 0;
  this->dropped_ = 0;
  this->oversize_ = 0;
  this->convert_us_ = 0;
  this->reply_bytes_ = 0;
  xSemaphoreTake(this->target_lock_, portMAX_DELAY);
  this->next_target_ = target;
  xSemaphoreGive(this->target_lock_);
  this->mic_starts_at_ = this->mic_.mark();
  this->wanted_ = ++this->turns_;
}

void Client::close() { this->wanted_ = 0; }

void Client::push_audio(const uint8_t *pcm, size_t len) {
  if (!this->mic_.write(pcm, len))
    this->dropped_ += len;
}

bool Client::poll(Event &event) {
  while (xQueueReceive(this->events_, &event, 0) == pdTRUE) {
    if (event.turn == this->wanted_)
      return true;
  }
  return false;
}

bool Client::reply_ready() {
  const uint32_t wanted = this->wanted_;
  if (wanted == 0 || this->current_ != wanted)
    return false;
  this->reply_.skip_to(this->reply_starts_at_);  // an earlier turn's
  return true;
}

size_t Client::read_reply(uint8_t *out, size_t room) {
  return this->reply_ready() ? this->reply_.read(out, room) : 0;
}

size_t Client::reply_waiting() { return this->reply_ready() ? this->reply_.waiting() : 0; }

Stats Client::stats() const {
  return {this->sent_.load(), this->dropped_.load(), this->oversize_.load(), this->convert_us_.load() / 1000,
          this->reply_bytes_.load()};
}

// Decodes the delta of the audio event in message_ into the reply buffer. Runs on the WebSocket's task and
// waits there for room, which holds the server back, until the owner asks for another connection or none.
void Client::store_reply() {
  char *audio = const_cast<char *>(string_value(this->message_, "\"delta\""));
  if (audio == nullptr)
    return;
  size_t len = 0;
  for (const char *p = audio; *p != '\0' && *p != '"'; p++) {
    if (*p != '\\')  // JSON may write base64's / as \/
      audio[len++] = *p;
  }
  for (size_t at = 0; at < len; at += BASE64_PIECE) {
    const size_t piece = len - at < BASE64_PIECE ? len - at : BASE64_PIECE;
    size_t bytes = 0;
    if (mbedtls_base64_decode(this->decoded_, BASE64_PIECE / 4 * 3, &bytes,
                              reinterpret_cast<const unsigned char *>(audio + at), piece) != 0)
      return;
    while (!this->reply_.write(this->decoded_, bytes)) {
      if (this->wanted_ != this->current_)
        return;  // nobody will read it
      vTaskDelay(pdMS_TO_TICKS(20));
    }
    this->reply_bytes_ += bytes;
  }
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
    case WEBSOCKET_EVENT_CLOSED: {
      self->connected_ = false;
      const auto &error = static_cast<const esp_websocket_event_data_t *>(data)->error_handle;
      char why[128];
      std::snprintf(why, sizeof(why), "%s, error type %d, socket errno %d, close code %d, HTTP status %d",
                    id == WEBSOCKET_EVENT_CLOSED ? "closed" : "disconnected", static_cast<int>(error.error_type),
                    error.esp_transport_sock_errno, self->close_code_.load(), error.esp_ws_handshake_status_code);
      self->emit(EventKind::DISCONNECTED, why);
      break;
    }
    case WEBSOCKET_EVENT_DATA:
      self->on_data(static_cast<const esp_websocket_event_data_t *>(data));
      break;
    default:
      break;
  }
}

void Client::on_data(const esp_websocket_event_data_t *data) {
  if (data->op_code == 0x8 && data->data_len >= 2)
    this->close_code_ = static_cast<uint8_t>(data->data_ptr[0]) << 8 | static_cast<uint8_t>(data->data_ptr[1]);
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
  if (string_is(type, "response.output_audio.delta")) {
    this->store_reply();
  } else if (string_is(type, "input_audio_buffer.speech_started")) {
    this->emit(EventKind::SPEECH_STARTED);
  } else if (string_is(type, "input_audio_buffer.speech_stopped")) {
    this->emit(EventKind::SPEECH_STOPPED);
  } else if (string_is(type, "conversation.item.input_audio_transcription.completed")) {
    this->emit(EventKind::USER_TRANSCRIPT, string_value(this->message_, "\"transcript\""));
  } else if (string_is(type, "response.output_audio_transcript.done")) {
    this->emit(EventKind::ASSISTANT_TRANSCRIPT, string_value(this->message_, "\"transcript\""));
  } else if (string_is(type, "response.done")) {
    if (has_value(this->message_, "\"status\"", "failed")) {
      const char *why = string_value(this->message_, "\"message\"");
      this->emit(EventKind::ERROR, why != nullptr ? why : string_value(this->message_, "\"code\""));
    } else {
      this->emit(EventKind::RESPONSE_DONE);
    }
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
  // no connection writes now: what the next one writes starts here
  this->reply_starts_at_ = this->reply_.mark();
  this->current_ = turn;
  if (turn == 0)
    return;

  this->mic_.skip_to(this->mic_starts_at_);  // what is left of earlier turns goes
  this->converter_.reset();
  this->configured_ = false;
  this->close_code_ = 0;

  esp_websocket_client_config_t config = {};
  xSemaphoreTake(this->target_lock_, portMAX_DELAY);
  this->target_ = this->next_target_;
  xSemaphoreGive(this->target_lock_);
  config.uri = this->target_.url.c_str();
  if (!this->target_.headers.empty())
    config.headers = this->target_.headers.c_str();
  config.crt_bundle_attach = esp_crt_bundle_attach;  // for wss://
  config.buffer_size = 4096;
  config.task_stack = 6144;
  config.disable_auto_reconnect = true;  // a session that dropped has lost its conversation
  config.network_timeout_ms = 5000;  // under the owner's wait for CONNECTED
  config.ping_interval_sec = 15;
  // A late pong is no reason to drop: it comes behind the reply audio not yet read. The owner's timeouts cover a
  // silent server.
  config.disable_pingpong_discon = true;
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
    const std::string &update = this->target_.session_update;
    this->configured_ = this->send_text(update.data(), update.size());
    return;
  }
  const size_t len = this->mic_.read(this->mic_chunk_, this->chunk_bytes_);
  if (len == 0)
    return;
  const int64_t started = esp_timer_get_time();
  const size_t samples = this->converter_.convert(reinterpret_cast<const int16_t *>(this->mic_chunk_),
                                                  len / sizeof(int16_t), this->pcm_, PCM_SAMPLES);
  this->convert_us_ += esp_timer_get_time() - started;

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
    // catch up without pausing while more than a chunk waits
    vTaskDelay(self->connected_ && self->mic_.waiting() >= self->chunk_bytes_ ? 1 : pdMS_TO_TICKS(10));
  }
}

}  // namespace realtime
