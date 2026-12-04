#pragma once

// The ESPHome side: when to connect, which microphone audio to forward, when to play the reply, and what to
// tell the YAML.

#include <atomic>
#include <string>

#include "esphome/components/microphone/microphone_source.h"
#include "esphome/core/automation.h"
#include "esphome/core/component.h"

#include "realtime_client.h"
#include "reply_player.h"
#include "session_message.h"
#include "settings.h"

namespace esphome::realtime_voice {

// IDLE -> CONNECTING (wake word or button) -> LISTENING (connected) -> THINKING (speech ended) -> SPEAKING (the
// reply plays) -> FOLLOWING (listening again, unasked) -> LISTENING (speech began) or IDLE. A turn on a
// connection that is still up starts at LISTENING. Any state falls back to IDLE on an error, a lost connection,
// its timeout or the button; the wake word interrupts THINKING and SPEAKING with a new turn. The microphone is
// only heard up to THINKING.
//
// The connection is the conversation: it stays up between turns for as long as the owner asks, and while IDLE
// loop() watches that it is still there.
enum class State : uint8_t { IDLE, CONNECTING, FOLLOWING, LISTENING, THINKING, SPEAKING };

class RealtimeVoice : public Component {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::AFTER_CONNECTION; }

  // What to connect to and ask for: the YAML's, set before setup().
  ::realtime::Settings &settings() { return this->settings_; }
  // Replaces the settings; the next turn starts a new conversation with them. Main loop only.
  void configure(const ::realtime::Settings &settings);
  // follow_up: whether to listen again after a reply; memory_ms: how long a conversation is kept after its last
  // reply, 0 not at all. Main loop only.
  void set_conversation(bool follow_up, uint32_t memory_ms) {
    this->follow_up_ = follow_up;
    this->memory_ms_ = memory_ms;
  }
  // Why the last turn failed, empty once one is answered. Main loop only.
  const std::string &last_problem() const { return this->last_problem_; }
  void set_microphone_source(microphone::MicrophoneSource *source) { this->mic_ = source; }
  void set_speaker(speaker::Speaker *speaker) { this->player_.set_speaker(speaker); }
  // Fires with "idle", "connecting", "following", "listening", "thinking", "speaking" or "error".
  Trigger<std::string> *get_state_trigger() { return &this->state_trigger_; }

  // The wake word was said: starts a turn, interrupting a reply there is. Said while listening unasked, it starts
  // the turn over, so that it is no part of the question.
  void wake();
  // The button was pressed: starts a turn, or ends the one there is. While listening unasked it also forgets the
  // conversation.
  void press();
  bool is_idle() const { return this->state_ == State::IDLE; }

 protected:
  void begin_turn();
  // Listens again on the connection, for answered or asking replies.
  void follow_up();
  // Silences the reply and tells the server how much of it was heard.
  void interrupt();
  // The conversation's connection while no turn runs.
  void watch();
  void forget(const char *why);
  void handle(const ::realtime::Event &event);
  void set_state(State state, uint32_t timeout_ms);
  // detail: what the server or the connection said, kept for last_problem().
  void finish(const char *why, bool failed, const char *detail = nullptr);
  // The log's account of the turn that ends.
  void log_turn(const char *why);
  void play_reply();
  void log_progress();
  // Whether the microphone's audio belongs to the turn.
  bool hearing() const {
    return this->state_ == State::CONNECTING || this->state_ == State::FOLLOWING || this->state_ == State::LISTENING;
  }

  ::realtime::Client client_;
  ReplyPlayer player_;
  microphone::MicrophoneSource *mic_{nullptr};
  ::realtime::Settings settings_;
  ::realtime::Target target_;  // made from the settings
  std::string last_problem_;
  Trigger<std::string> state_trigger_;
  std::atomic<State> state_{State::IDLE};  // read on the microphone's task
  uint32_t deadline_{0};                   // millis() since entering the state
  uint32_t timeout_ms_{0};
  uint32_t started_ms_{0};
  uint32_t speech_stopped_ms_{0};
  uint32_t progress_logged_ms_{0};
  bool response_done_{false};  // no more of the reply will arrive
  bool unheard_{false};        // the server heard no words in the turn
  bool cut_short_{false};      // because the connection was lost
  bool asked_{false};          // the reply ends with a question
  bool unasked_{false};        // the turn began by itself, after a reply

  bool follow_up_{true};
  uint32_t memory_ms_{5 * 60 * 1000};
  bool connected_{false};     // there is a connection, and with it a conversation
  bool answered_{false};      // it holds an exchange worth keeping
  bool stale_{false};         // the settings changed since it was opened
  uint32_t connected_ms_{0};  // millis() when it was opened
  uint32_t answered_ms_{0};   // millis() at its last exchange
};

}  // namespace esphome::realtime_voice
