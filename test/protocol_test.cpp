// Reading server events: whose responses are taken, and what an interruption tells the server.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

#include "listing_gate.h"
#include "realtime_json.h"
#include "server_events.h"
#include "session_message.h"
#include "spoken_item.h"

using namespace realtime;
using Kind = ServerEvent::Kind;

static CallTracker calls;

static ServerEvent read(const char *message, TurnTracker &turns) {
  const ServerEvent event = read_server_event(message, turns, calls);
  if (event.kind == Kind::REPLY_BEGAN)
    turns.begin_response();  // as the receiving side does
  return event;
}

static const char *const CREATED = R"({"type":"response.created","response":{"id":"r"}})";
static const char *const DELTA = R"({"type":"response.output_audio.delta","item_id":"item_1","delta":"AAAA"})";
static const char *const DONE = R"({"type":"response.done","response":{"status":"completed"}})";
static const char *const STOPPED = R"({"type":"input_audio_buffer.speech_stopped"})";

static bool declares(const std::string &update, const char *way, uint32_t rate) {
  const std::string format = std::string("\"") + way + "\":{\"format\":{\"type\":\"audio/pcm\",\"rate\":" +
                             std::to_string(rate) + "}";
  return update.find(format) != std::string::npos;
}

static void the_microphone_is_declared_at_the_rate_it_is_sent() {
  Settings settings;  // nothing chosen: converted
  Target target = make_target(settings, 16000);
  assert(target.input_rate == REPLY_RATE && declares(target.session_update, "input", REPLY_RATE));
  assert(declares(target.session_update, "output", REPLY_RATE));
  settings.mic_audio = "converted";
  assert(input_rate(settings, 16000) == REPLY_RATE);
  settings.mic_audio = "raw";
  target = make_target(settings, 16000);
  assert(target.input_rate == 16000 && declares(target.session_update, "input", 16000));
  assert(declares(target.session_update, "output", REPLY_RATE));  // the reply is the speaker's
}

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

static const char *const CALLS_DONE = R"({"type":"response.done","response":{"status":"completed","output":[
  {"type":"message","role":"assistant"},
  {"type":"mcp_call","id":"call_1","server_label":"home","name":"intent__HassTurnOn","arguments":"{\"area\":\"Living Room\"}"},
  {"type":"mcp_call","id":"call_2","server_label":"home","name":"other","arguments":"{}"}]}})";
static const char *const CALL_ENDED = R"({"type":"response.mcp_call.completed","item_id":"call_1"})";
static const char *const CALL_FAILED = R"({"type":"response.mcp_call.failed","item_id":"call_2"})";

static const char *const CALL_WRITTEN = R"({"type":"response.mcp_call_arguments.done","item_id":"call_1","arguments":"{}"})";
static const char *const OTHER_WRITTEN = R"({"type":"response.mcp_call_arguments.done","item_id":"call_2","arguments":"{}"})";

static void tool_calls() {
  TurnTracker turns;
  turns.advance();
  read(STOPPED, turns);
  read(CREATED, turns);
  read(CALL_WRITTEN, turns);
  read(OTHER_WRITTEN, turns);
  // a response that holds calls is not the end of the turn; the server runs them afterwards
  const ServerEvent started = read(CALLS_DONE, turns);
  assert(started.kind == Kind::REPORT && started.report == EventKind::TOOLS_STARTED);
  assert(std::strncmp(started.value, "intent__HassTurnOn\"", 19) == 0);
  assert(std::strncmp(started.detail, R"({\"area\":)", 10) == 0);  // as the server wrote it, escaped
  assert(read(CALL_ENDED, turns).kind == Kind::NOTHING);  // one of two
  assert(read(CALL_FAILED, turns).report == EventKind::TOOLS_DONE);  // a failed call ends too

  // the next response goes on with the reply, and the turn ends with one that holds no call
  turns.chain();
  assert(read(CREATED, turns).kind == Kind::REPLY_BEGAN && turns.chained());
  assert(read(DONE, turns).report == EventKind::RESPONSE_DONE);

  // the calls may end before the response is heard to be done
  read(CREATED, turns);
  read(CALL_WRITTEN, turns);
  read(OTHER_WRITTEN, turns);
  assert(read(CALL_ENDED, turns).kind == Kind::NOTHING);
  assert(read(CALL_FAILED, turns).kind == Kind::NOTHING);
  assert(read(CALLS_DONE, turns).report == EventKind::TOOLS_DONE);

  // an interrupted response's calls end late, and are not the next response's
  turns.advance();
  turns.heard();
  read(CREATED, turns);
  read(R"({"type":"response.mcp_call_arguments.done","item_id":"call_3","arguments":"{}"})", turns);
  assert(read(R"({"type":"response.done","response":{"output":[{"type":"mcp_call","name":"next"}]}})", turns).report ==
         EventKind::TOOLS_STARTED);
  assert(read(CALL_ENDED, turns).kind == Kind::NOTHING);
  assert(read(CALL_FAILED, turns).kind == Kind::NOTHING);
  assert(read(R"({"type":"response.mcp_call.completed","item_id":"call_3"})", turns).report == EventKind::TOOLS_DONE);

  // calls of a response nobody waits for any more are no one's
  turns.advance();
  assert(!turns.chained());
  assert(read(CALLS_DONE, turns).kind == Kind::NOTHING);
  assert(read(CALL_ENDED, turns).kind == Kind::NOTHING);
}

