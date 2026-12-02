#pragma once

// Plays one turn's reply from the client through a speaker: waits for a little audio first, keeps the
// speaker fed, and knows when all of it has been heard. Used by RealtimeVoice, from the main loop.

#include <cstddef>
#include <cstdint>

#include "esphome/components/speaker/speaker.h"

#include "realtime_client.h"

namespace esphome::realtime_voice {

class ReplyPlayer {
 public:
  void set_speaker(speaker::Speaker *speaker) { this->speaker_ = speaker; }
  // Forgets the last reply.
  void reset();
  // Moves audio on. complete: the server has sent all of the reply.
  void loop(::realtime::Client &client, bool complete);
  // Silences the speaker.
  void stop();

  bool started() const { return this->phase_ != Phase::WAITING; }  // the speaker has been given audio to play
  bool done() const { return this->phase_ == Phase::DONE; }        // it has all been heard, or there was none
  uint32_t progress_ms() const { return this->progress_ms_; }      // when audio last moved
  uint32_t started_ms() const { return this->started_ms_; }        // when the speaker first took some
  uint32_t played_bytes() const { return this->played_; }
  uint32_t gaps() const { return this->gaps_; }  // times the speaker ran out before the reply was complete

 protected:
  // WAITING for enough audio -> PLAYING while there is more to hand over -> DRAINING until heard -> DONE
  enum class Phase : uint8_t { WAITING, PLAYING, DRAINING, DONE };

  void feed(::realtime::Client &client);

  speaker::Speaker *speaker_{nullptr};
  Phase phase_{Phase::WAITING};
  uint8_t chunk_[1920];  // 40 ms, handed to the speaker as it has room
  size_t held_{0};
  size_t at_{0};
  uint32_t played_{0};
  uint32_t gaps_{0};
  uint32_t progress_ms_{0};
  uint32_t started_ms_{0};
  uint32_t empty_since_ms_{0};  // 0 while the speaker has audio
};

}  // namespace esphome::realtime_voice
