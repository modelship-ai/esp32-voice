#pragma once

// The ESPHome side: when to connect, which microphone audio to forward, and what to tell the YAML.

#include <atomic>
#include <string>

#include "esphome/components/microphone/microphone_source.h"
#include "esphome/core/automation.h"
#include "esphome/core/component.h"

#include "realtime_client.h"

namespace esphome::realtime_voice {

enum class State : uint8_t { IDLE, LISTENING, THINKING };

class RealtimeVoice : public Component {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::AFTER_CONNECTION; }

  void set_url(const std::string &url) { this->url_ = url; }
  void set_microphone_source(microphone::MicrophoneSource *source) { this->mic_ = source; }
  // Fires with "idle", "listening", "thinking" or "error".
  Trigger<std::string> *get_state_trigger() { return &this->state_trigger_; }

  // Starts listening for one turn: the wake word or the button.
  void start();

 protected:
  void handle(const ::realtime::Event &event);
  void set_state(State state, uint32_t timeout_ms);
  void finish(const char *why, bool failed);

  ::realtime::Client client_;
  microphone::MicrophoneSource *mic_{nullptr};
  std::string url_;
  Trigger<std::string> state_trigger_;
  std::atomic<State> state_{State::IDLE};  // read on the microphone's task
  uint32_t deadline_{0};                   // millis() since entering the state
  uint32_t timeout_ms_{0};
  uint32_t started_ms_{0};
  bool connected_{false};  // this turn's connection came up
};

}  // namespace esphome::realtime_voice
