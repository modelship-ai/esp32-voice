// Reading server events: whose responses are taken, and what an interruption tells the server.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

#include "realtime_json.h"
#include "server_events.h"
#include "spoken_item.h"

using namespace realtime;
using Kind = ServerEvent::Kind;

static ServerEvent read(const char *message, TurnTracker &turns) {
  const ServerEvent event = read_server_event(message, turns);
  if (event.kind == Kind::REPLY_BEGAN)
    turns.begin_response();  // as the receiving side does
  return event;
}

static const char *const CREATED = R"({"type":"response.created","response":{"id":"r"}})";
static const char *const DELTA = R"({"type":"response.output_audio.delta","item_id":"item_1","delta":"AAAA"})";
static const char *const DONE = R"({"type":"response.done","response":{"status":"completed"}})";
static const char *const STOPPED = R"({"type":"input_audio_buffer.speech_stopped"})";

static void turns_own_their_responses() {
  TurnTracker turns;
  turns.advance();
  assert(read(CREATED, turns).kind == Kind::NOTHING);  // nothing was said yet
  assert(read(DELTA, turns).kind == Kind::NOTHING);
  assert(read(STOPPED, turns).report == EventKind::SPEECH_STOPPED);
  assert(read(CREATED, turns).kind == Kind::REPLY_BEGAN);
  const ServerEvent audio = read(DELTA, turns);
  assert(audio.kind == Kind::REPLY_AUDIO && std::strncmp(audio.value, "AAAA\"", 5) == 0);
  assert(read(DONE, turns).report == EventKind::RESPONSE_DONE);

  turns.advance();  // interrupted: the rest of that response is no one's
  assert(read(DELTA, turns).kind == Kind::NOTHING);
  assert(read(DONE, turns).kind == Kind::NOTHING);
  assert(read(CREATED, turns).kind == Kind::NOTHING);  // nor is one the old turn begins late
  read(STOPPED, turns);
  assert(read(CREATED, turns).kind == Kind::REPLY_BEGAN);

  turns.advance();
  turns.heard();  // the device ended the turn itself
  assert(read(CREATED, turns).kind == Kind::REPLY_BEGAN);
}

static void errors() {
  TurnTracker turns;
  turns.advance();
  const ServerEvent ours =
      read(R"({"type":"error","event_id":"event_9","error":{"message":"too late","event_id":"device"}})", turns);
  assert(ours.kind == Kind::NOT_TAKEN && std::strncmp(ours.value, "too late", 8) == 0);
  const ServerEvent theirs = read(R"({"type":"error","event_id":"event_9","error":{"message":"broken"}})", turns);
  assert(theirs.kind == Kind::REPORT && theirs.report == EventKind::ERROR);
  read(STOPPED, turns);
  read(CREATED, turns);
  const ServerEvent failed = read(
      R"({"type":"response.done","response":{"status":"failed","status_details":{"error":{"code":"rate_limit"}}}})",
      turns);
  assert(failed.report == EventKind::ERROR && std::strncmp(failed.value, "rate_limit", 10) == 0);
  assert(read("{}", turns).kind == Kind::NOTHING);
  assert(read(R"({"type":"rate_limits.updated"})", turns).kind == Kind::NOTHING);
}

static void answers() {
  TurnTracker turns;
  turns.advance();
  read(STOPPED, turns);
  read(CREATED, turns);
  assert(read(R"({"type":"response.output_audio_transcript.done","transcript":"Fish?"})", turns).question);
  assert(!read(R"({"type":"response.output_audio_transcript.done","transcript":"Fish."})", turns).question);
  for (const char *question : {"Do you eat fish?\"", "Fish or meat? \"", "He asked \\\"why?\\\"\"", "Ready?\\n\"",
                               "(really?)\"", "\xe5\xa5\xbd\xe5\x90\x97\xef\xbc\x9f\""})
    assert(ends_with_question(question));
  for (const char *other : {"Here you go.\"", "Why? Because.\"", "\"", "?x\"", "a \\\"quote\\\"\""})
    assert(!ends_with_question(other));
  assert(!ends_with_question(nullptr));
}

static void audio_and_truncation() {
  char delta[] = "ab\\/cd+/==\",\"x\":1";
  const size_t len = unescape_base64(delta);
  assert(std::string(delta, len) == "ab/cd+/==");

  SpokenItem item;
  assert(item.truncate_after(1000).empty());  // nothing spoken
  item.note("item_1", 4800);
  item.note("item_1", 9600);  // more of the same: it still starts at 4800
  const std::string event = item.truncate_after(4800 + 48 * 1500);
  assert(event.find("\"item_id\":\"item_1\"") != std::string::npos);
  assert(event.find("\"audio_end_ms\":1500") != std::string::npos);
  assert(item.truncate_after(1000000).empty());  // told once
  item.note("item_2", 48000);
  assert(item.truncate_after(4800).empty());  // none of it was heard
}

int main() {
  turns_own_their_responses();
  errors();
  answers();
  audio_and_truncation();
  std::puts("protocol: ok");
}
