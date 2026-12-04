#pragma once

// The page of the device itself: its facts and the page's password. Plain C++.

#include "html.h"

namespace admin {

void device_page(PageWriter &out, const DeviceInfo &info, const Notice &notice);
// Such as "2 d 3 h", "1 h 12 min" or "5 min".
std::string uptime_text(uint32_t seconds);

}  // namespace admin
