#pragma once

// What the server reports, as the client hands it to its owner, and the rate of the audio both ways. Plain C++.

#include <cstdint>

namespace realtime {

static constexpr uint32_t REPLY_RATE = 24000;  // the PCM rate the Realtime spec takes

enum class EventKind : uint8_t {
  CONNECTED,
  DISCONNECTED,  // also when the connection could not be opened; text: what the transport reported
  SPEECH_STARTED,
  SPEECH_STOPPED,
  USER_TRANSCRIPT,       // text: what the server heard
  ASSISTANT_TRANSCRIPT,  // text: what it answered
  RESPONSE_DONE,
  ERROR,                 // text: the server's message; also a response that failed
};

struct Event {
  EventKind kind;
  uint32_t connection;  // the one it came from
  bool question;        // ASSISTANT_TRANSCRIPT: whether the answer ends by asking something
  char text[200];
};

}  // namespace realtime
