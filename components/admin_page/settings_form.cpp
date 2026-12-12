#include "settings_form.h"

#include <cstdlib>

namespace admin {

using ::realtime::Settings;

namespace {

static constexpr size_t NAME_BYTES = 200;  // of a model, a voice or a language
static constexpr size_t SERVER_BYTES = 300;
static constexpr size_t KEY_BYTES = 512;

std::string trimmed(const std::string &text) {
  const size_t first = text.find_first_not_of(" \t\n");
  if (first == std::string::npos)
    return "";
  return text.substr(first, text.find_last_not_of(" \t\n") - first + 1);
}

// The server, so that "…/v1" and "…/v1/" are the same one.
std::string without_slash(const std::string &server) {
  return !server.empty() && server.back() == '/' ? server.substr(0, server.size() - 1) : server;
}

bool printable_without_spaces(const std::string &text) {
  for (const char c : text) {
    if (c <= 0x20 || c >= 0x7f)
      return false;
  }
  return true;
}

// A number the form may leave empty, which reads as 0.
bool number(const std::string &text, double low, double high, double &out) {
  out = 0;
  if (text.empty())
    return true;
  char *end = nullptr;
  out = std::strtod(text.c_str(), &end);
  return *end == '\0' && out >= low && out <= high;
}

std::string check(const Settings &settings) {
  const bool ws = settings.server.rfind("ws://", 0) == 0 && settings.server.size() > 5;
  const bool wss = settings.server.rfind("wss://", 0) == 0 && settings.server.size() > 6;
  if ((!ws && !wss) || settings.server.size() > SERVER_BYTES || !printable_without_spaces(settings.server))
    return "The server address starts with ws:// or wss://, without spaces.";
  if (settings.model.empty())
    return "Give the model's name.";
  for (const std::string *name : {&settings.model, &settings.voice, &settings.transcription_model, &settings.language}) {
    if (name->size() > NAME_BYTES)
      return "A model, voice or language name is too long.";
  }
  if (settings.api_key.size() > KEY_BYTES || !printable_without_spaces(settings.api_key))
    return "An API key has no spaces or special characters.";
  if (settings.instructions.size() > INSTRUCTIONS_BYTES)
    return "The system prompt is too long.";
  const std::string &mic_audio = settings.mic_audio;
  if (!mic_audio.empty() && mic_audio != "converted" && mic_audio != "raw")
    return "Pick the audio sent to the server from the list.";
  const std::string &effort = settings.reasoning_effort;
  if (!effort.empty() && effort != "minimal" && effort != "low" && effort != "medium" && effort != "high" &&
      effort != "xhigh")
    return "Pick a reasoning effort from the list.";
  const std::string &detection = settings.turn_detection, &eagerness = settings.eagerness;
  if (detection != "server_vad" && detection != "semantic_vad")
    return "Pick how a turn ends from the list.";
  if (!eagerness.empty() && eagerness != "low" && eagerness != "medium" && eagerness != "high" && eagerness != "auto")
    return "Pick an eagerness from the list.";
  return "";
}

}  // namespace

void choose_turn_detection(Settings &settings) {
  if (settings.turn_detection.empty())
    settings.turn_detection = "semantic_vad";
}

std::string apply_settings_form(const Fields &fields, const Settings &current, Settings &out) {
  out = Settings();
  out.server = trimmed(field(fields, "server"));
  out.model = trimmed(field(fields, "model"));
  out.instructions = trimmed(field(fields, "instructions"));
  out.voice = trimmed(field(fields, "voice"));
  out.transcription_model = trimmed(field(fields, "transcription_model"));
  out.language = trimmed(field(fields, "language"));
  out.mic_audio = trimmed(field(fields, "mic_audio"));
  out.reasoning_effort = trimmed(field(fields, "reasoning_effort"));
  out.turn_detection = trimmed(field(fields, "turn_detection"));
  choose_turn_detection(out);
  out.eagerness = trimmed(field(fields, "eagerness"));

  const std::string typed_key = trimmed(field(fields, "api_key"));
  const bool remove_key = !field(fields, "remove_key").empty();
  if (!typed_key.empty())
    out.api_key = typed_key;
  else if (!remove_key)
    out.api_key = current.api_key;

  double speed = 0, tokens = 0, silence = 0, threshold = 0, padding = 0;
  const bool silence_ok = number(trimmed(field(fields, "silence_duration_ms")), 100, 10000, silence);
  const bool threshold_ok = number(trimmed(field(fields, "vad_threshold")), 0.05, 1.0, threshold);
  const bool padding_ok = number(trimmed(field(fields, "prefix_padding_ms")), 1, 5000, padding);
  out.silence_duration_ms = silence_ok ? static_cast<int>(silence) : 0;
  out.vad_threshold = threshold_ok ? static_cast<float>(threshold) : 0;
  out.prefix_padding_ms = padding_ok ? static_cast<int>(padding) : 0;
  const bool speed_ok = number(trimmed(field(fields, "speed")), 0.25, 1.5, speed);
  const bool tokens_ok = number(trimmed(field(fields, "max_output_tokens")), 1, 4096, tokens);
  out.speed = speed_ok ? static_cast<float>(speed) : 0;
  out.max_output_tokens = tokens_ok ? static_cast<int>(tokens) : 0;

  // a stored key must not be handed to another server by changing the address alone
  if (typed_key.empty() && !remove_key && !current.api_key.empty() &&
      without_slash(out.server) != without_slash(current.server))
    return "The server changed: type its API key again, or tick \"Remove the key\".";
  if (!speed_ok)
    return "Speed is a number from 0.25 to 1.5.";
  if (!tokens_ok)
    return "Longest answer is a number from 1 to 4096.";
  if (!silence_ok)
    return "The pause is a number from 100 to 10000 ms.";
  if (!threshold_ok)
    return "The speech threshold is a number from 0.05 to 1.";
  if (!padding_ok)
    return "Audio kept before speech is a number from 1 to 5000 ms.";
  return check(out);
}

}  // namespace admin
