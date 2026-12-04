#pragma once

// One button with two meanings: a short press, or held long enough to erase the device. Plain C++; the caller
// gives the time in milliseconds.

#include <cstdint>

namespace admin {

enum class Press : uint8_t { NONE, SHORT, RESET };

class HoldButton {
 public:
  static constexpr uint32_t COUNTDOWN_MS = 1500;  // held this long, a countdown shows and a press is no longer short
  static constexpr uint32_t RESET_MS = 10000;

  void press(uint32_t now) {
    this->since_ = now;
    this->down_ = true;
    this->fired_ = false;
  }
  // SHORT when the button was let go before the countdown.
  Press release(uint32_t now) {
    const bool was_short = this->down_ && !this->fired_ && now - this->since_ < COUNTDOWN_MS;
    this->down_ = false;
    return was_short ? Press::SHORT : Press::NONE;
  }
  // RESET once, when it has been held long enough.
  Press tick(uint32_t now) {
    if (!this->down_ || this->fired_ || now - this->since_ < RESET_MS)
      return Press::NONE;
    this->fired_ = true;
    return Press::RESET;
  }
  // How far the countdown is, 0 to 100, or -1 when none shows.
  int countdown(uint32_t now) const {
    if (!this->down_ || now - this->since_ < COUNTDOWN_MS)
      return -1;
    const uint32_t held = now - this->since_ - COUNTDOWN_MS;
    const uint32_t percent = held * 100 / (RESET_MS - COUNTDOWN_MS);
    return percent > 100 ? 100 : static_cast<int>(percent);
  }

 protected:
  uint32_t since_{0};
  bool down_{false};
  bool fired_{false};
};

}  // namespace admin
