#pragma once

// One connection to a Realtime server over WebSocket. Plain ESP-IDF: no ESPHome types, so another
// firmware can use it. The owner pushes 16 kHz mono PCM16 and polls for what the server reports.

#include <atomic>
#include <cstddef>
#include <cstdint>

#include <esp_websocket_client.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/ringbuf.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

namespace realtime {

enum class EventKind : uint8_t {
  CONNECTED,
  DISCONNECTED,
  SPEECH_STARTED,
  SPEECH_STOPPED,
  USER_TRANSCRIPT,       // text: what the server heard
  ASSISTANT_TRANSCRIPT,  // text: what it answered
  RESPONSE_DONE,
  ERROR,                 // text: the server's message
};

struct Event {
  EventKind kind;
  char text[200];
};

class Client {
 public:
  // Allocates the buffers and starts the sender task. False when memory runs out.
  bool setup();
  // Opens a new connection to url; audio pushed from now on is sent once it is up.
  bool connect(const char *url);
  void close();
  // Queues microphone audio. Never blocks; audio that doesn't fit is dropped and counted.
  void push_audio(const uint8_t *pcm, size_t len);
  bool poll(Event &event);
  uint32_t dropped_bytes() const { return this->dropped_.load(); }
  uint32_t sent_bytes() const { return this->sent_.load(); }

 protected:
  static void on_ws_event(void *arg, esp_event_base_t base, int32_t id, void *data);
  static void sender_task(void *arg);
  void on_data(const esp_websocket_event_data_t *data);
  void on_message();
  void emit(EventKind kind, const char *value = nullptr);
  void send_next();
  bool send_text(const char *text, size_t len);

  esp_websocket_client_handle_t ws_{nullptr};
  RingbufHandle_t mic_ring_{nullptr};
  QueueHandle_t events_{nullptr};
  SemaphoreHandle_t lock_{nullptr};  // guards ws_ and the reading end of mic_ring_
  char *message_{nullptr};           // the event being received
  char *frame_{nullptr};             // the audio event being sent
  std::atomic<bool> connected_{false};
  std::atomic<uint32_t> dropped_{0};
  std::atomic<uint32_t> sent_{0};
  bool configured_{false};  // session.update went out on this connection
};

}  // namespace realtime
