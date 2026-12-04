#pragma once

// One connection at a time to a Realtime server over WebSocket. Plain ESP-IDF: no ESPHome types, so
// another firmware can use it. A connection is one conversation, and carries one turn after another: the owner
// pushes mono PCM16 at its microphone's rate, polls for what the server reports and reads the turn's reply,
// mono PCM16 at REPLY_RATE. A response belongs to the turn whose speech ended before it began; what an
// interrupted one still sends is dropped. No call here waits for the network: a task of its own opens, feeds
// and closes the connection. A reply longer than the buffer is received as fast as it is read: while the buffer
// is full the connection is not read.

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
  uint32_t connection;  // the one it came from
  bool question;        // ASSISTANT_TRANSCRIPT: whether the answer ends by asking something
  char text[200];
};

// What happened to the current turn's data, for the owner's log.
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
  // Asks for a new connection to target, which is copied, and starts its first turn. Audio pushed from now on is
  // sent once it is up. A wss:// server needs a certificate of a public authority.
  void connect(const Target &target);
  // Starts another turn on the connection there is. Audio pushed from now on is the turn's.
  void next_turn();
  // Stops the turn's reply after the first played_bytes of it were heard: cancels it unless complete, and tells
  // the server where the listener stopped. Nothing more of it arrives.
  void interrupt(uint32_t played_bytes, bool complete);
  // Drops the audio the server holds and has not taken as a turn.
  void clear_input();
  // Asks for the connection to be closed. Nothing more is polled from it.
  void close();
  // How long since anything, a pong included, came from the server.
  uint32_t quiet_ms() const;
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
  void emit(EventKind kind, const char *value = nullptr, bool question = false);
  void on_response_event(const char *type);
  void store_reply();
  void note_item();
  // Queues an event for the task to send.
  void queue_event(const std::string &event);
  void start_turn();
  // Whether the reply buffer holds the current turn's response.
  bool reply_ready();
  // the rest runs on the task only
  void switch_to(uint32_t connection);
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

  // The owner says which connection it wants; the task follows.
  uint32_t connections_{0};            // the owner's count
  std::atomic<uint32_t> wanted_{0};    // 0 for no connection
  std::atomic<uint32_t> current_{0};   // the connection ws_ is
  Target next_target_;                 // of the wanted connection; guarded by lock_
  Target target_;                      // the connection's; the task's
  SemaphoreHandle_t lock_{nullptr};

  // A turn, counted by the owner. The WebSocket's task notes whose speech ended last and, when a response begins,
  // whose it is: only the current turn's response is taken.
  std::atomic<uint32_t> turn_{0};
  uint32_t heard_turn_{0};                    // the WebSocket task's: whose speech ended last
  std::atomic<uint32_t> reply_turn_{0};       // whose response is being received
  std::atomic<uint32_t> mic_starts_at_{0};    // mic_'s mark when the turn began
  std::atomic<uint32_t> reply_starts_at_{0};  // reply_'s mark when the turn's response began
  uint32_t mic_turn_{0};                      // the task's: whose audio it is sending

  // the spoken message of the response being received, for truncating it; guarded by lock_
  char item_id_[80]{};
  uint32_t item_starts_at_{0};  // in the turn's reply bytes

  QueueHandle_t outbox_{nullptr};  // events for the task to send, before any audio
  std::atomic<uint32_t> heard_at_ms_{0};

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
