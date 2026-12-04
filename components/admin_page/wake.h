#pragma once

// What the device's owner chooses about the wake word, checked and stored. Plain C++.

#include <string>

#include "choice.h"
#include "form.h"

namespace admin {

// The values are the micro_wake_word model ids of voice-pe.yaml, whose admin_page: on_wake_settings acts on them.
static constexpr Choice WAKE_WORDS[] = {
    {"okay_nabu", "Okay Nabu"}, {"hey_jarvis", "Hey Jarvis"}, {"hey_mycroft", "Hey Mycroft"}, {"alexa", "Alexa"}};
static constexpr Choice SENSITIVITIES[] = {
    {"slight", "Slightly sensitive"}, {"moderate", "Moderately sensitive"}, {"very", "Very sensitive"}};

// A device starts with these.
struct WakeSettings {
  std::string word{"okay_nabu"};
  std::string sensitivity{"slight"};
};

// Makes out from the form and the settings in use; a field the form lacks keeps what is in use. Returns what is
// wrong, or an empty string.
std::string apply_wake_form(const Fields &fields, const WakeSettings &current, WakeSettings &out);
std::string encode_wake(const WakeSettings &wake);
// False when stored doesn't name a word and a sensitivity of the lists; wake is then left as it is.
bool decode_wake(const std::string &stored, WakeSettings &wake);

}  // namespace admin
