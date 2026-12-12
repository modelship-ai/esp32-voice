#pragma once

// What comes from the server: its events, queued for the owner, and the current turn's reply audio, buffered.
// A reply longer than the buffer is received as fast as it is read: while the buffer is full, the receiving task
// waits, which holds the server back.

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

#include "call_tracker.h"
#include "event.h"
#include "listing_gate.h"
#include "marked_ring.h"
#include "spoken_item.h"
#include "turn_tracker.h"

namespace realtime {

class Downlink {
 public:
  // wanted and current: the connection the owner wants and the one there is. Audio for another is not waited for.
  // listing is told what the server says of listing its tools.
  Downlink(TurnTracker &turns, ListingGate &listing, const std::atomic<uint32_t> &wanted,
           const std::atomic<uint32_t> &current)
      : turns_(turns), listing_(listing), wanted_(wanted), current_(current) {}
  // False when memory runs out.
  bool setup();

  // Owner: nothing polled, nothing counted, and no earlier message to truncate.
  void start_turn();
  // Owner: the next event of the connection wanted.
  bool poll(Event &event);
  // Owner: the current turn's reply audio, in order: what has arrived and not been read. Never blocks.
  size_t read_reply(uint8_t *out, size_t room);
  size_t reply_waiting();
  // Owner: what to send so that the server knows only played_bytes of the reply were heard; "" for nothing.
  std::string truncate_after(uint32_t played_bytes);
  uint32_t reply_bytes() const { return this->reply_bytes_; }

  // Receiving task: queues an event of the connection there is. detail follows value in its text.
  void report(EventKind kind, const char *value = nullptr, bool question = false, const char *detail = nullptr);
  // Receiving task: takes one whole server event, which it may write over.
  void take(char *message);

 private:
  bool reply_ready();
  void store_audio(const char *message, char *base64);

  TurnTracker &turns_;
  ListingGate &listing_;
  CallTracker calls_;  // the receiving task's
  const std::atomic<uint32_t> &wanted_;
  const std::atomic<uint32_t> &current_;
  MarkedRing reply_;  // written by the receiving task, read by the owner
  QueueHandle_t events_{nullptr};
  uint8_t *decoded_{nullptr};  // a piece of reply audio
  std::atomic<uint32_t> reply_starts_at_{0};  // reply_'s mark when the turn's response began
  std::atomic<uint32_t> reply_bytes_{0};
  SemaphoreHandle_t lock_{nullptr};
  SpokenItem item_;  // of the response being received; guarded by lock_
};

}  // namespace realtime
