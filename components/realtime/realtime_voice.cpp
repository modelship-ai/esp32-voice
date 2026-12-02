#include "realtime_voice.h"

#include "esphome/components/network/util.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::realtime_voice {

static const char *const TAG = "realtime";

static constexpr uint32_t CONNECT_MS = 7000;     // longer than the client's own connection timeout
static constexpr uint32_t NO_SPEECH_MS = 8000;   // connected, but nobody spoke
static constexpr uint32_t SPEECH_MS = 35000;     // the server cuts a turn at 30 s
static constexpr uint32_t ANSWER_MS = 30000;     // turn ended, no response.done

void RealtimeVoice::setup() {
  if (!this->client_.setup()) {
    ESP_LOGE(TAG, "Not enough memory for the audio buffers");
    this->mark_failed();
    return;
  }
  this->mic_->add_data_callback([this](const microphone::AudioCapture &capture) {
    if (this->state_ == State::LISTENING)
      this->client_.push_audio(capture.data.data(), capture.data.size());
  });
}

void RealtimeVoice::dump_config() { ESP_LOGCONFIG(TAG, "Realtime voice: %s", this->url_.c_str()); }

void RealtimeVoice::start() {
  if (this->is_failed())
    return;
  if (!network::is_connected()) {
    ESP_LOGW(TAG, "No network yet");
    this->state_trigger_.trigger("error");
    return;
  }
  if (this->state_ != State::IDLE)
    return;
  this->started_ms_ = millis();
  this->connected_ = false;
  if (!this->client_.connect(this->url_.c_str())) {
    this->finish("could not start the connection", true);
    return;
  }
  this->mic_->start();
  this->set_state(State::LISTENING, CONNECT_MS);
}

void RealtimeVoice::loop() {
  if (this->state_ == State::IDLE)
    return;
  ::realtime::Event event;
  while (this->state_ != State::IDLE && this->client_.poll(event))
    this->handle(event);
  if (this->state_ != State::IDLE && millis() - this->deadline_ > this->timeout_ms_)
    this->finish("timed out", !this->connected_ || this->state_ == State::THINKING);
}

void RealtimeVoice::handle(const ::realtime::Event &event) {
  using ::realtime::EventKind;
  switch (event.kind) {
    case EventKind::CONNECTED:
      ESP_LOGI(TAG, "Connected after %" PRIu32 " ms", millis() - this->started_ms_);
      this->connected_ = true;
      this->set_state(State::LISTENING, NO_SPEECH_MS);
      break;
    case EventKind::SPEECH_STARTED:
      ESP_LOGI(TAG, "Speech started");
      this->set_state(State::LISTENING, SPEECH_MS);
      break;
    case EventKind::SPEECH_STOPPED:
      ESP_LOGI(TAG, "Speech stopped");
      this->set_state(State::THINKING, ANSWER_MS);
      break;
    case EventKind::USER_TRANSCRIPT:
      ESP_LOGI(TAG, "You said: %s", event.text);
      break;
    case EventKind::ASSISTANT_TRANSCRIPT:
      ESP_LOGI(TAG, "Answer: %s", event.text);
      break;
    case EventKind::RESPONSE_DONE:
      this->finish("answered", false);
      break;
    case EventKind::ERROR:
      ESP_LOGE(TAG, "Server error: %s", event.text);
      this->finish("server error", true);
      break;
    case EventKind::DISCONNECTED:
      this->finish(this->connected_ ? "disconnected" : "could not reach the server", true);
      break;
  }
}

void RealtimeVoice::set_state(State state, uint32_t timeout_ms) {
  const bool changed = this->state_ != state;
  this->state_ = state;
  this->deadline_ = millis();
  this->timeout_ms_ = timeout_ms;
  if (changed)
    this->state_trigger_.trigger(state == State::LISTENING ? "listening" : "thinking");
}

void RealtimeVoice::finish(const char *why, bool failed) {
  this->state_ = State::IDLE;
  this->mic_->stop();
  ESP_LOGI(TAG, "Turn over (%s): %" PRIu32 " bytes of audio sent, %" PRIu32 " dropped", why,
           this->client_.sent_bytes(), this->client_.dropped_bytes());
  this->client_.close();
  this->state_trigger_.trigger(failed ? "error" : "idle");
}

}  // namespace esphome::realtime_voice
