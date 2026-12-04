#pragma once

// The settings page's form, checked and turned into settings. Plain C++.

#include <string>

#include "esphome/components/realtime/settings.h"
#include "form.h"

namespace admin {

static constexpr size_t INSTRUCTIONS_BYTES = 3999;

// Makes out from the form and the settings in use. Returns what is wrong, or an empty string. out holds what was
// typed either way, so that a refused form can be shown again; the API key is the one it would be saved with.
std::string apply_settings_form(const Fields &fields, const ::realtime::Settings &current, ::realtime::Settings &out);
// The page offers no way to leave how a turn ends to the server: settings that don't say, such as ones stored
// before it was asked, get semantic_vad.
void choose_turn_detection(::realtime::Settings &settings);

}  // namespace admin
