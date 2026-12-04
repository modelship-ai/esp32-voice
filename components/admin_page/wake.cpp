#include "wake.h"

namespace admin {

namespace {

template<size_t N> bool listed(const Choice (&choices)[N], const std::string &value) {
  for (const Choice &choice : choices) {
    if (value == choice.value)
      return true;
  }
  return false;
}

bool known(const WakeSettings &wake) {
  return listed(WAKE_WORDS, wake.word) && listed(SENSITIVITIES, wake.sensitivity);
}

}  // namespace

std::string apply_wake_form(const Fields &fields, const WakeSettings &current, WakeSettings &out) {
  out = current;
  const std::string word = field(fields, "wake_word"), sensitivity = field(fields, "wake_sensitivity");
  if (!word.empty())
    out.word = word;
  if (!sensitivity.empty())
    out.sensitivity = sensitivity;
  return known(out) ? "" : "Pick the wake word and its sensitivity from the lists.";
}

std::string encode_wake(const WakeSettings &wake) { return wake.word + '\n' + wake.sensitivity; }

bool decode_wake(const std::string &stored, WakeSettings &wake) {
  const size_t line = stored.find('\n');
  if (line == std::string::npos)
    return false;
  const WakeSettings found{stored.substr(0, line), stored.substr(line + 1)};
  if (!known(found))
    return false;
  wake = found;
  return true;
}

}  // namespace admin
