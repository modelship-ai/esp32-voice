// The conversation's rules, against a device that only writes down what it is asked to do, on a clock the test
// moves.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "conversation.h"

using realtime::Conversation;
using realtime::Event;
using realtime::EventKind;
using realtime::State;

static int failed = 0;
static std::string current;

static void check(bool ok, const char *what) {
  if (!ok) {
    std::printf("FAIL %s: %s\n", current.c_str(), what);
    failed++;
  }
}

struct Device : realtime::ConversationHost {
  uint32_t now{1000};
  uint32_t quiet{0};
  bool network{true};
  bool waiting{false};  // reply audio not yet played
  bool listening{false};
  std::vector<std::string> done;  // what was asked of the connection and the reply, in order
  std::string shown;

  uint32_t now_ms() override { return this->now; }
  bool online() override { return this->network; }
  void connect() override { this->done.push_back("connect"); }
  void next_turn() override { this->done.push_back("next_turn"); }
  void close() override { this->done.push_back("close"); }
  void clear_input() override { this->done.push_back("clear_input"); }
  void commit_turn() override { this->done.push_back("commit_turn"); }
  void continue_turn() override { this->done.push_back("continue_turn"); }
  void continue_turn_without_tools() override { this->done.push_back("continue_turn_without_tools"); }
  uint32_t quiet_ms() override { return this->quiet; }
  bool reply_waiting() override { return this->waiting; }
  void listen(bool on) override { this->listening = on; }
  void new_reply() override {}
  void interrupt_reply(bool complete) override { this->done.push_back(complete ? "interrupt complete" : "interrupt"); }
  void silence_reply() override {}
  void show(const char *state) override { this->shown = state; }
  void turn_over(const char *, uint32_t) override {}
  void info(const std::string &) override {}
  void warn(const std::string &) override {}

  // Whether what was asked since the last look is exactly expected.
  bool did(const std::vector<std::string> &expected) {
    const bool same = this->done == expected;
    if (!same) {
      std::printf("  asked:");
      for (const std::string &each : this->done)
        std::printf(" [%s]", each.c_str());
      std::printf("\n");
    }
    this->done.clear();
    return same;
  }
};

struct Run {
  Device device;
  Conversation talk{device};

  // most of the rules show with listening again on, and a kept conversation
  Run() { this->talk.set_options(true, 5 * 60000); }
  void send(EventKind kind, const char *text = "", bool question = false) {
    Event event{kind, 1, question, {}};
    std::strncpy(event.text, text, sizeof(event.text) - 1);
    this->talk.handle(event);
  }
  void wait(uint32_t ms) {
    this->device.now += ms;
    this->talk.tick();
  }
  // from nothing, or from a kept connection, to listening
  void start() {
    const bool kept = this->talk.expects_events();
    this->talk.wake();
    if (!kept)
      this->send(EventKind::CONNECTED);
  }
  // from listening to the reply playing
  void ask(bool question = false) {
    this->send(EventKind::SPEECH_STARTED);
    this->send(EventKind::SPEECH_STOPPED);
    this->send(EventKind::ASSISTANT_TRANSCRIPT, "an answer", question);
    this->talk.playback({true, false, this->device.now});
  }
  // the whole reply arrives and is heard
  void hear_it() {
    this->send(EventKind::RESPONSE_DONE);
    this->talk.playback({true, true, this->device.now});
  }
  bool is(State state) const { return this->talk.state() == state; }
};

static void a_turn() {
  current = "a turn";
  Run run;
  run.talk.wake();
  check(run.is(State::CONNECTING) && run.device.listening && run.device.did({"connect"}), "connects and listens");
  run.send(EventKind::CONNECTED);
  check(run.is(State::LISTENING), "listening once up");
  run.send(EventKind::SPEECH_STARTED);
  run.send(EventKind::SPEECH_STOPPED);
  check(run.is(State::THINKING) && !run.device.listening, "stops hearing when speech stops");
  run.talk.playback({false, false, run.device.now});
  check(run.is(State::THINKING), "still thinking before the first sound");
  run.talk.playback({true, false, run.device.now});
  check(run.is(State::SPEAKING) && run.device.shown == "speaking", "speaking once it plays");
  run.hear_it();
  check(run.is(State::FOLLOWING) && run.device.listening && run.device.did({"next_turn"}), "listens again after");
}

