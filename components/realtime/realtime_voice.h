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

// IDLE -> CONNECTING (wake word or button) -> LISTENING (connected) -> THINKING (speech ended) -> SPEAKING
// (the reply plays) -> IDLE. Any state falls back to IDLE on an error, a lost connection, its timeout or
// cancel(). The microphone is only heard up to THINKING.
enum class State : uint8_t { IDLE, CONNECTING, LISTENING, THINKING, SPEAKING };

class RealtimeVoice : public Component {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::AFTER_CONNECTION; }

  // What to connect to and ask for: the YAML's, set before setup().
  ::realtime::Settings &settings() { return this->settings_; }
  // Replaces the settings; the next turn uses them. Main loop only.
  void configure(const ::realtime::Settings &settings);
  // Why the last turn failed, empty once one is answered. Main loop only.
  const std::string &last_problem() const { return this->last_problem_; }
  void set_microphone_source(microphone::MicrophoneSource *source) { this->mic_ = source; }
  void set_speaker(speaker::Speaker *speaker) { this->player_.set_speaker(speaker); }
  // Fires with "idle", "connecting", "listening", "thinking", "speaking" or "error".
  Trigger<std::string> *get_state_trigger() { return &this->state_trigger_; }

  // Starts listening for one turn: the wake word or the button.
  void start();
  // Ends the turn there is, silencing the reply.
  void cancel();
  bool is_idle() const { return this->state_ == State::IDLE; }

 protected:
  void handle(const ::realtime::Event &event);
  void set_state(State state, uint32_t timeout_ms);
  // detail: what the server or the connection said, kept for last_problem().
  void finish(const char *why, bool failed, const char *detail = nullptr);
  void play_reply();
  void log_progress();
  // Whether the microphone's audio belongs to the turn.
  bool hearing() const { return this->state_ == State::CONNECTING || this->state_ == State::LISTENING; }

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
};

}  // namespace esphome::realtime_voice
