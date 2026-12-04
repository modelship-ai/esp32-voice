#include "behaviour.h"

#include <array>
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
std::array<Value, 4> values(const WakeWords &wake_words) {
  return {{
      {&Behaviour::wake_word, "wake_word", wake_words.data(), wake_words.size()},
      {&Behaviour::sensitivity, "wake_sensitivity", SENSITIVITIES, std::size(SENSITIVITIES)},
      {&Behaviour::follow_up, "follow_up", FOLLOW_UPS, std::size(FOLLOW_UPS)},
      {&Behaviour::memory, "memory", MEMORIES, std::size(MEMORIES)},
  }};
}

// An empty list takes only an empty value.
bool listed(const Value &value, const std::string &text) {
  if (value.count == 0)
    return text.empty();
  for (size_t i = 0; i < value.count; i++) {
    if (text == value.choices[i].value)
      return true;
  }
  return false;
}

}  // namespace

uint32_t Behaviour::memory_ms() const { return std::strtoul(this->memory.c_str(), nullptr, 10) * 60 * 1000; }

Behaviour default_behaviour(const WakeWords &wake_words) {
  Behaviour behaviour;
  if (!wake_words.empty())
    behaviour.wake_word = wake_words.front().value;
  return behaviour;
}

std::string apply_behaviour_form(const Fields &fields, const WakeWords &wake_words, const Behaviour &current,
                                 Behaviour &out) {
  out = current;
  std::string wrong;
  for (const Value &value : values(wake_words)) {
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
  // the order of values(); the list given matters only to checks
  for (const Value &value : values({}))
    out += behaviour.*value.value + '\n';
  return out;
}

bool decode_behaviour(const std::string &stored, const WakeWords &wake_words, Behaviour &behaviour) {
  Behaviour found = default_behaviour(wake_words);
  size_t at = 0, lines = 0;
  for (const Value &value : values(wake_words)) {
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
