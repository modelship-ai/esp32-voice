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
  // the rate the microphone's audio is sent at: "raw" is the microphone's own; anything else converts it to the
  // reply's rate, which every server takes
  std::string mic_audio;
  float speed{0};        // of the spoken reply
  int max_output_tokens{0};
  std::string reasoning_effort;
  // how the server finds the end of a turn: "server_vad" after a set pause, "semantic_vad" by judging the speech.
  // Only the fields of the chosen kind are sent.
  std::string turn_detection;
  std::string eagerness;  // semantic_vad's
  int silence_duration_ms{0};  // server_vad's, as are the next two
  float vad_threshold{0};
  int prefix_padding_ms{0};
};

}  // namespace realtime
