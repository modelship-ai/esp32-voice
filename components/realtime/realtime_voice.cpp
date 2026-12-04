#include "realtime_voice.h"

#include <esp_heap_caps.h>

#include "esphome/components/network/util.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::realtime_voice {

static const char *const TAG = "realtime";

static constexpr uint32_t CONNECT_MS = 7000;     // longer than the client's own connection timeout
static constexpr uint32_t NO_SPEECH_MS = 8000;   // connected, but nobody spoke
static constexpr uint32_t SPEECH_MS = 35000;     // the server cuts a turn at 30 s
static constexpr uint32_t ANSWER_MS = 30000;     // turn ended, no reply to play yet
static constexpr uint32_t UNHEARD_MS = 5000;     // no words heard: a server may not answer that
static constexpr uint32_t STALL_MS = 10000;      // speaking, and no audio moved
static constexpr uint32_t PROGRESS_MS = 5000;    // how often a long reply is reported

void RealtimeVoice::configure(const ::realtime::Settings &settings) {
  this->settings_ = settings;
  this->target_ = ::realtime::make_target(this->settings_, ::realtime::REPLY_RATE);
}

void RealtimeVoice::setup() {
  this->target_ = ::realtime::make_target(this->settings_, ::realtime::REPLY_RATE);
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
  ESP_LOGCONFIG(TAG, "Realtime voice: %s, API key %s, microphone at %" PRIu32 " Hz", this->target_.url.c_str(),
                this->target_.headers.empty() ? "none" : "set", this->mic_->get_audio_stream_info().get_sample_rate());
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
  this->speech_stopped_ms_ = 0;
  this->response_done_ = false;
  this->cut_short_ = false;
  this->unheard_ = false;
  this->player_.reset();
  this->client_.connect(this->target_);
  this->set_state(State::CONNECTING, CONNECT_MS);
  this->mic_->start();
}

void RealtimeVoice::loop() {
  if (this->state_ == State::IDLE)
    return;
  ::realtime::Event event;
  while (this->state_ != State::IDLE && this->client_.poll(event))
    this->handle(event);
  if (this->state_ == State::THINKING || this->state_ == State::SPEAKING)
    this->play_reply();
  if (this->state_ == State::IDLE || millis() - this->deadline_ <= this->timeout_ms_)
    return;
  if (this->unheard_ && this->state_ == State::THINKING)
    this->finish("no words heard", false);
  else
    this->finish("timed out", this->state_ != State::LISTENING);  // silence is no error
}

void RealtimeVoice::play_reply() {
  this->player_.loop(this->client_, this->response_done_);
  if (this->player_.done()) {
    this->finish(this->cut_short_ ? "connection lost, played what had arrived" : "answered", this->cut_short_);
    return;
  }
  if (this->player_.started()) {
    if (this->state_ != State::SPEAKING)
      this->progress_logged_ms_ = millis();
    this->set_state(State::SPEAKING, STALL_MS);
    this->deadline_ = this->player_.progress_ms();
    this->log_progress();
  }
}

