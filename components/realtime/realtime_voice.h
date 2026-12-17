#pragma once

// The ESPHome side of a conversation: it carries out what realtime::Conversation decides, with the client, the
// microphone and the speaker, and tells the YAML and the log.

#include <string>

#include "esphome/components/microphone/microphone_source.h"
#include "esphome/core/automation.h"
#include "esphome/core/component.h"

#include "conversation.h"
#include "realtime_client.h"
#include "reply_player.h"
#include "session_message.h"
#include "settings.h"

namespace esphome::realtime_voice {

class RealtimeVoice : public Component, protected ::realtime::ConversationHost {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::AFTER_CONNECTION; }

  // What to connect to and ask for: the YAML's, set before setup().
  ::realtime::Settings &settings() { return this->settings_; }
  // Replaces the settings; the next turn starts a new conversation with them. Main loop only.
  void configure(const ::realtime::Settings &settings);
  // As Conversation::set_options. Main loop only.
  void set_conversation(bool follow_up, uint32_t memory_ms) { this->conversation_.set_options(follow_up, memory_ms); }
  // Why the last turn failed, empty once one is answered. Main loop only.
  const std::string &last_problem() const { return this->conversation_.last_problem(); }
  void set_microphone_source(microphone::MicrophoneSource *source) { this->mic_ = source; }
  void set_speaker(speaker::Speaker *speaker) { this->player_.set_speaker(speaker); }
  // Fires with "idle", "connecting", "following", "listening", "thinking", "speaking" or "error".
  Trigger<std::string> *get_state_trigger() { return &this->state_trigger_; }

  // The wake word was said, or the button pressed; see Conversation.
  void wake();
  void press();
  bool is_idle() const { return this->conversation_.idle(); }

 protected:
  // ConversationHost
  uint32_t now_ms() override;
  bool online() override;
  void connect() override { this->client_.connect(this->target_); }
  void next_turn() override { this->client_.next_turn(); }
  void close() override { this->client_.close(); }
  void clear_input() override { this->client_.clear_input(); }
  void commit_turn() override { this->client_.commit_turn(); }
  void continue_turn() override { this->client_.continue_turn(); }
  void continue_turn_without_tools() override { this->client_.continue_turn_without_tools(); }
  uint32_t quiet_ms() override { return this->client_.quiet_ms(); }
  bool reply_waiting() override { return this->client_.reply_waiting() > 0; }
  void listen(bool on) override;
  void new_reply() override { this->player_.reset(); }
  void interrupt_reply(bool complete) override;
  void silence_reply() override { this->player_.stop(); }
  void show(const char *state) override { this->state_trigger_.trigger(state); }
  void turn_over(const char *why, uint32_t speech_stopped_ms) override;
  void info(const std::string &line) override;
  void warn(const std::string &line) override;

  void log_progress();

  ::realtime::Client client_;
  ReplyPlayer player_;
  ::realtime::Conversation conversation_{*this};
  microphone::MicrophoneSource *mic_{nullptr};
  ::realtime::Settings settings_;
  ::realtime::Target target_;  // made from the settings
  Trigger<std::string> state_trigger_;
  uint32_t progress_logged_ms_{0};
};

}  // namespace esphome::realtime_voice
