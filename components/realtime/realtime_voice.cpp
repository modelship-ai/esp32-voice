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
static constexpr uint32_t ASKED_MS = 8000;       // listening again after a question
static constexpr uint32_t FOLLOW_MS = 4000;      // and after anything else
static constexpr uint32_t QUIET_MS = 40000;      // a kept connection unheard from this long is gone; pings go every 15 s
// a server's session ends after an hour: a turn doesn't start on one that is about to
static constexpr uint32_t SESSION_MS = 55 * 60 * 1000;

void RealtimeVoice::configure(const ::realtime::Settings &settings) {
  this->settings_ = settings;
  this->target_ = ::realtime::make_target(this->settings_, ::realtime::REPLY_RATE);
  this->stale_ = true;
  if (this->state_ == State::IDLE)
    this->forget("new settings");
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

void RealtimeVoice::wake() {
  if (this->state_ == State::THINKING || this->state_ == State::SPEAKING) {
    this->interrupt();
    this->log_turn("interrupted by the wake word");
    this->begin_turn();
  } else if (this->state_ == State::IDLE || this->state_ == State::FOLLOWING ||
             (this->state_ == State::LISTENING && this->unasked_)) {
    this->begin_turn();
  }  // otherwise it is heard already
}

void RealtimeVoice::press() {
  switch (this->state_.load()) {
    case State::IDLE:
      this->begin_turn();
      break;
    case State::FOLLOWING:
      this->answered_ = false;  // the owner ends the conversation
      this->finish("ended by the button", false);
      break;
    case State::LISTENING:
      this->client_.clear_input();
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

void RealtimeVoice::begin_turn() {
  if (this->is_failed())
    return;
  if (!network::is_connected()) {
    ESP_LOGW(TAG, "No network yet");
    this->state_trigger_.trigger("error");
    return;
  }
  if (this->connected_ && millis() - this->connected_ms_ > SESSION_MS)
    this->forget("the session is about to end");
  if (this->connected_ && this->client_.quiet_ms() > QUIET_MS)
    this->forget("the server went quiet");
  this->started_ms_ = millis();
  this->speech_stopped_ms_ = 0;
  this->response_done_ = this->cut_short_ = this->unheard_ = this->asked_ = this->unasked_ = false;
  this->player_.reset();
  if (this->connected_) {
    this->client_.next_turn();
    this->set_state(State::LISTENING, NO_SPEECH_MS);
  } else {
    this->stale_ = this->answered_ = false;
    this->client_.connect(this->target_);
    this->set_state(State::CONNECTING, CONNECT_MS);
  }
  this->mic_->start();
}

void RealtimeVoice::follow_up() {
  const bool asked = this->asked_;
  this->started_ms_ = millis();
  this->speech_stopped_ms_ = 0;
  this->response_done_ = this->cut_short_ = this->unheard_ = this->asked_ = false;
  this->unasked_ = true;
  this->player_.reset();
  this->client_.next_turn();
  this->set_state(State::FOLLOWING, asked ? ASKED_MS : FOLLOW_MS);
  this->mic_->start();
}

void RealtimeVoice::interrupt() {
  ESP_LOGI(TAG, "Interrupted after %.1f s of the reply", this->player_.played_bytes() / (2.0f * ::realtime::REPLY_RATE));
  this->client_.interrupt(this->player_.played_bytes(), this->response_done_);
  this->player_.stop();
  this->answered_ = true;
  this->answered_ms_ = millis();
}

void RealtimeVoice::forget(const char *why) {
  if (this->connected_ && this->answered_)
    ESP_LOGI(TAG, "Conversation forgotten: %s", why);
  this->connected_ = this->answered_ = false;
  this->client_.close();
}

void RealtimeVoice::watch() {
  if (!this->connected_)
    return;
  ::realtime::Event event;
  while (this->connected_ && this->client_.poll(event)) {
    if (event.kind == ::realtime::EventKind::DISCONNECTED || event.kind == ::realtime::EventKind::ERROR) {
      ESP_LOGI(TAG, "The server ended the session: %s", event.text);
      this->forget("the session ended");
    }
  }
  if (this->connected_ && millis() - this->answered_ms_ >= this->memory_ms_)
    this->forget("no question for a while");
  else if (this->connected_ && this->client_.quiet_ms() > QUIET_MS)
    this->forget("the server went quiet");
}

void RealtimeVoice::loop() {
  if (this->state_ == State::IDLE) {
    this->watch();
    return;
  }
  ::realtime::Event event;
  while (this->state_ != State::IDLE && this->client_.poll(event))
    this->handle(event);
  if (this->state_ == State::THINKING || this->state_ == State::SPEAKING)
    this->play_reply();
  if (this->state_ == State::IDLE || millis() - this->deadline_ <= this->timeout_ms_)
    return;
  if (this->state_ == State::FOLLOWING)
    this->finish("nothing more said", false);
  else if (this->unheard_ && this->state_ == State::THINKING)
    this->finish("no words heard", false);
  else if (this->state_ == State::LISTENING) {
    this->client_.clear_input();
    this->finish("timed out", false);  // silence is no error
  } else
    this->finish("timed out", true);
}

void RealtimeVoice::play_reply() {
  this->player_.loop(this->client_, this->response_done_);
  if (this->player_.done()) {
    if (this->cut_short_) {
      this->finish("connection lost, played what had arrived", true);
      return;
    }
    this->answered_ = true;
    this->answered_ms_ = millis();
    if (this->follow_up_ && this->connected_ && !this->stale_) {
      this->log_turn("answered");
      this->last_problem_.clear();  // the server answers again
      this->follow_up();
    } else {
      this->finish("answered", false);
    }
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

void RealtimeVoice::handle(const ::realtime::Event &event) {
  using ::realtime::EventKind;
  switch (event.kind) {
    case EventKind::CONNECTED:
      this->connected_ = true;
      this->connected_ms_ = millis();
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
      this->asked_ = event.question;
      break;
    case EventKind::RESPONSE_DONE:
      this->response_done_ = true;  // the turn ends once it has been played
      break;
    case EventKind::ERROR:
      ESP_LOGE(TAG, "Server error: %s", event.text);
      if (this->state_ == State::FOLLOWING) {
        this->answered_ = false;  // the session is no good; nothing was asked of it, so no red ring
        this->finish("the session failed", false);
        break;
      }
      this->finish("server error", true, event.text);
      break;
    case EventKind::DISCONNECTED:
      this->connected_ = false;
      if (this->response_done_)
        break;  // the reply is here: it still plays
      ESP_LOGW(TAG, "Connection lost %" PRIu32 " ms after the turn began: %s", millis() - this->started_ms_,
               event.text);
      if (this->state_ == State::SPEAKING || this->client_.reply_waiting() > 0) {
        this->response_done_ = this->cut_short_ = true;  // play what is here
        break;
      }
      if (this->state_ == State::FOLLOWING)
        this->finish("the session ended", false);  // nothing was asked of it
      else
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
  // in State's order
  static const char *const NAMES[] = {"idle", "connecting", "following", "listening", "thinking", "speaking"};
  this->state_trigger_.trigger(NAMES[static_cast<uint8_t>(state)]);
}

void RealtimeVoice::log_turn(const char *why) {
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
}

void RealtimeVoice::finish(const char *why, bool failed, const char *detail) {
  this->state_ = State::IDLE;
  if (failed)
    this->last_problem_ = detail != nullptr ? std::string(why) + ": " + detail : std::string(why);
  else if (this->player_.done())
    this->last_problem_.clear();  // the server answers again
  this->mic_->stop();
  this->log_turn(why);
  this->player_.stop();
  // the connection stays only while it holds a conversation the owner wants kept
  if (failed || this->stale_ || !this->answered_ || this->memory_ms_ == 0 || !this->connected_)
    this->forget(failed ? "the turn failed" : this->stale_ ? "new settings" : "not kept");
  else
    ESP_LOGI(TAG, "Conversation kept for %" PRIu32 " min", this->memory_ms_ / 60000);
  this->state_trigger_.trigger(failed ? "error" : "idle");
}

}  // namespace esphome::realtime_voice