static void follow_ups() {
  current = "follow-up listening";
  {
    Run run;
    run.start(), run.ask(false), run.hear_it();
    run.wait(3900);
    check(run.is(State::FOLLOWING), "waits 4 s after a statement");
    run.device.done.clear();
    run.wait(200);
    check(run.is(State::IDLE) && run.device.shown == "idle" && run.device.did({}), "then rests, connection kept");
  }
  {
    Run run;
    run.start(), run.ask(true), run.hear_it();
    run.wait(7900);
    check(run.is(State::FOLLOWING), "waits 8 s after a question");
    run.wait(200);
    check(run.is(State::IDLE), "then rests");
  }
  {
    Run run;
    run.start(), run.ask(), run.hear_it();
    run.send(EventKind::SPEECH_STARTED);
    check(run.is(State::LISTENING) && run.device.shown == "listening", "speech turns it into a turn");
  }
  {
    Run run;
    run.talk.set_options(false, 5 * 60000);
    run.start(), run.ask(), run.hear_it();
    check(run.is(State::IDLE) && !run.device.listening, "off: rests after the reply");
  }
}

static void memory() {
  current = "memory";
  {
    Run run;
    run.talk.set_options(false, 60000);
    run.start(), run.ask(), run.hear_it();
    run.device.done.clear();
    run.wait(59000);
    run.talk.wake();
    check(run.is(State::LISTENING) && run.device.did({"next_turn"}), "the same conversation within the time");
    run.ask(), run.hear_it();
    run.device.done.clear();
    run.wait(60000);
    check(run.device.did({"close"}), "forgotten after it");
    run.talk.wake();
    check(run.is(State::CONNECTING) && run.device.did({"connect"}), "then a new one");
  }
  {
    Run run;
    run.talk.set_options(false, 0);
    run.start(), run.device.done.clear(), run.ask(), run.hear_it();
    check(run.device.did({"close"}), "off: closed after the reply");
  }
  {
    Run run;
    run.talk.set_options(false, 60 * 60000);  // longer than a session lasts
    run.start();
    const uint32_t opened = run.device.now;
    run.ask(), run.hear_it();
    run.device.done.clear();
    run.device.now = opened + 54 * 60000;
    run.talk.wake();
    check(run.device.did({"next_turn"}), "a session of 54 minutes is still used");
    run.ask(), run.hear_it();
    run.device.done.clear();
    run.device.now = opened + 56 * 60000;
    run.talk.wake();
    check(run.device.did({"close", "connect"}), "a session about to end is not used");
  }
  {
    Run run;
    run.talk.set_options(false, 60000);
    run.start(), run.ask(), run.hear_it();
    run.device.done.clear();
    run.device.quiet = 41000;
    run.wait(1);
    check(run.device.did({"close"}), "a server gone quiet loses it");
  }
  {
    Run run;
    run.talk.set_options(false, 60000);
    run.start(), run.ask(), run.hear_it();
    run.device.done.clear();
    run.send(EventKind::DISCONNECTED, "closed");
    check(run.device.did({"close"}) && !run.talk.expects_events(), "so does the server closing");
    check(run.talk.last_problem().empty(), "which is no problem to report");
  }
  {
    Run run;
    run.talk.set_options(false, 60000);
    run.start(), run.ask(), run.hear_it();
    run.device.done.clear();
    run.talk.settings_changed();
    check(run.device.did({"close"}), "and new settings");
  }
}

