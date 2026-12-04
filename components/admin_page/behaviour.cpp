#include "behaviour.h"

#include <cstdlib>
#include <iterator>

namespace admin {

namespace {

// Each value: where it is, its field in the form, and what it may be. Stored one to a line, in this order.
struct Value {
  std::string Behaviour::*value;
  const char *field;
  const Choice *choices;
  size_t count;
};
const Value VALUES[] = {
    {&Behaviour::wake_word, "wake_word", WAKE_WORDS, std::size(WAKE_WORDS)},
    {&Behaviour::sensitivity, "wake_sensitivity", SENSITIVITIES, std::size(SENSITIVITIES)},
    {&Behaviour::follow_up, "follow_up", FOLLOW_UPS, std::size(FOLLOW_UPS)},
    {&Behaviour::memory, "memory", MEMORIES, std::size(MEMORIES)},
};

bool listed(const Value &value, const std::string &text) {
  for (size_t i = 0; i < value.count; i++) {
    if (text == value.choices[i].value)
      return true;
  }
  return false;
}

}  // namespace

uint32_t Behaviour::memory_ms() const { return std::strtoul(this->memory.c_str(), nullptr, 10) * 60 * 1000; }

std::string apply_behaviour_form(const Fields &fields, const Behaviour &current, Behaviour &out) {
  out = current;
  std::string wrong;
  for (const Value &value : VALUES) {
    const std::string typed = field(fields, value.field);
    if (typed.empty())
      continue;
    out.*value.value = typed;
    if (!listed(value, typed))
      wrong = "Pick the wake word and conversation settings from the lists.";
  }
  return wrong;
}

std::string encode_behaviour(const Behaviour &behaviour) {
  std::string out;
  for (const Value &value : VALUES)
    out += behaviour.*value.value + '\n';
  return out;
}

bool decode_behaviour(const std::string &stored, Behaviour &behaviour) {
  Behaviour found;
  size_t at = 0, lines = 0;
  for (const Value &value : VALUES) {
    if (at >= stored.size())
      break;
    size_t end = stored.find('\n', at);
    if (end == std::string::npos)
      end = stored.size();
    found.*value.value = stored.substr(at, end - at);
    if (!listed(value, found.*value.value))
      return false;
    at = end + 1;
    lines++;
  }
  if (lines < 2)
    return false;  // every firmware wrote the wake word and its sensitivity
  behaviour = found;
  return true;
}

}  // namespace admin
