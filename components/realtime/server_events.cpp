#include "server_events.h"

#include <cstring>

#include "realtime_json.h"
#include "session_message.h"

namespace realtime {

namespace {

ServerEvent report(EventKind kind, const char *value = nullptr, bool question = false,
                   const char *detail = nullptr) {
  return {ServerEvent::Kind::REPORT, kind, value, detail, question};
}

ServerEvent of_kind(ServerEvent::Kind kind, const char *value = nullptr) {
  return {kind, EventKind::ERROR, value, nullptr, false};
}

// The end of a response that holds tool calls: the first call's name and arguments, for the log. The server runs
// them after the response is done, so they have usually not ended yet.
ServerEvent tool_calls(const char *message, bool all_ended) {
  const char *call = std::strstr(message, "\"mcp_call\"");
  const EventKind kind = all_ended ? EventKind::TOOLS_DONE : EventKind::TOOLS_STARTED;
  return report(kind, string_value(call, "\"name\""), false, string_value(call, "\"arguments\""));
}

std::string item_id(const char *message) {
  char id[80];
  copy_string(string_value(message, "\"item_id\""), id, sizeof(id));
  return id;
}

// An event of a response, taken only while that response is the current turn's.
ServerEvent response_event(const char *type, const char *message, const TurnTracker &turns, CallTracker &calls) {
  if (string_is(type, "response.created")) {
    if (!turns.awaiting())
      return {};
    calls.begin();
    return of_kind(ServerEvent::Kind::REPLY_BEGAN);
  }
  if (!turns.answering())
    return {};
  if (string_is(type, "response.output_audio.delta"))
    return of_kind(ServerEvent::Kind::REPLY_AUDIO, string_value(message, "\"delta\""));
  if (string_is(type, "response.output_audio_transcript.done")) {
    const char *transcript = string_value(message, "\"transcript\"");
    return report(EventKind::ASSISTANT_TRANSCRIPT, transcript, ends_with_question(transcript));
  }
  if (string_is(type, "response.mcp_call_arguments.done")) {
    calls.announced(item_id(message));
    return {};
  }
  if (string_is(type, "response.mcp_call.completed") || string_is(type, "response.mcp_call.failed"))
    return calls.ended(item_id(message)) ? report(EventKind::TOOLS_DONE) : ServerEvent{};
  if (string_is(type, "response.done")) {
    if (has_value(message, "\"status\"", "failed")) {
      const char *why = string_value(message, "\"message\"");
      return report(EventKind::ERROR, why != nullptr ? why : string_value(message, "\"code\""));
    }
    const size_t held = count_values(message, "\"type\"", "mcp_call");
    if (held == 0)
      return report(EventKind::RESPONSE_DONE);
    return tool_calls(message, calls.responded(static_cast<uint32_t>(held)));
  }
  return {};
}

}  // namespace

ServerEvent read_server_event(const char *message, TurnTracker &turns, CallTracker &calls) {
  const char *type = string_value(message, "\"type\"");
  if (type == nullptr)
    return {};
  if (std::strncmp(type, "response.", 9) == 0)
    return response_event(type, message, turns, calls);
  if (string_is(type, "session.created"))
    return of_kind(ServerEvent::Kind::SESSION_CREATED);
  if (string_is(type, "mcp_list_tools.in_progress"))
    return of_kind(ServerEvent::Kind::LISTING_BEGAN);
  if (string_is(type, "mcp_list_tools.completed") || string_is(type, "mcp_list_tools.failed"))
    return of_kind(ServerEvent::Kind::LISTING_ENDED);
  if (string_is(type, "input_audio_buffer.speech_started"))
    return report(EventKind::SPEECH_STARTED);
  if (string_is(type, "input_audio_buffer.speech_stopped")) {
    turns.heard();
    return report(EventKind::SPEECH_STOPPED);
  }
  if (string_is(type, "conversation.item.input_audio_transcription.completed"))
    return report(EventKind::USER_TRANSCRIPT, string_value(message, "\"transcript\""));
  // an interrupt, a clear or a commit that came too late, say
  if (string_is(type, "error") && has_value(message, "\"event_id\"", DEVICE_EVENT_ID))
    return of_kind(ServerEvent::Kind::NOT_TAKEN, string_value(message, "\"message\""));
  if (string_is(type, "error") || string_is(type, "conversation.item.input_audio_transcription.failed"))
    return report(EventKind::ERROR, string_value(message, "\"message\""));
  return {};
}

size_t unescape_base64(char *value) {
  size_t len = 0;
  for (const char *p = value; *p != '\0' && *p != '"'; p++) {
    if (*p != '\\')  // JSON may write base64's / as \/
      value[len++] = *p;
  }
  return len;
}

}  // namespace realtime
