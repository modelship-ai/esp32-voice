#pragma once

// What goes to the server, in order: the session's settings, the owner's events, then the microphone's audio,
// at the rate those settings declare. The owner queues from its task; send_next() runs on the sending task.

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "connection.h"
#include "marked_ring.h"
#include "rate_converter.h"
#include "turn_tracker.h"

namespace realtime {

class Uplink {
 public:
  explicit Uplink(const TurnTracker &turns) : turns_(turns) {}
  // mic_rate is the rate of the audio pushed. False when memory runs out.
  bool setup(uint32_t mic_rate);

  // Owner: the turn about to start gets the audio pushed from now on, and counts from nothing.
  void start_turn();
  // Owner: queues an event, to go before any audio.
  void queue_event(const std::string &event);
  // Owner or sending task: forgets the events queued.
  void drop_events();
  // Owner: queues microphone audio. Never blocks; audio that doesn't fit is dropped and counted.
  void push_audio(const uint8_t *pcm, size_t len);

  // Sending task: the connection is a new one, which hears the settings first and then audio at input_rate:
  // the microphone's own, or REPLY_RATE.
  void new_connection(uint32_t input_rate);
  // Sending task: sends the next thing waiting, if any. The settings go at once; everything else waits for ready,
  // which is whether the server is done listing its tools.
  void send_next(Connection &connection, const std::string &session_update, bool ready);
  // Sending task: whether more than one piece of audio waits.
  bool behind() const { return this->mic_.waiting() >= this->chunk_bytes_; }

  // The current turn's.
  uint32_t sent_bytes() const { return this->sent_; }
  uint32_t dropped_bytes() const { return this->dropped_; }
  uint32_t convert_ms() const { return this->convert_us_ / 1000; }

 private:
  void send_audio(Connection &connection);

  const TurnTracker &turns_;
  MarkedRing mic_;  // written by the owner, read by the sending task
  QueueHandle_t events_{nullptr};
  RateConverter converter_;  // from the microphone's rate to REPLY_RATE
  uint32_t mic_rate_{0};
  bool converting_{false};  // the sending task's: this connection's audio goes through converter_
  char *frame_{nullptr};  // the audio event being sent
  size_t frame_bytes_{0};
  int16_t *pcm_{nullptr};  // converted audio waiting to be encoded
  uint8_t *chunk_{nullptr};
  size_t chunk_bytes_{0};  // microphone audio per audio event
  std::atomic<uint32_t> starts_at_{0};  // mic_'s mark when the turn began
  uint32_t sending_turn_{0};            // the sending task's: whose audio it is sending
  bool configured_{false};              // the settings went out on this connection
  std::atomic<uint32_t> sent_{0};
  std::atomic<uint32_t> dropped_{0};
  std::atomic<uint32_t> convert_us_{0};
};

}  // namespace realtime
