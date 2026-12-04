#pragma once

// What the device's owner chooses about how it behaves: the wake word, and the conversation. Checked and stored.
// Plain C++.

#include <cstdint>
#include <string>
#include <vector>

#include "choice.h"
#include "form.h"

namespace admin {

static constexpr Choice SENSITIVITIES[] = {
    {"slight", "Slightly sensitive"}, {"moderate", "Moderately sensitive"}, {"very", "Very sensitive"}};
static constexpr Choice FOLLOW_UPS[] = {{"on", "Yes"}, {"off", "No"}};
// minutes after the last reply
static constexpr Choice MEMORIES[] = {{"0", "Off"}, {"1", "1 minute"}, {"5", "5 minutes"}, {"15", "15 minutes"}};

// The wake words are the board's, so what follows takes their list; a board with none keeps wake_word empty.
using WakeWords = std::vector<Choice>;

// A device starts with these, and with its board's first wake word.
struct Behaviour {
  std::string wake_word;
  std::string sensitivity{"moderate"};
  std::string follow_up{"off"};  // listen again after a reply
  std::string memory{"5"};      // how long a conversation is kept

  bool follows_up() const { return this->follow_up == "on"; }
  uint32_t memory_ms() const;
};

Behaviour default_behaviour(const WakeWords &wake_words);
// Makes out from the form and what is in use; a field the form lacks keeps what is in use. Returns what is wrong,
// or an empty string.
std::string apply_behaviour_form(const Fields &fields, const WakeWords &wake_words, const Behaviour &current,
                                 Behaviour &out);
std::string encode_behaviour(const Behaviour &behaviour);
// False when stored doesn't hold values of the lists; behaviour is then left as it is. What stored lacks, as
// what an earlier firmware wrote does, is the default.
bool decode_behaviour(const std::string &stored, const WakeWords &wake_words, Behaviour &behaviour);

}  // namespace admin
