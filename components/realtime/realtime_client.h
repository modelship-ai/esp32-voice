#pragma once

// One connection at a time to a Realtime server over WebSocket. Plain ESP-IDF: no ESPHome types, so
// another firmware can use it. A connection is one conversation, and carries one turn after another: the owner
// pushes mono PCM16 at its microphone's rate, polls for what the server reports and reads the turn's reply,
// mono PCM16 at REPLY_RATE. No call here waits for the network: a task of its own opens, feeds and closes the
// connection. The parts are Connection (the WebSocket), Uplink (what is sent) and Downlink (what is received).

#include <atomic>
#include <cstddef>
#include <cstdint>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include "connection.h"
#include "downlink.h"
#include "event.h"
#include "listing_gate.h"
#include "session_message.h"
#include "turn_tracker.h"
#include "uplink.h"

namespace realtime {

// What happened to the current turn's data, for the owner's log.
struct Stats {
  uint32_t sent_bytes;         // microphone audio sent
  uint32_t dropped_bytes;      // microphone audio lost
  uint32_t oversize_messages;  // server events too large to receive
  uint32_t convert_ms;         // time spent converting the rate
  uint32_t reply_bytes;        // reply audio received
};

class Client : protected Connection::Listener {
 public:
  // Allocates the buffers and starts the task. mic_rate is the rate of the audio pushed. False when memory runs out.
  bool setup(uint32_t mic_rate);
  // Asks for a new connection to target, which is copied, and starts its first turn. Audio pushed from now on is
  // sent once it is up. A wss:// server needs a certificate of a public authority.
  void connect(const Target &target);
  // Starts another turn on the connection there is. Audio pushed from now on is the turn's.
  void next_turn();
  // Ends the turn with what was sent and asks for its answer, for speech the server has not ended.
  void commit_turn();
  // After tool calls: asks for the turn's next response, which goes on with the reply so far.
  void continue_turn();
  // The same, with tool_choice "none": the response answers with what the calls returned.
  void continue_turn_without_tools();
  // Stops the turn's reply after the first played_bytes of it were heard: cancels it unless complete, and tells
  // the server where the listener stopped. Nothing more of it arrives.
  void interrupt(uint32_t played_bytes, bool complete);
  // Drops the audio the server holds and has not taken as a turn.
  void clear_input();
  // Asks for the connection to be closed. Nothing more is polled from it.
  void close() { this->wanted_ = 0; }
  // How long since anything, a pong included, came from the server.
  uint32_t quiet_ms() const { return this->connection_.quiet_ms(); }
  // Queues microphone audio. Never blocks; audio that doesn't fit is dropped and counted.
  void push_audio(const uint8_t *pcm, size_t len) { this->uplink_.push_audio(pcm, len); }
  bool poll(Event &event) { return this->downlink_.poll(event); }
  // The reply's audio, in order: what has arrived and not been read. Never blocks.
  size_t read_reply(uint8_t *out, size_t room) { return this->downlink_.read_reply(out, room); }
  size_t reply_waiting() { return this->downlink_.reply_waiting(); }
  Stats stats() const;

 protected:
  void on_open() override;
  void on_closed(const char *why) override;
  void on_message(char *message) override;

  void start_turn();
  static void task(void *arg);
  // the sending task only
  void switch_to(uint32_t connection);
  // Whether what waits may go: false while the server lists its tools. Logs how the wait ended, once.
  bool tools_listed();

  // The owner says which connection it wants; the task follows.
  uint32_t connections_{0};            // the owner's count
  std::atomic<uint32_t> wanted_{0};    // 0 for no connection
  std::atomic<uint32_t> current_{0};   // the one there is
  Target next_target_;                 // of the wanted connection; guarded by lock_
  Target target_;                      // the connection's; the task's
  SemaphoreHandle_t lock_{nullptr};

  TurnTracker turns_;
  ListingGate listing_;
  bool listing_logged_{false};  // the sending task's: this connection's wait was logged
  Connection connection_;
  Uplink uplink_{turns_};
  Downlink downlink_{turns_, listing_, wanted_, current_};
};

}  // namespace realtime
