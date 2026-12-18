#include "connection.h"

#include <cstdio>
#include <cstring>

#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>

namespace realtime {

static const char *const TAG = "realtime.connection";

static constexpr size_t MESSAGE_BYTES = 256 * 1024;  // the largest server event taken
// A send that can't finish in this long drops the connection: the library aborts it. lwIP resends a lost packet
// after 1.5 s at first, so a shorter wait drops connections TCP would have recovered.
static constexpr uint32_t SEND_MS = 10000;

static uint32_t now_ms() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }

bool Connection::setup(Listener *listener) {
  // This library's error for a request it could not write prints the request, API key and all.
  esp_log_level_set("transport_ws", ESP_LOG_NONE);
  this->listener_ = listener;
  this->message_ = static_cast<char *>(heap_caps_malloc(MESSAGE_BYTES + 1, MALLOC_CAP_SPIRAM));
  return this->message_ != nullptr;
}

void Connection::open(const Target &target) {
  this->close_code_ = 0;
  esp_websocket_client_config_t config = {};
  config.uri = target.url.c_str();
  if (!target.headers.empty())
    config.headers = target.headers.c_str();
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
    esp_websocket_register_events(this->ws_, WEBSOCKET_EVENT_ANY, &Connection::on_event, this);
    if (esp_websocket_client_start(this->ws_) == ESP_OK)
      return;
  }
  this->listener_->on_closed("the connection could not be started");
}

void Connection::close() {
  if (this->ws_ != nullptr) {
    esp_websocket_client_destroy(this->ws_);  // stops it first
    this->ws_ = nullptr;
  }
  this->connected_ = false;
}

bool Connection::send(const char *text, size_t len) {
  if (this->ws_ == nullptr)
    return false;
  return esp_websocket_client_send_text(this->ws_, text, len, pdMS_TO_TICKS(SEND_MS)) == static_cast<int>(len);
}

uint32_t Connection::quiet_ms() const { return now_ms() - this->heard_at_ms_.load(); }

void Connection::restart_quiet() { this->heard_at_ms_ = now_ms(); }

void Connection::on_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
  auto *self = static_cast<Connection *>(arg);
  switch (id) {
    case WEBSOCKET_EVENT_CONNECTED:
      self->connected_ = true;
      self->restart_quiet();
      self->listener_->on_open();
      break;
    case WEBSOCKET_EVENT_DISCONNECTED:
    case WEBSOCKET_EVENT_CLOSED: {
      self->connected_ = false;
      const auto &error = static_cast<const esp_websocket_event_data_t *>(data)->error_handle;
      char why[128];
      std::snprintf(why, sizeof(why), "%s, error type %d, socket errno %d, close code %d, HTTP status %d",
                    id == WEBSOCKET_EVENT_CLOSED ? "closed" : "disconnected", static_cast<int>(error.error_type),
                    error.esp_transport_sock_errno, self->close_code_.load(), error.esp_ws_handshake_status_code);
      self->listener_->on_closed(why);
      break;
    }
    case WEBSOCKET_EVENT_DATA:
      self->on_data(static_cast<const esp_websocket_event_data_t *>(data));
      break;
    default:
      break;
  }
}

void Connection::on_data(const esp_websocket_event_data_t *data) {
  this->restart_quiet();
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
  this->listener_->on_message(this->message_);
}

}  // namespace realtime
