#pragma once

// What the device's owner chooses about the server and its sessions. Plain C++.

#include <string>

namespace realtime {

// An empty string or a 0 is not sent, so the server's own default applies. server and model are required.
struct Settings {
  std::string server;  // the API's base address: "ws://host:8000/modelship/v1" or "wss://api.openai.com/v1"
  std::string model;
  std::string api_key;       // sent as a Bearer token; a secret, never logged
  std::string instructions;  // the system prompt
  std::string voice;
  std::string transcription_model;  // writes out what was said; OpenAI wants it named with a language
  std::string language;             // of the speech, for the server's transcription
  float speed{0};        // of the spoken reply
  int max_output_tokens{0};
  std::string reasoning_effort;
};

}  // namespace realtime