static void button() {
  current = "button";
  {
    Run run;
    run.start(), run.ask();
    run.device.done.clear();
    run.talk.press();
    check(run.is(State::IDLE) && run.device.did({"interrupt"}), "stops a reply, keeping the conversation");
  }
  {
    Run run;
    run.start(), run.ask(), run.send(EventKind::RESPONSE_DONE);
    run.device.done.clear();
    run.talk.press();
    check(run.device.did({"interrupt complete"}), "a finished response is not cancelled");
  }
  {
    Run run;
    run.start(), run.ask(), run.hear_it();
    run.device.done.clear();
    run.talk.press();
    check(run.is(State::IDLE) && run.device.did({"close"}), "while listening unasked, forgets it");
  }
  {
    Run run;
    run.start();
    run.device.done.clear();
    run.talk.press();
    check(run.is(State::IDLE) && run.device.did({"clear_input", "close"}), "cancels a first question");
  }
  {
    Run run;
    run.talk.press();
    check(run.is(State::CONNECTING), "starts a turn");
    run.talk.press();
    check(run.is(State::IDLE), "and cancels it while connecting");
  }
}

static void wake_word() {
  current = "wake word";
  {
    Run run;
    run.start(), run.ask();
    run.device.done.clear();
    run.talk.wake();
    check(run.is(State::LISTENING) && run.device.listening && run.device.did({"interrupt", "next_turn"}),
          "interrupts a reply and listens");
  }
  {
    Run run;
    run.start(), run.ask(), run.hear_it();
    run.device.done.clear();
    run.talk.wake();
    check(run.is(State::LISTENING) && run.device.did({"next_turn"}), "starts the unasked turn over");
  }
  {
    Run run;
    run.start(), run.ask(), run.hear_it();
    run.send(EventKind::SPEECH_STARTED);
    run.device.done.clear();
    run.talk.wake();
    check(run.device.did({"next_turn"}), "even once its speech was heard");
  }
  {
    Run run;
    run.start();
    run.device.done.clear();
    run.talk.wake();
    check(run.is(State::LISTENING) && run.device.did({}), "changes nothing in an asked turn");
  }
  {
    Run run;
    run.device.network = false;
    run.talk.wake();
    check(run.is(State::IDLE) && run.device.shown == "error" && run.device.did({}), "no network: shows an error");
  }
}

static void silence_and_long_speech() {
  current = "timeouts";
  {
    Run run;
    run.start();
    run.device.done.clear();
    run.wait(8100);
    check(run.is(State::IDLE) && run.device.shown == "idle" && run.device.did({"clear_input", "close"}),
          "silence ends the turn without an error");
  }
  {
    Run run;
    run.start();
    run.send(EventKind::SPEECH_STARTED);
    run.device.done.clear();
    run.wait(34900);
    check(run.is(State::LISTENING), "speech may go on for 35 s");
    run.wait(200);
    check(run.is(State::THINKING) && !run.device.listening && run.device.did({"commit_turn"}),
          "then the device ends the turn and asks for the answer");
    run.send(EventKind::SPEECH_STOPPED);
    check(run.is(State::THINKING), "the server's own word of it changes nothing");
    run.talk.playback({true, false, run.device.now});
    check(run.is(State::SPEAKING), "and the answer plays");
  }
  {
    Run run;
    run.start();
    run.send(EventKind::SPEECH_STARTED);
    run.send(EventKind::SPEECH_STOPPED);
    run.wait(30100);
    check(run.is(State::IDLE) && run.talk.last_problem() == "timed out", "no answer is an error");
  }
  {
    Run run;
    run.start();
    run.send(EventKind::SPEECH_STARTED);
    run.send(EventKind::SPEECH_STOPPED);
    run.send(EventKind::USER_TRANSCRIPT, "");
    run.wait(5100);
    check(run.is(State::IDLE) && run.talk.last_problem().empty(), "no words heard is not");
  }
  {
    Run run;
    run.talk.wake();
    run.wait(7100);
    check(run.is(State::IDLE) && run.device.shown == "error", "nor is a connection that never opens fine");
  }
  {
    Run run;
    run.start(), run.ask();
    run.wait(10100);
    check(run.is(State::IDLE) && run.device.shown == "error", "a reply that stops moving is an error");
  }
}

