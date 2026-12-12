#pragma once

// What a server event means for the device, given whose turn it is. Plain C++, so it can be tested on a computer.

#include <cstddef>

#include "call_tracker.h"
#include "event.h"
#include "turn_tracker.h"

namespace realtime {

struct ServerEvent {
  enum class Kind : uint8_t {
    NOTHING,      // of no interest, or of a response that is no longer wanted
    REPORT,       // for the owner, as report
    REPLY_BEGAN,  // the current turn's response is beginning
    REPLY_AUDIO,  // a piece of its audio
    NOT_TAKEN,    // the server refused one of the device's own events; nothing depends on it
    SESSION_CREATED,  // the session is open
    LISTING_BEGAN,    // the server began to list an MCP server's tools
    LISTING_ENDED,    // a listing ended, completed or failed
  };
  Kind kind{Kind::NOTHING};
  EventKind report{EventKind::ERROR};
  // Where the string the event is about starts in the message, or nullptr: a report's text, the audio's base64,
  // a refusal's reason, a tool call's name.
  const char *value{nullptr};
  const char *detail{nullptr};  // a tool call's arguments
  bool question{false};  // an answer that ends by asking something
};

// message is one whole event. A speech_stopped is noted in turns; the caller begins a response. Tool calls are
// counted in calls.
ServerEvent read_server_event(const char *message, TurnTracker &turns, CallTracker &calls);
// Turns the JSON string of base64 starting at value into plain base64, in place, and returns its length.
size_t unescape_base64(char *value);

}  // namespace realtime
