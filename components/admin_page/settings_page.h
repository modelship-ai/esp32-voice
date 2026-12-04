#pragma once

// The page of the voice's settings. Plain C++.

#include <string>

#include "esphome/components/realtime/settings.h"
#include "behaviour.h"
#include "html.h"

namespace admin {

// key_set: whether a key is stored; the key itself is never shown. problem: why the device's last turn failed.
void settings_page(PageWriter &out, const DeviceInfo &info, const ::realtime::Settings &settings,
                   const Behaviour &behaviour, bool key_set, const std::string &problem, const Notice &notice);

}  // namespace admin
