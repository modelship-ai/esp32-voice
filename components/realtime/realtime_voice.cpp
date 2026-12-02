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
  if (!this->client_.setup(this->mic_->get_audio_stream_info().get_sample_rate())) {
    ESP_LOGE(TAG, "Not enough memory for the audio buffers");
    this->mark_failed();
    return;
  }
  this->mic_->add_data_callback([this](const microphone::AudioCapture &capture) {
    if (this->hearing())
      this->client_.push_audio(capture.data.data(), capture.data.size());
  });
}

void RealtimeVoice::dump_config() {
  ESP_LOGCONFIG(TAG, "Realtime voice: %s, microphone at %" PRIu32 " Hz", this->url_.c_str(),
                this->mic_->get_audio_stream_info().get_sample_rate());
}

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
  this->client_.connect(this->url_.c_str());
  this->set_state(State::CONNECTING, CONNECT_MS);
  this->mic_->start();
}

void RealtimeVoice::loop() {
  if (this->state_ == State::IDLE)
    return;
  ::realtime::Event event;
  while (this->state_ != State::IDLE && this->client_.poll(event))
    this->handle(event);
  if (this->state_ != State::IDLE && millis() - this->deadline_ > this->timeout_ms_)
    this->finish("timed out", this->state_ != State::LISTENING);  // silence is no error
}

void RealtimeVoice::handle(const ::realtime::Event &event) {
  using ::realtime::EventKind;
  switch (event.kind) {
    case EventKind::CONNECTED:
      ESP_LOGI(TAG, "Connected after %" PRIu32 " ms", millis() - this->started_ms_);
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
      this->finish(this->state_ == State::CONNECTING ? "could not reach the server" : "disconnected", true);
      break;
  }
}

void RealtimeVoice::set_state(State state, uint32_t timeout_ms) {
  const bool changed = this->state_ != state;
  this->state_ = state;
  this->deadline_ = millis();
  this->timeout_ms_ = timeout_ms;
  if (!changed)
    return;
  static const char *const NAMES[] = {"idle", "connecting", "listening", "thinking"};  // in State's order
  this->state_trigger_.trigger(NAMES[static_cast<uint8_t>(state)]);
}

void RealtimeVoice::finish(const char *why, bool failed) {
  this->state_ = State::IDLE;
  this->mic_->stop();
  const ::realtime::Stats stats = this->client_.stats();
  ESP_LOGI(TAG,
           "Turn over (%s): %" PRIu32 " bytes of audio sent, %" PRIu32 " dropped, %" PRIu32
           " server events too big, %" PRIu32 " ms converting",
           why, stats.sent_bytes, stats.dropped_bytes, stats.oversize_messages, stats.convert_ms);
  this->client_.close();
  this->state_trigger_.trigger(failed ? "error" : "idle");
}

}  // namespace esphome::realtime_voice
