#pragma once

// The settings as the bytes the device stores. Plain C++.

#include <string>

#include "esphome/components/realtime/settings.h"

namespace admin {

std::string encode_settings(const ::realtime::Settings &settings);
// False when stored is not something encode_settings() made. A field it doesn't name is left empty, and a field
// it names that is unknown here is skipped.
bool decode_settings(const std::string &stored, ::realtime::Settings &settings);

}  // namespace admin
