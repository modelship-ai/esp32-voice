#pragma once

// The rules of a conversation: what the wake word, the button, the server's events, the reply's playing and the
// passing of time do, and how long a conversation is kept. It acts through a ConversationHost and knows nothing
// of ESPHome or the network, so it is tested on a computer. Everything runs on one task; state() and hearing()
// may be read from another.

#include <atomic>
#include <cstdint>
#include <string>

#include "event.h"

namespace realtime {

// IDLE -> CONNECTING (wake word or button) -> LISTENING (connected) -> THINKING (speech ended) -> SPEAKING (the
// reply plays) -> FOLLOWING (listening again, unasked) -> LISTENING (speech began) or IDLE. A turn on a
// connection that is still up starts at LISTENING. Any state falls back to IDLE on an error, a lost connection,
// its timeout or the button; the wake word interrupts THINKING and SPEAKING with a new turn. The microphone is
// only heard up to THINKING.
//
// The connection is the conversation: it stays up between turns for as long as it is to be kept, and while IDLE
// tick() watches that it is still there.
enum class State : uint8_t { IDLE, CONNECTING, FOLLOWING, LISTENING, THINKING, SPEAKING };

// Where the playing of the turn's reply stands.
struct Playback {
  bool started;          // the speaker has been given some of it
  bool done;             // it has all been heard, or there was none
  uint32_t progress_ms;  // when audio last moved
};

// What the rules act on.
class ConversationHost {
 public:
  virtual uint32_t now_ms() = 0;
  virtual bool online() = 0;  // whether there is a network

  // The connection: a new one with its first turn, another turn on it, and its end.
  virtual void connect() = 0;
  virtual void next_turn() = 0;
  virtual void close() = 0;
  virtual void clear_input() = 0;  // drops what the server has heard and not taken
  virtual void commit_turn() = 0;  // ends the turn for the server and asks for the answer
  virtual void continue_turn() = 0;  // after tool calls: asks for the response that goes on with what they returned
  virtual void continue_turn_without_tools() = 0;  // the same, and the model may call no tool in it
  virtual uint32_t quiet_ms() = 0;  // since the server was last heard from
  virtual bool reply_waiting() = 0;  // whether reply audio has arrived and is not yet played

  // The microphone and the speaker.
  virtual void listen(bool on) = 0;
  virtual void new_reply() = 0;  // forgets the last one
  virtual void interrupt_reply(bool complete) = 0;  // silences it and tells the server how much was heard
  virtual void silence_reply() = 0;

  // Reporting.
  virtual void show(const char *state) = 0;  // a State's name in lower case, or "error"
  virtual void turn_over(const char *why, uint32_t speech_stopped_ms) = 0;  // 0: no speech ended
  virtual void info(const std::string &line) = 0;
  virtual void warn(const std::string &line) = 0;
};

class Conversation {
 public:
  explicit Conversation(ConversationHost &host) : host_(host) {}

  // follow_up: whether to listen again after a reply; memory_ms: how long a conversation is kept after its last
  // reply, 0 not at all.
  void set_options(bool follow_up, uint32_t memory_ms) {
    this->follow_up_ = follow_up;
    this->memory_ms_ = memory_ms;
  }
  // The next turn starts a new conversation.
  void settings_changed();

  // The wake word was said: starts a turn, interrupting a reply there is. Said while listening unasked, it starts
  // the turn over, so that it is no part of the question.
  void wake();
  // The button was pressed: starts a turn, or ends the one there is. While listening unasked it also forgets the
  // conversation.
  void press();
  // An event of the connection's.
  void handle(const Event &event);
  // Called while replying(), after the player has moved on.
  void playback(const Playback &playback);
  // Timeouts. Call often.
  void tick();

  State state() const { return this->state_; }
  bool idle() const { return this->state_ == State::IDLE; }
  // Whether the microphone's audio belongs to the turn.
  bool hearing() const {
    const State state = this->state_;
    return state == State::CONNECTING || state == State::FOLLOWING || state == State::LISTENING;
  }
  bool replying() const { return this->state_ == State::THINKING || this->state_ == State::SPEAKING; }
  // Whether the server's events still matter: in a turn, or while a conversation is kept.
  bool expects_events() const { return !this->idle() || this->connected_; }
  bool reply_complete() const { return this->response_done_; }  // no more of the reply will arrive
  // Why the last turn failed, empty once one is answered.
  const std::string &last_problem() const { return this->last_problem_; }

 private:
  void begin_turn();
  // Forgets what the last turn left behind.
  void new_turn();
  // Listens again on the connection, after a reply.
  void follow_up();
  void interrupt();
  // Ends a turn whose speech goes on too long, and has it answered.
  void cut_speech_short();
  void forget(const char *why);
  void enter(State state, uint32_t timeout_ms);
  // detail: what the server or the connection said, kept for last_problem().
  void finish(const char *why, bool failed, const char *detail = nullptr);
  void on_disconnected(const Event &event);
  // The server ran tool calls: the turn waits for them, then asks for the response that goes on.
  void tool_calls(const Event &event);
  // Whether audio that last moved at progress_ms is of the response asked for after the last tool calls, or of none.
  bool after_tools(uint32_t progress_ms) const;

  ConversationHost &host_;
  std::atomic<State> state_{State::IDLE};
  std::string last_problem_;

  uint32_t deadline_{0};  // when the state was entered, or audio last moved
  uint32_t timeout_ms_{0};
  uint32_t started_ms_{0};
  uint32_t speech_stopped_ms_{0};

  // the turn's
  bool speaking_{false};       // speech has begun
  bool response_done_{false};
  bool reply_over_{false};     // played or stopped
  bool unheard_{false};        // the server heard no words
  bool cut_short_{false};      // the reply, because the connection was lost
  bool asked_{false};          // the reply ends with a question
  bool unasked_{false};        // the turn began by itself, after a reply
  bool tools_pending_{false};  // tool calls are running
  uint32_t tool_rounds_{0};    // how often the turn went on after tool calls
  bool tools_withheld_{false};  // the response after the last round was asked for with no tools to call
  uint32_t tools_done_ms_{0};  // when it last did; no audio before that is of the response asked for then

  // the connection's
  bool follow_up_{false};
  uint32_t memory_ms_{5 * 60 * 1000};
  bool connected_{false};     // there is a connection, and with it a conversation
  bool answered_{false};      // it holds an exchange worth keeping
  bool stale_{false};         // the settings changed since it was opened
  uint32_t connected_ms_{0};  // when it was opened
  uint32_t answered_ms_{0};   // its last exchange
};

}  // namespace realtime
