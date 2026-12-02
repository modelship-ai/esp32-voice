#include "realtime_client.h"

#include <cstring>

#include <esp_heap_caps.h>
#include <freertos/idf_additions.h>
#include <mbedtls/base64.h>

#include "realtime_json.h"

namespace realtime {

static constexpr size_t MIC_RING_BYTES = 128 * 1024;  // 4 s at 16 kHz, covers connecting
static constexpr size_t MIC_CHUNK_BYTES = 1280;       // 40 ms
static constexpr size_t MESSAGE_BYTES = 64 * 1024;    // a half-second audio delta is about 32 KB
static constexpr size_t FRAME_BYTES = 2048;

static const char SESSION_UPDATE[] =
    "{\"type\":\"session.update\",\"session\":{\"type\":\"realtime\","
    "\"audio\":{\"input\":{\"format\":{\"type\":\"audio/pcm\",\"rate\":16000}}}}}";
static const char APPEND_HEAD[] = "{\"type\":\"input_audio_buffer.append\",\"audio\":\"";
static const char APPEND_TAIL[] = "\"}";

bool Client::setup() {
  this->mic_ring_ = xRingbufferCreateWithCaps(MIC_RING_BYTES, RINGBUF_TYPE_BYTEBUF, MALLOC_CAP_SPIRAM);
  this->events_ = xQueueCreate(16, sizeof(Event));
  this->lock_ = xSemaphoreCreateMutex();
  this->message_ = static_cast<char *>(heap_caps_malloc(MESSAGE_BYTES + 1, MALLOC_CAP_SPIRAM));
  this->frame_ = static_cast<char *>(heap_caps_malloc(FRAME_BYTES, MALLOC_CAP_SPIRAM));
  if (this->mic_ring_ == nullptr || this->events_ == nullptr || this->lock_ == nullptr || this->message_ == nullptr ||
      this->frame_ == nullptr)
    return false;
  return xTaskCreate(&Client::sender_task, "rt_send", 6144, this, 5, nullptr) == pdPASS;
}

bool Client::connect(const char *url) {
  this->close();
  xSemaphoreTake(this->lock_, portMAX_DELAY);
  size_t len = 0;
  while (void *stale = xRingbufferReceiveUpTo(this->mic_ring_, &len, 0, MIC_RING_BYTES))
    vRingbufferReturnItem(this->mic_ring_, stale);
  xQueueReset(this->events_);
  this->dropped_ = 0;
  this->sent_ = 0;
  this->configured_ = false;

  esp_websocket_client_config_t config = {};
  config.uri = url;
  config.buffer_size = 4096;
  config.task_stack = 6144;
  config.disable_auto_reconnect = true;  // a session that dropped has lost its conversation
  config.network_timeout_ms = 5000;  // under the owner's wait for CONNECTED
  config.ping_interval_sec = 15;
  config.pingpong_timeout_sec = 25;
  this->ws_ = esp_websocket_client_init(&config);
  bool started = false;
  if (this->ws_ != nullptr) {
    esp_websocket_register_events(this->ws_, WEBSOCKET_EVENT_ANY, &Client::on_ws_event, this);
    started = esp_websocket_client_start(this->ws_) == ESP_OK;
  }
  xSemaphoreGive(this->lock_);
  if (!started)
    this->close();
  return started;
}

void Client::close() {
  this->connected_ = false;
  xSemaphoreTake(this->lock_, portMAX_DELAY);
  if (this->ws_ != nullptr) {
    esp_websocket_client_destroy(this->ws_);  // stops it first
    this->ws_ = nullptr;
  }
  xSemaphoreGive(this->lock_);
}

void Client::push_audio(const uint8_t *pcm, size_t len) {
  if (xRingbufferSend(this->mic_ring_, pcm, len, 0) != pdTRUE)
    this->dropped_ += len;
}

bool Client::poll(Event &event) { return xQueueReceive(this->events_, &event, 0) == pdTRUE; }

void Client::emit(EventKind kind, const char *value) {
  Event event;
  event.kind = kind;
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
  if (data->payload_len <= 0 || static_cast<size_t>(data->payload_len) > MESSAGE_BYTES)
    return;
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

bool Client::send_text(const char *text, size_t len) {
  return esp_websocket_client_send_text(this->ws_, text, len, pdMS_TO_TICKS(1000)) == static_cast<int>(len);
}

// Sends the next thing waiting: the session's settings first, then audio in order. Holds lock_.
void Client::send_next() {
  if (!this->connected_ || this->ws_ == nullptr)
    return;
  if (!this->configured_) {
    this->configured_ = this->send_text(SESSION_UPDATE, sizeof(SESSION_UPDATE) - 1);
    return;
  }
  size_t len = 0;
  auto *pcm = static_cast<uint8_t *>(xRingbufferReceiveUpTo(this->mic_ring_, &len, 0, MIC_CHUNK_BYTES));
  if (pcm == nullptr)
    return;
  const size_t head = sizeof(APPEND_HEAD) - 1, tail = sizeof(APPEND_TAIL) - 1;
  std::memcpy(this->frame_, APPEND_HEAD, head);
  size_t encoded = 0;
  const int failed = mbedtls_base64_encode(reinterpret_cast<unsigned char *>(this->frame_ + head),
                                           FRAME_BYTES - head - tail, &encoded, pcm, len);
  vRingbufferReturnItem(this->mic_ring_, pcm);
  if (failed != 0)
    return;
  std::memcpy(this->frame_ + head + encoded, APPEND_TAIL, tail);
  if (this->send_text(this->frame_, head + encoded + tail))
    this->sent_ += len;
  else
    this->dropped_ += len;
}

void Client::sender_task(void *arg) {
  auto *self = static_cast<Client *>(arg);
  while (true) {
    xSemaphoreTake(self->lock_, portMAX_DELAY);
    self->send_next();
    xSemaphoreGive(self->lock_);
    UBaseType_t waiting = 0;
    vRingbufferGetInfo(self->mic_ring_, nullptr, nullptr, nullptr, nullptr, &waiting);
    // catch up without pausing while more than a chunk waits
    vTaskDelay(self->connected_ && waiting >= MIC_CHUNK_BYTES ? 1 : pdMS_TO_TICKS(10));
  }
}

}  // namespace realtime
