#pragma once

// The page's HTML. Plain C++. Every piece of text that came from outside is escaped here.

#include <string>

#include "esphome/components/realtime/settings.h"

namespace admin {

static constexpr size_t PASSWORD_MIN = 8;
static constexpr size_t PASSWORD_MAX = 128;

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

}  // namespace admin
