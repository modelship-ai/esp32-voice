#pragma once

// What the pages say about the device. Plain C++.

#include <cstdint>
#include <string>
#include <vector>

#include "choice.h"

namespace admin {

struct DeviceInfo {
  std::string name;     // as in its address, such as voice-pe-0918ab
  std::string version;  // of the firmware
  std::string built;    // when
  std::string esphome;  // its version
  std::string chip;
  uint32_t uptime_s{0};
  uint32_t internal_free_kb{0};
  uint32_t internal_lowest_kb{0};  // the least ever free
  uint32_t psram_free_kb{0};
  // the board's
  std::string title;        // what its pages are headed, such as Voice PE
  std::string button_name;  // as its owner would find it, such as centre button
  bool five_ghz{false};     // whether its radio joins 5 GHz networks too
  std::vector<Choice> wake_words;  // those it recognises itself; none on a board that can't
};

class DeviceHost {
 public:
  virtual DeviceInfo info() = 0;
};

}  // namespace admin
