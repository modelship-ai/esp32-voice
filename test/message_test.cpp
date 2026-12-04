// Prints what a device would open a connection with, for session_check.py to hold against modelship.
#include <cstdio>

#include "session_message.h"

using realtime::Settings;

int main() {
  Settings bare;
  bare.server = "ws://host:8000/modelship/v1/";
  bare.model = "assistant";
  Settings full = bare;
  full.server = "wss://api.openai.com/v1";
  full.model = "a model/2";
  full.api_key = "sk-test_1.2";
  full.instructions = "Say \"hi\".\nThen C:\\ and\ta tab, caf\xc3\xa9.";
  full.voice = "af_heart";
  full.transcription_model = "a-transcriber";
  full.language = "en";
  full.speed = 1.25f;
  full.max_output_tokens = 500;
  full.reasoning_effort = "low";
  full.turn_detection = "semantic_vad";
  full.eagerness = "low";
  full.silence_duration_ms = 900;  // of the other kind: not sent
  for (const Settings &settings : {bare, full}) {
    const realtime::Target target = realtime::make_target(settings, 24000);
    std::printf("%s\n%s\n", target.url.c_str(), target.session_update.c_str());
  }
  // a key with a line break must not become headers of its own
  Settings broken = full;
  broken.api_key = "k\r\nX-Injected: 1";
  for (const Settings &settings : {bare, full, broken}) {
    std::string headers = realtime::request_headers(settings);
    for (size_t at = headers.find("\r\n"); at != std::string::npos; at = headers.find("\r\n"))
      headers.replace(at, 2, "|");
    std::printf("%s\n", headers.c_str());
  }
  std::printf("%s\n%s\n%s\n%s\n%s\n", realtime::clear_message().c_str(), realtime::cancel_message().c_str(),
              realtime::truncate_message("item_1", 1500).c_str(), realtime::commit_message().c_str(),
              realtime::response_message().c_str());
  Settings pause = full;
  pause.turn_detection = "server_vad";
  pause.vad_threshold = 0.6f;
  pause.prefix_padding_ms = 200;
  std::printf("%s\n", realtime::session_update(pause, 24000).c_str());
}
