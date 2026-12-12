#include "realtime_voice.h"

#include <esp_heap_caps.h>

#include "esphome/components/network/util.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::realtime_voice {

static const char *const TAG = "realtime";

static constexpr uint32_t PROGRESS_MS = 5000;  // how often a long reply is reported
static constexpr float REPLY_BYTES_PER_SECOND = 2.0f * ::realtime::REPLY_RATE;

void RealtimeVoice::configure(const ::realtime::Settings &settings) {
  this->settings_ = settings;
  this->target_ = ::realtime::make_target(this->settings_, this->mic_->get_audio_stream_info().get_sample_rate());
  this->conversation_.settings_changed();
}

void RealtimeVoice::setup() {
  this->target_ = ::realtime::make_target(this->settings_, this->mic_->get_audio_stream_info().get_sample_rate());
  if (!this->client_.setup(this->mic_->get_audio_stream_info().get_sample_rate())) {
    ESP_LOGE(TAG, "Not enough memory for the audio buffers");
    this->mark_failed();
    return;
  }
  this->mic_->add_data_callback([this](const microphone::AudioCapture &capture) {
    if (this->conversation_.hearing())  // on the microphone's task
      this->client_.push_audio(capture.data.data(), capture.data.size());
  });
}

void RealtimeVoice::dump_config() {
  ESP_LOGCONFIG(TAG, "Realtime voice: %s, API key %s, microphone at %" PRIu32 " Hz", this->target_.url.c_str(),
                this->target_.headers.empty() ? "none" : "set", this->mic_->get_audio_stream_info().get_sample_rate());
}

void RealtimeVoice::loop() {
  ::realtime::Event event;
  while (this->conversation_.expects_events() && this->client_.poll(event))
    this->conversation_.handle(event);
  if (this->conversation_.replying()) {
    this->player_.loop(this->client_, this->conversation_.reply_complete());
    this->conversation_.playback({this->player_.started(), this->player_.done(), this->player_.progress_ms()});
    this->log_progress();
  }
  this->conversation_.tick();
}

void RealtimeVoice::wake() {
  if (!this->is_failed())
    this->conversation_.wake();
}

void RealtimeVoice::press() {
  if (!this->is_failed())
    this->conversation_.press();
}

uint32_t RealtimeVoice::now_ms() { return millis(); }

bool RealtimeVoice::online() { return network::is_connected(); }

void RealtimeVoice::listen(bool on) {
  if (on)
    this->mic_->start();
  else
    this->mic_->stop();
}

void RealtimeVoice::interrupt_reply(bool complete) {
  ESP_LOGI(TAG, "Interrupted after %.1f s of the reply", this->player_.played_bytes() / REPLY_BYTES_PER_SECOND);
  this->client_.interrupt(this->player_.played_bytes(), complete);
  this->player_.stop();
}

void RealtimeVoice::turn_over(const char *why, uint32_t speech_stopped_ms) {
  const ::realtime::Stats stats = this->client_.stats();
  ESP_LOGI(TAG,
           "Turn over (%s): %" PRIu32 " bytes of audio sent, %" PRIu32 " dropped, %" PRIu32
           " server events too big, %" PRIu32 " ms converting",
           why, stats.sent_bytes, stats.dropped_bytes, stats.oversize_messages, stats.convert_ms);
  if (stats.reply_bytes == 0)
    return;
  const uint32_t first_sound = this->player_.started_ms() != 0 && speech_stopped_ms != 0
                                   ? this->player_.started_ms() - speech_stopped_ms
                                   : 0;
  ESP_LOGI(TAG, "Reply: first sound %" PRIu32 " ms after speech stopped, %.1f of %.1f s received played, %" PRIu32 " gaps",
           first_sound, this->player_.played_bytes() / REPLY_BYTES_PER_SECOND,
           stats.reply_bytes / REPLY_BYTES_PER_SECOND, this->player_.gaps());
}

void RealtimeVoice::log_progress() {
  if (this->conversation_.state() != ::realtime::State::SPEAKING) {
    this->progress_logged_ms_ = millis();
    return;
  }
  if (millis() - this->progress_logged_ms_ < PROGRESS_MS)
    return;
  this->progress_logged_ms_ = millis();
  const ::realtime::Stats stats = this->client_.stats();
  ESP_LOGI(TAG,
           "Speaking: %.0f s played, %.0f s waiting, %.0f s received, %" PRIu32 " gaps, %s, free %u KB internal and %u KB "
           "PSRAM",
           this->player_.played_bytes() / REPLY_BYTES_PER_SECOND,
           this->client_.reply_waiting() / REPLY_BYTES_PER_SECOND, stats.reply_bytes / REPLY_BYTES_PER_SECOND,
           this->player_.gaps(), this->conversation_.reply_complete() ? "all sent" : "still arriving",
           static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
           static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
}

void RealtimeVoice::info(const std::string &line) { ESP_LOGI(TAG, "%s", line.c_str()); }

void RealtimeVoice::warn(const std::string &line) { ESP_LOGW(TAG, "%s", line.c_str()); }

}  // namespace esphome::realtime_voice
