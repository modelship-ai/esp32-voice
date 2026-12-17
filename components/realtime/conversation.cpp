#include "conversation.h"

namespace realtime {

static constexpr uint32_t CONNECT_MS = 7000;     // longer than the client's own connection timeout
static constexpr uint32_t NO_SPEECH_MS = 8000;   // connected, but nobody spoke
static constexpr uint32_t SPEECH_MS = 35000;     // then the device ends the turn; modelship does at 30 s itself
static constexpr uint32_t ANSWER_MS = 30000;     // turn ended, no reply to play yet
static constexpr uint32_t UNHEARD_MS = 5000;     // no words heard: a server may not answer that
static constexpr uint32_t STALL_MS = 10000;      // speaking, and no audio moved
static constexpr uint32_t TOOLS_MS = 30000;      // tool calls running, none of the server's reports yet
static constexpr uint32_t MAX_TOOL_ROUNDS = 5;   // rounds of tool calls a turn may have; the next asks for an answer
static constexpr uint32_t ASKED_MS = 8000;       // listening again after a question
static constexpr uint32_t FOLLOW_MS = 4000;      // and after anything else
static constexpr uint32_t QUIET_MS = 40000;      // a kept connection unheard from this long is gone; pings go every 15 s
// a server's session ends after an hour: a turn doesn't start on one that is about to
static constexpr uint32_t SESSION_MS = 55 * 60 * 1000;

void Conversation::settings_changed() {
  this->stale_ = true;
  if (this->idle())
    this->forget("new settings");
}

void Conversation::wake() {
  if (this->replying()) {
    this->interrupt();
    this->host_.turn_over("interrupted by the wake word", this->speech_stopped_ms_);
    this->begin_turn();
  } else if (this->idle() || this->state_ == State::FOLLOWING ||
             (this->state_ == State::LISTENING && this->unasked_)) {
    this->begin_turn();
  }  // otherwise it is heard already
}

void Conversation::press() {
  switch (this->state_.load()) {
    case State::IDLE:
      this->begin_turn();
      break;
    case State::FOLLOWING:
      this->answered_ = false;  // the owner ends the conversation
      this->finish("ended by the button", false);
      break;
    case State::LISTENING:
      this->host_.clear_input();
      this->finish("cancelled", false);
      break;
    case State::THINKING:
    case State::SPEAKING:
      this->interrupt();
      this->finish("stopped by the button", false);
      break;
    case State::CONNECTING:
      this->finish("cancelled", false);
      break;
  }
}

void Conversation::new_turn() {
  this->started_ms_ = this->host_.now_ms();
  this->speech_stopped_ms_ = 0;
  this->speaking_ = this->response_done_ = this->reply_over_ = false;
  this->unheard_ = this->cut_short_ = this->asked_ = this->unasked_ = false;
  this->tools_pending_ = false;
  this->tool_rounds_ = this->tools_done_ms_ = 0;
  this->tools_withheld_ = false;
  this->host_.new_reply();
}

void Conversation::begin_turn() {
  if (!this->host_.online()) {
    this->host_.warn("No network yet");
    this->host_.show("error");
    return;
  }
  if (this->connected_ && this->host_.now_ms() - this->connected_ms_ > SESSION_MS)
    this->forget("the session is about to end");
  if (this->connected_ && this->host_.quiet_ms() > QUIET_MS)
    this->forget("the server went quiet");
  this->new_turn();
  if (this->connected_) {
    this->host_.next_turn();
    this->enter(State::LISTENING, NO_SPEECH_MS);
  } else {
    this->stale_ = this->answered_ = false;
    this->host_.connect();
    this->enter(State::CONNECTING, CONNECT_MS);
  }
  this->host_.listen(true);
}

void Conversation::follow_up() {
  const bool asked = this->asked_;
  this->new_turn();
  this->unasked_ = true;
  this->host_.next_turn();
  this->enter(State::FOLLOWING, asked ? ASKED_MS : FOLLOW_MS);
  this->host_.listen(true);
}

void Conversation::interrupt() {
  this->host_.interrupt_reply(this->response_done_);
  this->reply_over_ = true;
  this->answered_ = true;
  this->answered_ms_ = this->host_.now_ms();
}

void Conversation::cut_speech_short() {
  this->host_.info("Still speaking: answering what was heard");
  this->host_.commit_turn();
  this->host_.listen(false);
  this->speech_stopped_ms_ = this->host_.now_ms();
  this->enter(State::THINKING, ANSWER_MS);
}

void Conversation::forget(const char *why) {
  if (this->connected_ && this->answered_)
    this->host_.info(std::string("Conversation forgotten: ") + why);
  this->connected_ = this->answered_ = false;
  this->host_.close();
}

void Conversation::tick() {
  const uint32_t now = this->host_.now_ms();
  if (this->idle()) {
    if (this->connected_ && now - this->answered_ms_ >= this->memory_ms_)
      this->forget("no question for a while");
    else if (this->connected_ && this->host_.quiet_ms() > QUIET_MS)
      this->forget("the server went quiet");
    return;
  }
  if (now - this->deadline_ <= this->timeout_ms_)
    return;
  if (this->state_ == State::FOLLOWING) {
    this->finish("nothing more said", false);
  } else if (this->unheard_ && this->state_ == State::THINKING) {
    this->finish("no words heard", false);
  } else if (this->state_ == State::LISTENING && this->speaking_) {
    this->cut_speech_short();
  } else if (this->state_ == State::LISTENING) {
    this->host_.clear_input();
    this->finish("timed out", false);  // silence is no error
  } else {
    this->finish("timed out", true);
  }
}

void Conversation::playback(const Playback &playback) {
  if (!this->replying() || this->tools_pending_)
    return;
  if (playback.done) {
    this->reply_over_ = true;
    if (this->cut_short_) {
      this->finish("connection lost, played what had arrived", true);
      return;
    }
    this->answered_ = true;
    this->answered_ms_ = this->host_.now_ms();
    if (this->follow_up_ && this->connected_ && !this->stale_) {
      this->host_.turn_over("answered", this->speech_stopped_ms_);
      this->last_problem_.clear();  // the server answers again
      this->follow_up();
    } else {
      this->finish("answered", false);
    }
    return;
  }
  // after tool calls the turn is thinking until the audio of the response asked for them begins
  if (playback.started && this->after_tools(playback.progress_ms)) {
    this->enter(State::SPEAKING, STALL_MS);
    this->deadline_ = playback.progress_ms;
  }
}

void Conversation::handle(const Event &event) {
  if (this->idle()) {
    // only the end of a kept conversation matters
    if (event.kind == EventKind::DISCONNECTED || event.kind == EventKind::ERROR) {
      this->host_.info(std::string("The server ended the session: ") + event.text);
      this->forget("the session ended");
    }
    return;
  }
  switch (event.kind) {
    case EventKind::CONNECTED:
      this->connected_ = true;
      this->connected_ms_ = this->host_.now_ms();
      this->host_.info("Connected after " + std::to_string(this->connected_ms_ - this->started_ms_) + " ms");
      this->enter(State::LISTENING, NO_SPEECH_MS);
      break;
    case EventKind::SPEECH_STARTED:
      if (!this->hearing())
        break;  // audio that was still on its way
      this->host_.info("Speech started");
      this->speaking_ = true;
      this->enter(State::LISTENING, SPEECH_MS);
      break;
    case EventKind::SPEECH_STOPPED:
      if (!this->hearing())
        break;
      this->host_.info("Speech stopped");
      this->speech_stopped_ms_ = this->host_.now_ms();
      this->host_.listen(false);  // the server must not take the reply for the user
      this->enter(State::THINKING, ANSWER_MS);
      break;
    case EventKind::USER_TRANSCRIPT:
      this->host_.info(std::string("You said: ") + event.text);
      if (event.text[0] == '\0' && this->state_ == State::THINKING) {
        this->unheard_ = true;
        this->enter(State::THINKING, UNHEARD_MS);
      }
      break;
    case EventKind::ASSISTANT_TRANSCRIPT:
      this->host_.info(std::string("Answer: ") + event.text);
      this->asked_ = event.question;
      break;
    case EventKind::RESPONSE_DONE:
      this->response_done_ = true;  // the turn ends once it has been played
      break;
    case EventKind::TOOLS_STARTED:
    case EventKind::TOOLS_DONE:
      this->tool_calls(event);
      break;
    case EventKind::ERROR:
      this->host_.warn(std::string("Server error: ") + event.text);
      if (this->state_ == State::FOLLOWING) {
        this->answered_ = false;  // the session is no good; nothing was asked of it, so no red ring
        this->finish("the session failed", false);
        break;
      }
      this->finish("server error", true, event.text);
      break;
    case EventKind::DISCONNECTED:
      this->on_disconnected(event);
      break;
  }
}

bool Conversation::after_tools(uint32_t progress_ms) const {
  return this->tool_rounds_ == 0 || static_cast<int32_t>(progress_ms - this->tools_done_ms_) >= 0;
}

void Conversation::tool_calls(const Event &event) {
  if (!this->replying())
    return;  // an earlier turn's
  if (event.text[0] != '\0')
    this->host_.info(std::string("Tool call: ") + event.text);
  if (event.kind == EventKind::TOOLS_STARTED) {
    this->tools_pending_ = true;
    this->enter(this->state_, TOOLS_MS);  // what was said before the calls goes on playing
    return;
  }
  this->tools_pending_ = false;
  const bool over = ++this->tool_rounds_ > MAX_TOOL_ROUNDS;
  if (over && this->tools_withheld_) {
    this->host_.warn("The model called tools when it had none; ending the turn");
    this->finish("too many tool calls", true);
    return;
  }
  this->tools_done_ms_ = this->host_.now_ms();
  if (over) {
    this->host_.warn("The model kept calling tools; asking it to answer without them");
    this->tools_withheld_ = true;
    this->host_.continue_turn_without_tools();
  } else {
    this->host_.continue_turn();
  }
  this->enter(State::THINKING, ANSWER_MS);
}

void Conversation::on_disconnected(const Event &event) {
  this->connected_ = false;
  if (this->response_done_)
    return;  // the reply is here: it still plays
  this->host_.warn("Connection lost " + std::to_string(this->host_.now_ms() - this->started_ms_) +
                   " ms after the turn began: " + event.text);
  if (this->state_ == State::SPEAKING || this->host_.reply_waiting()) {
    this->response_done_ = this->cut_short_ = true;  // play what is here
    return;
  }
  if (this->state_ == State::FOLLOWING)
    this->finish("the session ended", false);  // nothing was asked of it
  else
    this->finish(this->state_ == State::CONNECTING ? "could not reach the server" : "disconnected", true, event.text);
}

void Conversation::enter(State state, uint32_t timeout_ms) {
  const bool changed = this->state_ != state;
  this->state_ = state;
  this->deadline_ = this->host_.now_ms();
  this->timeout_ms_ = timeout_ms;
  if (!changed)
    return;
  // in State's order
  static const char *const NAMES[] = {"idle", "connecting", "following", "listening", "thinking", "speaking"};
  this->host_.show(NAMES[static_cast<uint8_t>(state)]);
}

void Conversation::finish(const char *why, bool failed, const char *detail) {
  this->state_ = State::IDLE;
  if (failed)
    this->last_problem_ = detail != nullptr ? std::string(why) + ": " + detail : std::string(why);
  else if (this->reply_over_)
    this->last_problem_.clear();  // the server answers again
  this->host_.listen(false);
  this->host_.turn_over(why, this->speech_stopped_ms_);
  this->host_.silence_reply();
  // the connection stays only while it holds a conversation the owner wants kept
  if (failed || this->stale_ || !this->answered_ || this->memory_ms_ == 0 || !this->connected_)
    this->forget(failed ? "the turn failed" : this->stale_ ? "new settings" : "not kept");
  else
    this->host_.info("Conversation kept for " + std::to_string(this->memory_ms_ / 60000) + " min");
  this->host_.show(failed ? "error" : "idle");
}

}  // namespace realtime
