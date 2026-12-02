#pragma once

// One connection at a time to a Realtime server over WebSocket. Plain ESP-IDF: no ESPHome types, so
// another firmware can use it. The owner pushes mono PCM16 at its microphone's rate and polls for
// what the server reports. No call here waits for the network: a task of its own opens, feeds and
// closes the connection.

#include <atomic>
#include <cstddef>
#include <cstdint>

#include <esp_websocket_client.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/ringbuf.h>
#include <freertos/task.h>

#include "rate_converter.h"

namespace realtime {

enum class EventKind : uint8_t {
  CONNECTED,
  DISCONNECTED,  // also when the connection could not be opened
  SPEECH_STARTED,
  SPEECH_STOPPED,
  USER_TRANSCRIPT,       // text: what the server heard
  ASSISTANT_TRANSCRIPT,  // text: what it answered
  RESPONSE_DONE,
  ERROR,                 // text: the server's message
};

struct Event {
  EventKind kind;
  uint32_t turn;  // the connection it came from
  char text[200];
};

// What happened to the current connection's data, for the owner's log.
struct Stats {
  uint32_t sent_bytes;          // microphone audio sent
  uint32_t dropped_bytes;       // microphone audio lost
  uint32_t oversize_messages;   // server events too large to receive
  uint32_t convert_ms;          // time spent converting the rate
};

class Client {
 public:
  // Allocates the buffers and starts the task. mic_rate is the rate of the audio pushed. False when memory runs out.
  bool setup(uint32_t mic_rate);
  // Asks for a new connection to url, which must stay valid. Audio pushed from now on is sent once it is up.
  void connect(const char *url);
  // Asks for the connection to be closed. Nothing more is polled from it.
  void close();
  // Queues microphone audio. Never blocks; audio that doesn't fit is dropped and counted.
  void push_audio(const uint8_t *pcm, size_t len);
  bool poll(Event &event);
  Stats stats() const;

 protected:
  static void on_ws_event(void *arg, esp_event_base_t base, int32_t id, void *data);
  static void task(void *arg);
  void on_data(const esp_websocket_event_data_t *data);
  void on_message();
  void emit(EventKind kind, const char *value = nullptr);
  // the rest runs on the task only
  void switch_to(uint32_t turn);
  void send_next();
  bool send_text(const char *text, size_t len);

  RingbufHandle_t mic_ring_{nullptr};
  QueueHandle_t events_{nullptr};
  char *message_{nullptr};  // the event being received
  char *frame_{nullptr};    // the audio event being sent
  int16_t *pcm_{nullptr};   // converted audio waiting to be encoded
  size_t chunk_bytes_{0};   // microphone audio per audio event
  RateConverter converter_;
  esp_websocket_client_handle_t ws_{nullptr};  // the task's

  // Each connect() starts a turn. The owner says which one it wants; the task follows.
  uint32_t turns_{0};                      // the owner's count
  std::atomic<uint32_t> wanted_{0};        // 0 for no connection
  std::atomic<uint32_t> current_{0};       // the turn ws_ belongs to
  std::atomic<const char *> url_{nullptr};
  std::atomic<uint32_t> pushed_{0};        // bytes ever put into mic_ring_
  std::atomic<uint32_t> turn_starts_at_{0};  // pushed_ when the wanted turn began
  uint32_t taken_{0};                      // bytes ever taken out, the task's

  std::atomic<bool> connected_{false};
  std::atomic<uint32_t> sent_{0};
  std::atomic<uint32_t> dropped_{0};
  std::atomic<uint32_t> oversize_{0};
  std::atomic<uint32_t> convert_us_{0};
  bool configured_{false};  // session.update went out on this connection
};

}  // namespace realtime