static void failures() {
  current = "failures";
  {
    Run run;
    run.talk.wake();
    run.send(EventKind::DISCONNECTED, "refused");
    check(run.is(State::IDLE) && run.talk.last_problem() == "could not reach the server: refused",
          "an unreachable server is reported");
    run.start(), run.ask(), run.hear_it();
    check(run.talk.last_problem().empty(), "until a turn is answered");
  }
  {
    Run run;
    run.start();
    run.device.done.clear();
    run.send(EventKind::ERROR, "bad model");
    check(run.is(State::IDLE) && run.device.did({"close"}), "a server error ends the turn and the connection");
    check(run.talk.last_problem() == "server error: bad model", "and is reported");
  }
  {
    Run run;
    run.start(), run.ask(), run.hear_it();
    run.send(EventKind::ERROR, "session expired");
    check(run.is(State::IDLE) && run.device.shown == "idle", "unless nothing was asked yet");
  }
  {
    Run run;
    run.start(), run.ask();
    run.send(EventKind::DISCONNECTED, "reset");
    check(run.is(State::SPEAKING), "what had arrived still plays");
    run.talk.playback({true, true, run.device.now});
    check(run.is(State::IDLE) && run.device.shown == "error", "then the loss is shown");
  }
  {
    Run run;
    run.start(), run.ask(), run.send(EventKind::RESPONSE_DONE);
    run.send(EventKind::DISCONNECTED, "closed");
    run.talk.playback({true, true, run.device.now});
    check(run.is(State::IDLE) && run.device.shown == "idle", "a whole reply is no failure");
  }
  {
    Run run;
    run.start(), run.ask();
    run.talk.settings_changed();
    run.device.done.clear();
    run.hear_it();
    check(run.is(State::IDLE) && run.device.did({"close"}), "new settings during a reply end with it");
  }
}

