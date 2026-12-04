#pragma once

// The page's HTML. Plain C++. Every piece of text that came from outside is escaped here.

#include <cstdint>
#include <string>

#include "esphome/components/realtime/settings.h"
#include "log_buffer.h"

namespace admin {

static constexpr size_t PASSWORD_MIN = 8;
static constexpr size_t PASSWORD_MAX = 128;

// The firmware there is.
struct Firmware {
  std::string version;
  std::string built;  // when
};

// A line above a form: nothing, something that went wrong, or something that went well.
struct Notice {
  std::string error;
  std::string done;
};

// The first visit: choosing the password.
std::string setup_page(const Notice &notice);
std::string login_page(const Notice &notice);
// key_set: whether a key is stored; the key itself is never shown. problem: why the device's last turn failed.
std::string settings_page(const ::realtime::Settings &settings, bool key_set, const std::string &problem,
                          const Notice &notice);
std::string device_page(const Firmware &firmware, const Notice &notice);
// The logs page comes in pieces, since all of it would not fit in memory: the head, each line, the tail.
std::string logs_head();
std::string logs_line(const LogLine &line);
// now_ms: since the device started, from which the browser works out each line's time of day.
std::string logs_tail(uint32_t now_ms);

}  // namespace admin
