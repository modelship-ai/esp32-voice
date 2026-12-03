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
  full.instructions = "Say \"hi\".\nThen C:\\ and\ta tab, caf\xc3\xa9.";
  full.voice = "af_heart";
  full.language = "en";
  full.speed = 1.25f;
  full.max_output_tokens = 500;
  full.reasoning_effort = "low";
  for (const Settings &settings : {bare, full})
    std::printf("%s\n%s\n", realtime::connect_url(settings).c_str(), realtime::session_update(settings, 24000).c_str());
}