static void tool_calls() {
  current = "tool calls";
  {
    Run run;
    run.start();
    run.send(EventKind::SPEECH_STARTED);
    run.send(EventKind::SPEECH_STOPPED);
    run.device.done.clear();
    run.send(EventKind::TOOLS_STARTED, "a_tool {}");
    check(run.is(State::THINKING) && run.device.did({}), "waits for the tool to run");
    run.wait(20000);
    check(run.is(State::THINKING), "tools may take a while");
    run.send(EventKind::TOOLS_DONE);
    check(run.is(State::THINKING) && run.device.did({"continue_turn"}), "asks for the next response when they end");
    run.send(EventKind::ASSISTANT_TRANSCRIPT, "Done.");
    run.talk.playback({true, false, run.device.now});
    check(run.is(State::SPEAKING), "speaks once its audio plays");
    run.hear_it();
    check(run.is(State::FOLLOWING), "and the turn ends as any other");
  }
  {
    Run run;
    run.start(), run.ask();  // said something before calling the tool
    run.send(EventKind::TOOLS_STARTED, "a_tool {}");
    run.wait(15000);
    run.talk.playback({true, false, 1000});  // nothing has played for a while
    check(run.is(State::SPEAKING), "a stall is not judged while a tool runs");
    run.send(EventKind::TOOLS_DONE);
    check(run.is(State::THINKING), "thinking again once they end");
    run.talk.playback({true, false, 1000});
    check(run.is(State::THINKING), "the first reply's audio is not the next one's");
    run.wait(5000);
    run.talk.playback({true, false, run.device.now});
    check(run.is(State::SPEAKING), "speaking when the next one's plays");
    run.hear_it();
    check(run.is(State::FOLLOWING), "and then it is over");
  }
  {
    Run run;
    run.start(), run.ask();
    run.device.done.clear();
    run.send(EventKind::TOOLS_DONE);  // the calls ended before the response was seen to be done
    check(run.is(State::THINKING) && run.device.did({"continue_turn"}), "goes on all the same");
  }
  {
    Run run;
    run.start();
    run.send(EventKind::SPEECH_STARTED);
    run.send(EventKind::SPEECH_STOPPED);
    for (int round = 0; round < 10; round++) {
      run.send(EventKind::TOOLS_STARTED, "a_tool {}");
      run.send(EventKind::TOOLS_DONE);
    }
    check(run.is(State::THINKING), "ten rounds are allowed");
    run.device.done.clear();
    run.send(EventKind::TOOLS_STARTED, "a_tool {}");
    run.send(EventKind::TOOLS_DONE);
    check(run.is(State::THINKING) && run.device.did({"continue_turn_without_tools"}),
          "after an eleventh the model is asked to answer without tools");
    run.send(EventKind::ASSISTANT_TRANSCRIPT, "I could not find it.");
    run.talk.playback({true, false, run.device.now});
    check(run.is(State::SPEAKING), "and that answer is spoken");
    run.hear_it();
    check(run.is(State::FOLLOWING), "and the turn ends as any other");
  }
  {
    Run run;
    run.start();
    run.send(EventKind::SPEECH_STARTED);
    run.send(EventKind::SPEECH_STOPPED);
    for (int round = 0; round < 11; round++) {
      run.send(EventKind::TOOLS_STARTED, "a_tool {}");
      run.send(EventKind::TOOLS_DONE);
    }
    run.send(EventKind::TOOLS_STARTED, "a_tool {}");
    run.send(EventKind::TOOLS_DONE);
    check(run.is(State::IDLE) && run.device.shown == "error", "calls made with no tools to call end the turn");
  }
  {
    Run run;
    run.start();
    run.send(EventKind::SPEECH_STARTED);
    run.send(EventKind::SPEECH_STOPPED);
    for (int round = 0; round < 11; round++) {
      run.send(EventKind::TOOLS_STARTED, "a_tool {}");
      run.send(EventKind::TOOLS_DONE);
    }
    run.send(EventKind::ASSISTANT_TRANSCRIPT, "Done.");
    run.talk.playback({true, false, run.device.now});
    run.hear_it();
    run.device.done.clear();
    run.send(EventKind::SPEECH_STARTED);
    run.send(EventKind::SPEECH_STOPPED);
    run.device.done.clear();
    run.send(EventKind::TOOLS_STARTED, "a_tool {}");
    run.send(EventKind::TOOLS_DONE);
    check(run.device.did({"continue_turn"}), "the next turn has its tools again");
  }
  {
    Run run;
    run.start();
    run.send(EventKind::SPEECH_STARTED);
    run.send(EventKind::SPEECH_STOPPED);
    run.send(EventKind::TOOLS_STARTED, "a_tool {}");
    run.wait(30100);
    check(run.is(State::IDLE) && run.device.shown == "error", "a tool that never ends is a failure");
  }
  {
    Run run;
    run.start();
    run.device.done.clear();
    run.send(EventKind::TOOLS_DONE);  // of a turn that was given up
    check(run.is(State::LISTENING) && run.device.did({}), "calls of another turn are ignored");
  }
}

static void clock_wraps() {
  current = "the clock wrapping";
  Run run;
  run.device.now = 0xffffff00;
  run.start();
  run.wait(1000);
  check(run.is(State::LISTENING), "no timeout from the wrap");
  run.wait(7100);
  check(run.is(State::IDLE), "and the timeout still comes");
}

int main() {
  a_turn();
  follow_ups();
  memory();
  button();
  wake_word();
  silence_and_long_speech();
  failures();
  tool_calls();
  clock_wraps();
  if (failed == 0)
    std::puts("conversation: ok");
  return failed == 0 ? 0 : 1;
}
