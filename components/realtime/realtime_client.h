#pragma once

// One connection at a time to a Realtime server over WebSocket. Plain ESP-IDF: no ESPHome types, so
// another firmware can use it. The owner pushes mono PCM16 at its microphone's rate, polls for what the
// server reports and reads the reply's audio, mono PCM16 at REPLY_RATE. No call here waits for the
// network: a task of its own opens, feeds and closes the connection. A reply longer than the buffer is
// received as fast as it is read: while the buffer is full the connection is not read.

#include <atomic>
#include <cstddef>
#include <cstdint>

#include <esp_websocket_client.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include "marked_ring.h"
#include "rate_converter.h"
#include "session_message.h"

namespace realtime {

static constexpr uint32_t REPLY_RATE = 24000;  // the PCM rate the Realtime spec takes, both ways

enum class EventKind : uint8_t {
  CONNECTED,
  DISCONNECTED,  // also when the connection could not be opened; text: what the transport reported
  SPEECH_STARTED,
  SPEECH_STOPPED,
  USER_TRANSCRIPT,       // text: what the server heard
  ASSISTANT_TRANSCRIPT,  // text: what it answered
  RESPONSE_DONE,
  ERROR,                 // text: the server's message; also a response that failed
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
  uint32_t reply_bytes;         // reply audio received
};

class Client {
 public:
  // Allocates the buffers and starts the task. mic_rate is the rate of the audio pushed. False when memory runs out.
  bool setup(uint32_t mic_rate);
  // Asks for a new connection to target, which is copied. Audio pushed from now on is sent once it is up. A wss://
  // server needs a certificate of a public authority.
  void connect(const Target &target);
  // Asks for the connection to be closed. Nothing more is polled from it.
  void close();
  // Queues microphone audio. Never blocks; audio that doesn't fit is dropped and counted.
  void push_audio(const uint8_t *pcm, size_t len);
  bool poll(Event &event);
  // The reply's audio, in order: what has arrived and not been read. Never blocks.
  size_t read_reply(uint8_t *out, size_t room);
  size_t reply_waiting();
  Stats stats() const;

 protected:
  static void on_ws_event(void *arg, esp_event_base_t base, int32_t id, void *data);
  static void task(void *arg);
  void on_data(const esp_websocket_event_data_t *data);
  void on_message();
  void emit(EventKind kind, const char *value = nullptr);
  void store_reply();
  // Whether the connection the owner asked for is the one open, so the reply buffer holds its audio.
  bool reply_ready();
  // the rest runs on the task only
  void switch_to(uint32_t turn);
  void send_next();
  bool send_text(const char *text, size_t len);

  MarkedRing mic_;    // written by the owner, read by the task
  MarkedRing reply_;  // written by the WebSocket's task, read by the owner
  QueueHandle_t events_{nullptr};
  char *message_{nullptr};  // the event being received
  char *frame_{nullptr};    // the audio event being sent
  int16_t *pcm_{nullptr};   // converted audio waiting to be encoded
  uint8_t *mic_chunk_{nullptr};
  uint8_t *decoded_{nullptr};  // a piece of reply audio
  size_t chunk_bytes_{0};   // microphone audio per audio event
  RateConverter converter_;
  esp_websocket_client_handle_t ws_{nullptr};  // the task's

  // Each connect() starts a turn. The owner says which one it wants; the task follows.
  uint32_t turns_{0};                      // the owner's count
  std::atomic<uint32_t> wanted_{0};        // 0 for no connection
  std::atomic<uint32_t> current_{0};       // the turn ws_ belongs to
  Target next_target_;                // of the wanted turn; guarded by target_lock_
  Target target_;                     // the connection's; the task's
  SemaphoreHandle_t target_lock_{nullptr};
  std::atomic<uint32_t> mic_starts_at_{0};    // mic_'s mark when the wanted turn began
  std::atomic<uint32_t> reply_starts_at_{0};  // reply_'s mark when current_'s connection opened

  std::atomic<bool> connected_{false};
  std::atomic<uint32_t> sent_{0};
  std::atomic<uint32_t> dropped_{0};
  std::atomic<uint32_t> oversize_{0};
  std::atomic<uint32_t> convert_us_{0};
  std::atomic<uint32_t> reply_bytes_{0};
  bool configured_{false};  // session.update went out on this connection
  std::atomic<int> close_code_{0};  // from the server's close frame, 0 for none
};

}  // namespace realtime
