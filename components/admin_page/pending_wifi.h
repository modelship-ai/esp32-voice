#pragma once

// A network chosen on the hotspot, waiting for someone at the device to confirm it. Plain C++; the caller gives
// the time in milliseconds.

#include <cstdint>

#include "networks.h"

namespace admin {

class PendingWifi {
 public:
  static constexpr int64_t WAIT_MS = 60 * 1000;

  // A later offer replaces an earlier one.
  void offer(const WifiEntry &entry, int64_t now) {
    this->entry_ = entry;
    this->until_ = now + WAIT_MS;
  }
  bool waiting(int64_t now) const { return now < this->until_; }
  // The offer there is, which is then gone. False when none is waiting.
  bool take(WifiEntry &out, int64_t now) {
    if (!this->waiting(now))
      return false;
    out = this->entry_;
    this->entry_ = {};
    this->until_ = 0;
    return true;
  }

 protected:
  WifiEntry entry_;
  int64_t until_{0};
};

}  // namespace admin
