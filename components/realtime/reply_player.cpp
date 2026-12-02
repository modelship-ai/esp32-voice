#include "reply_player.h"

#include "esphome/core/hal.h"

namespace esphome::realtime_voice {

static constexpr size_t PREBUFFER_BYTES = ::realtime::REPLY_RATE * 2 * 300 / 1000;  // 300 ms
// the speaker holds some audio it doesn't report, so it counts as empty only after this long
static constexpr uint32_t SETTLED_MS = 100;

void ReplyPlayer::reset() {
  this->phase_ = Phase::WAITING;
  this->held_ = this->at_ = 0;
  this->played_ = this->gaps_ = this->started_ms_ = this->empty_since_ms_ = 0;
  this->progress_ms_ = millis();
}

void ReplyPlayer::loop(::realtime::Client &client, bool complete) {
  switch (this->phase_) {
    case Phase::WAITING: {
      const size_t waiting = client.reply_waiting();
      if (complete && waiting == 0) {
        this->phase_ = Phase::DONE;
      } else if ((complete || waiting >= PREBUFFER_BYTES) && this->speaker_->is_stopped()) {
        this->speaker_->set_audio_stream_info(audio::AudioStreamInfo(16, 1, ::realtime::REPLY_RATE));
        this->speaker_->start();
        this->progress_ms_ = millis();  // the stall timer runs from here
        this->phase_ = Phase::PLAYING;
      }
      break;
    }
    case Phase::PLAYING: {
      this->feed(client);
      if (this->held_ > 0 || client.reply_waiting() > 0 || this->played_ == 0 || this->speaker_->has_buffered_data()) {
        this->empty_since_ms_ = 0;
        break;
      }
      const uint32_t now = millis();
      if (this->empty_since_ms_ == 0) {
        this->empty_since_ms_ = now;
      } else if (now - this->empty_since_ms_ >= SETTLED_MS) {
        if (complete) {
          this->speaker_->finish();
          this->phase_ = Phase::DRAINING;
        }
      }
      break;
    }
    case Phase::DRAINING:
      if (this->speaker_->is_stopped())
        this->phase_ = Phase::DONE;
      break;
    case Phase::DONE:
      break;
  }
}

// Hands the speaker as much as it takes. It takes nothing until it has started.
void ReplyPlayer::feed(::realtime::Client &client) {
  while (true) {
    if (this->held_ == 0) {
      this->held_ = client.read_reply(this->chunk_, sizeof(this->chunk_));
      this->at_ = 0;
      if (this->held_ == 0)
        return;
      // audio again after the speaker had run out
      if (this->empty_since_ms_ != 0 && millis() - this->empty_since_ms_ >= SETTLED_MS)
        this->gaps_++;
      this->empty_since_ms_ = 0;
    }
    const size_t taken = this->speaker_->play(this->chunk_ + this->at_, this->held_);
    if (taken == 0)
      return;
    if (this->played_ == 0)
      this->started_ms_ = millis();
    this->at_ += taken;
    this->held_ -= taken;
    this->played_ += taken;
    this->progress_ms_ = millis();
  }
}

void ReplyPlayer::stop() {
  if (this->phase_ == Phase::PLAYING || this->phase_ == Phase::DRAINING)
    this->speaker_->stop();
  this->phase_ = Phase::DONE;
}

}  // namespace esphome::realtime_voice
