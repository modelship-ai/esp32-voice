#include "server_events.h"

#include <cstring>

#include "realtime_json.h"
#include "session_message.h"

namespace realtime {

namespace {

ServerEvent report(EventKind kind, const char *value = nullptr, bool question = false) {
  return {ServerEvent::Kind::REPORT, kind, value, question};
}

ServerEvent of_kind(ServerEvent::Kind kind, const char *value = nullptr) {
  return {kind, EventKind::ERROR, value, false};
}

// An event of a response, taken only while that response is the current turn's.
ServerEvent response_event(const char *type, const char *message, const TurnTracker &turns) {
  if (string_is(type, "response.created"))
    return turns.awaiting() ? of_kind(ServerEvent::Kind::REPLY_BEGAN) : ServerEvent{};
  if (!turns.answering())
    return {};
  if (string_is(type, "response.output_audio.delta"))
    return of_kind(ServerEvent::Kind::REPLY_AUDIO, string_value(message, "\"delta\""));
  if (string_is(type, "response.output_audio_transcript.done")) {
    const char *transcript = string_value(message, "\"transcript\"");
    return report(EventKind::ASSISTANT_TRANSCRIPT, transcript, ends_with_question(transcript));
  }
  if (string_is(type, "response.done")) {
    if (!has_value(message, "\"status\"", "failed"))
      return report(EventKind::RESPONSE_DONE);
    const char *why = string_value(message, "\"message\"");
    return report(EventKind::ERROR, why != nullptr ? why : string_value(message, "\"code\""));
  }
  return {};
}

}  // namespace

ServerEvent read_server_event(const char *message, TurnTracker &turns) {
  const char *type = string_value(message, "\"type\"");
  if (type == nullptr)
    return {};
  if (std::strncmp(type, "response.", 9) == 0)
    return response_event(type, message, turns);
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