void RealtimeVoice::log_progress() {
  if (millis() - this->progress_logged_ms_ < PROGRESS_MS)
    return;
  this->progress_logged_ms_ = millis();
  const ::realtime::Stats stats = this->client_.stats();
  const float second = 2.0f * ::realtime::REPLY_RATE;  // bytes
  ESP_LOGI(TAG,
           "Speaking: %.0f s played, %.0f s waiting, %.0f s received, %" PRIu32 " gaps, %s, free %u KB internal and %u KB "
           "PSRAM",
           this->player_.played_bytes() / second, this->client_.reply_waiting() / second, stats.reply_bytes / second,
           this->player_.gaps(), this->response_done_ ? "all sent" : "still arriving",
           static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
           static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
}

void RealtimeVoice::cancel() {
  if (this->state_ != State::IDLE)
    this->finish("cancelled", false);
}

void RealtimeVoice::handle(const ::realtime::Event &event) {
  using ::realtime::EventKind;
  switch (event.kind) {
    case EventKind::CONNECTED:
      ESP_LOGI(TAG, "Connected after %" PRIu32 " ms", millis() - this->started_ms_);
      this->set_state(State::LISTENING, NO_SPEECH_MS);
      break;
    case EventKind::SPEECH_STARTED:
      if (!this->hearing())
        break;  // audio that was still on its way
      ESP_LOGI(TAG, "Speech started");
      this->set_state(State::LISTENING, SPEECH_MS);
      break;
    case EventKind::SPEECH_STOPPED:
      if (!this->hearing())
        break;
      ESP_LOGI(TAG, "Speech stopped");
      this->speech_stopped_ms_ = millis();
      this->mic_->stop();  // nothing more is heard: the server must not take the reply for the user
      this->set_state(State::THINKING, ANSWER_MS);
      break;
    case EventKind::USER_TRANSCRIPT:
      ESP_LOGI(TAG, "You said: %s", event.text);
      if (event.text[0] == '\0' && this->state_ == State::THINKING) {
        this->unheard_ = true;
        this->set_state(State::THINKING, UNHEARD_MS);
      }
      break;
    case EventKind::ASSISTANT_TRANSCRIPT:
      ESP_LOGI(TAG, "Answer: %s", event.text);
      break;
    case EventKind::RESPONSE_DONE:
      this->response_done_ = true;  // the turn ends once it has been played
      break;
    case EventKind::ERROR:
      ESP_LOGE(TAG, "Server error: %s", event.text);
      this->finish("server error", true, event.text);
      break;
    case EventKind::DISCONNECTED:
      if (this->response_done_)
        break;  // the reply is here: it still plays
      ESP_LOGW(TAG, "Connection lost %" PRIu32 " ms after the turn began: %s", millis() - this->started_ms_,
               event.text);
      if (this->state_ == State::SPEAKING || this->client_.reply_waiting() > 0) {
        this->response_done_ = this->cut_short_ = true;  // play what is here
        break;
      }
      this->finish(this->state_ == State::CONNECTING ? "could not reach the server" : "disconnected", true,
                   event.text);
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
  static const char *const NAMES[] = {"idle", "connecting", "listening", "thinking", "speaking"};  // in State's order
  this->state_trigger_.trigger(NAMES[static_cast<uint8_t>(state)]);
}

void RealtimeVoice::finish(const char *why, bool failed, const char *detail) {
  this->state_ = State::IDLE;
  if (failed)
    this->last_problem_ = detail != nullptr ? std::string(why) + ": " + detail : std::string(why);
  else if (this->player_.done())
    this->last_problem_.clear();  // the server answers again
  this->mic_->stop();
  const ::realtime::Stats stats = this->client_.stats();
  ESP_LOGI(TAG,
           "Turn over (%s): %" PRIu32 " bytes of audio sent, %" PRIu32 " dropped, %" PRIu32
           " server events too big, %" PRIu32 " ms converting",
           why, stats.sent_bytes, stats.dropped_bytes, stats.oversize_messages, stats.convert_ms);
  if (stats.reply_bytes > 0) {
    const uint32_t first_sound =
        this->player_.started_ms() != 0 && this->speech_stopped_ms_ != 0
            ? this->player_.started_ms() - this->speech_stopped_ms_
            : 0;
    ESP_LOGI(TAG,
             "Reply: first sound %" PRIu32 " ms after speech stopped, %.1f of %.1f s received played, %" PRIu32 " gaps",
             first_sound, this->player_.played_bytes() / (2.0f * ::realtime::REPLY_RATE),
             stats.reply_bytes / (2.0f * ::realtime::REPLY_RATE), this->player_.gaps());
  }
  this->player_.stop();
  this->client_.close();
  this->state_trigger_.trigger(failed ? "error" : "idle");
}

}  // namespace esphome::realtime_voice
