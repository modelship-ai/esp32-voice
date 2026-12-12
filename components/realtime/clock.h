#pragma once

// Milliseconds since boot, as the tasks of the client count them. Wraps after 49 days, so compare by subtracting.

#include <cstdint>

#include <esp_timer.h>

namespace realtime {

inline uint32_t now_ms() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }

}  // namespace realtime
