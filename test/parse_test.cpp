// What the device makes of events modelship generates (events.py).
#include <cassert>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "realtime_json.h"
#include "server_events.h"

using namespace realtime;

int main(int, char **argv) {
  std::ifstream in(argv[1]);
  std::string line;
  TurnTracker turns;
  turns.advance();
  std::vector<std::string> read;
  while (std::getline(in, line)) {
    const ServerEvent event = read_server_event(line.c_str(), turns);
    if (event.kind == ServerEvent::Kind::REPLY_BEGAN)
      turns.begin_response();
    static const char *const KINDS[] = {"nothing", "report", "began", "audio", "not taken"};
    static const char *const REPORTS[] = {"connected",  "disconnected", "speech started", "speech stopped",
                                          "heard",      "answered",     "done",           "error"};
    std::string what = KINDS[static_cast<int>(event.kind)];
    if (event.kind == ServerEvent::Kind::REPORT)
      what = REPORTS[static_cast<int>(event.report)];
    char text[200];
    copy_string(event.value, text, sizeof(text));
    if (text[0] != '\0')
      what += std::string(": ") + text;
    if (event.question)
      what += " (a question)";
    read.push_back(what);
  }
  const std::vector<std::string> expected = {
      "speech started",
      "speech stopped",
      "heard: turn on the \"kitchen\" light please",
      "began",
      "audio: AAAA",
      "answered: On it? (a question)",
      "done",
      "error: rate_limit_exceeded",
      "error: model isn't ready",
      "not taken: No response to cancel is in progress.",
  };
  for (size_t i = 0; i < read.size() || i < expected.size(); i++) {
    if (i >= read.size() || i >= expected.size() || read[i] != expected[i]) {
      std::printf("FAIL event %zu: %s\n", i, i < read.size() ? read[i].c_str() : "missing");
      return 1;
    }
  }
  std::puts("modelship's events: ok");
}