static void tool_listing_events() {
  TurnTracker turns;
  assert(read(R"({"type":"session.created","session":{"id":"sess_1"}})", turns).kind == Kind::SESSION_CREATED);
  assert(read(R"({"type":"mcp_list_tools.in_progress","item_id":"mcp_1"})", turns).kind == Kind::LISTING_BEGAN);
  assert(read(R"({"type":"mcp_list_tools.completed","item_id":"mcp_1"})", turns).kind == Kind::LISTING_ENDED);
  assert(read(R"({"type":"mcp_list_tools.failed","item_id":"mcp_2"})", turns).kind == Kind::LISTING_ENDED);
  // the listing is also an item of the conversation; the device has no use for that event
  assert(read(R"({"type":"conversation.item.added","item":{"type":"mcp_list_tools"}})", turns).kind == Kind::NOTHING);
}

static void tools_are_waited_for() {
  using Wait = ListingGate::Wait;
  ListingGate gate;

  // a server that lists: the audio goes once every listing ended
  gate.begin(1000);
  assert(gate.check(1000) == Wait::WAITING);
  gate.session_created(1100);
  gate.listing_began();
  gate.listing_began();
  assert(gate.check(1500) == Wait::WAITING);  // longer than a server that lists nothing is waited for
  gate.listing_ended();
  assert(gate.check(1600) == Wait::WAITING);  // one of two
  gate.listing_ended();
  assert(gate.check(1700) == Wait::LISTED && gate.waited_ms(1700) == 700);
  assert(gate.check(9000) == Wait::LISTED);  // once it may, it may

  // a server that lists nothing: a moment after session.created
  gate.begin(5000);
  gate.session_created(5100);
  assert(gate.check(5100 + ListingGate::ANNOUNCE_MS - 1) == Wait::WAITING);
  assert(gate.check(5100 + ListingGate::ANNOUNCE_MS) == Wait::NONE);

  // a listing announced inside that moment is waited for, however long it takes up to the limit
  gate.begin(8000);
  gate.session_created(8100);
  gate.listing_began();
  assert(gate.check(8100 + ListingGate::ANNOUNCE_MS) == Wait::WAITING);
  assert(gate.check(8000 + ListingGate::GIVE_UP_MS - 1) == Wait::WAITING);
  assert(gate.check(8000 + ListingGate::GIVE_UP_MS) == Wait::GAVE_UP);

  // no session.created at all: the limit still ends the wait, across the clock's wrap
  gate.begin(0xFFFFFF00u);
  assert(gate.check(0xFFFFFF00u + 100) == Wait::WAITING);
  assert(gate.check(0xFFFFFF00u + ListingGate::GIVE_UP_MS) == Wait::GAVE_UP);

  // a new connection starts over: what the last one saw does not count
  gate.begin(20000);
  assert(gate.check(20000) == Wait::WAITING);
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

static void answers_without_tools() {
  const std::string plain = response_message();
  assert(plain.find("\"response.create\"") != std::string::npos && plain.find("tool_choice") == std::string::npos);
  const std::string without = response_without_tools_message();
  assert(without.find("\"type\":\"response.create\"") != std::string::npos);
  assert(without.find("\"response\":{\"tool_choice\":\"none\"}") != std::string::npos);
  const std::string answer_now = answer_now_message();
  assert(answer_now.find("\"type\":\"conversation.item.create\"") != std::string::npos);
  assert(answer_now.find("\"item\":{\"type\":\"message\",\"role\":\"user\",\"content\":[{\"type\":\"input_text\","
                         "\"text\":\"{\\\"tool_choice\\\": \\\"none\\\"}\"}]}") != std::string::npos);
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
  the_microphone_is_declared_at_the_rate_it_is_sent();
  turns_own_their_responses();
  tool_calls();
  tool_listing_events();
  answers_without_tools();
  tools_are_waited_for();
  errors();
  answers();
  audio_and_truncation();
  std::puts("protocol: ok");
}
