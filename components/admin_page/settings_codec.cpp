#include "settings_codec.h"

#include <cstdio>
#include <cstdlib>

namespace admin {

using ::realtime::Settings;

namespace {

// Each text field under its stored name.
struct TextField {
  const char *name;
  std::string Settings::*value;
};
const TextField TEXT_FIELDS[] = {
    {"server", &Settings::server},
    {"model", &Settings::model},
    {"api_key", &Settings::api_key},
    {"instructions", &Settings::instructions},
    {"voice", &Settings::voice},
    {"transcription_model", &Settings::transcription_model},
    {"language", &Settings::language},
    {"mic_audio", &Settings::mic_audio},
    {"reasoning_effort", &Settings::reasoning_effort},
    {"turn_detection", &Settings::turn_detection},
    {"eagerness", &Settings::eagerness},
};

const char HEADER[] = "settings 1\n";

// "name length\nvalue\n": the length lets a value hold anything.
void put(std::string &out, const char *name, const std::string &value) {
  out += name;
  out += ' ' + std::to_string(value.size()) + '\n' + value + '\n';
}

}  // namespace

std::string encode_settings(const Settings &settings) {
  std::string out = HEADER;
  for (const TextField &field : TEXT_FIELDS)
    put(out, field.name, settings.*field.value);
  char decimal[16];
  std::snprintf(decimal, sizeof(decimal), "%.2f", static_cast<double>(settings.speed));
  put(out, "speed", decimal);
  put(out, "max_output_tokens", std::to_string(settings.max_output_tokens));
  put(out, "silence_duration_ms", std::to_string(settings.silence_duration_ms));
  std::snprintf(decimal, sizeof(decimal), "%.2f", static_cast<double>(settings.vad_threshold));
  put(out, "vad_threshold", decimal);
  put(out, "prefix_padding_ms", std::to_string(settings.prefix_padding_ms));
  return out;
}

bool decode_settings(const std::string &stored, Settings &settings) {
  if (stored.compare(0, sizeof(HEADER) - 1, HEADER) != 0)
    return false;
  Settings found;
  size_t at = sizeof(HEADER) - 1;
  while (at < stored.size()) {
    const size_t space = stored.find(' ', at);
    const size_t line = space == std::string::npos ? space : stored.find('\n', space);
    if (line == std::string::npos)
      return false;
    const std::string name = stored.substr(at, space - at);
    const size_t length = std::strtoul(stored.c_str() + space + 1, nullptr, 10);
    if (length >= stored.size() - line - 1 || stored[line + 1 + length] != '\n')
      return false;
    const std::string value = stored.substr(line + 1, length);
    for (const TextField &field : TEXT_FIELDS) {
      if (name == field.name)
        found.*field.value = value;
    }
    if (name == "speed")
      found.speed = std::strtof(value.c_str(), nullptr);
    if (name == "max_output_tokens")
      found.max_output_tokens = std::atoi(value.c_str());
    if (name == "silence_duration_ms")
      found.silence_duration_ms = std::atoi(value.c_str());
    if (name == "vad_threshold")
      found.vad_threshold = std::strtof(value.c_str(), nullptr);
    if (name == "prefix_padding_ms")
      found.prefix_padding_ms = std::atoi(value.c_str());
    at = line + length + 2;
  }
  settings = found;
  return true;
}

}  // namespace admin
