#pragma once

// What the device's owner chooses about how it behaves: the wake word, and the conversation. Checked and stored.
// Plain C++.

#include <cstdint>
#include <string>

#include "choice.h"
#include "form.h"

namespace admin {

// The values are the micro_wake_word model ids of voice-pe.yaml, whose admin_page: on_wake_settings acts on them.
static constexpr Choice WAKE_WORDS[] = {
    {"okay_nabu", "Okay Nabu"}, {"hey_jarvis", "Hey Jarvis"}, {"hey_mycroft", "Hey Mycroft"}, {"alexa", "Alexa"}};
static constexpr Choice SENSITIVITIES[] = {
    {"slight", "Slightly sensitive"}, {"moderate", "Moderately sensitive"}, {"very", "Very sensitive"}};
static constexpr Choice FOLLOW_UPS[] = {{"on", "Yes"}, {"off", "No"}};
// minutes after the last reply
static constexpr Choice MEMORIES[] = {{"0", "Off"}, {"1", "1 minute"}, {"5", "5 minutes"}, {"15", "15 minutes"}};

// A device starts with these.
struct Behaviour {
  std::string wake_word{"okay_nabu"};
  std::string sensitivity{"slight"};
  std::string follow_up{"on"};  // listen again after a reply
  std::string memory{"5"};      // how long a conversation is kept

  bool follows_up() const { return this->follow_up == "on"; }
  uint32_t memory_ms() const;
};

// Makes out from the form and what is in use; a field the form lacks keeps what is in use. Returns what is wrong,
// or an empty string.
std::string apply_behaviour_form(const Fields &fields, const Behaviour &current, Behaviour &out);
std::string encode_behaviour(const Behaviour &behaviour);
// False when stored doesn't hold values of the lists; behaviour is then left as it is. What stored lacks, as
// what an earlier firmware wrote does, is the default.
bool decode_behaviour(const std::string &stored, Behaviour &behaviour);

}  // namespace admin
