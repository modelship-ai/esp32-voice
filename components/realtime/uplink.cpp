#include "uplink.h"

#include <algorithm>
#include <cstring>

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <mbedtls/base64.h>

#include "event.h"

namespace realtime {

static const char *const TAG = "realtime.uplink";

// covers connecting (the owner waits up to 7 s) followed by a send stalled for up to Connection's SEND_MS (10 s), so
// the turn's audio arrives late, not cut
static constexpr uint32_t MIC_RING_SECONDS = 18;
static constexpr uint32_t CHUNKS_PER_SECOND = 25;  // 40 ms of audio per event
static constexpr size_t PCM_SAMPLES = REPLY_RATE / CHUNKS_PER_SECOND + 64;
static constexpr size_t EVENT_BYTES = 192;         // the longest event queued, a truncation
static constexpr uint32_t QUEUED_EVENTS = 4;

static const char APPEND_HEAD[] = "{\"type\":\"input_audio_buffer.append\",\"audio\":\"";
static const char APPEND_TAIL[] = "\"}";

bool Uplink::setup(uint32_t mic_rate) {
  this->mic_rate_ = mic_rate;
  if (!this->converter_.setup(mic_rate, REPLY_RATE))
    return false;
  this->chunk_bytes_ = mic_rate / CHUNKS_PER_SECOND * sizeof(int16_t);
  if (!this->mic_.setup(MIC_RING_SECONDS * mic_rate * sizeof(int16_t)))
    return false;
  this->events_ = xQueueCreate(QUEUED_EVENTS, EVENT_BYTES);
  // one chunk in base64 with its envelope, converted or not, whichever is longer
  const size_t audio_bytes = std::max(this->chunk_bytes_, PCM_SAMPLES * sizeof(int16_t));
  this->frame_bytes_ = (audio_bytes + 2) / 3 * 4 + sizeof(APPEND_HEAD) + sizeof(APPEND_TAIL);
  this->frame_ = static_cast<char *>(heap_caps_malloc(this->frame_bytes_, MALLOC_CAP_SPIRAM));
  this->pcm_ = static_cast<int16_t *>(heap_caps_malloc(PCM_SAMPLES * sizeof(int16_t), MALLOC_CAP_SPIRAM));
  this->chunk_ = static_cast<uint8_t *>(heap_caps_malloc(this->chunk_bytes_, MALLOC_CAP_SPIRAM));
  return this->events_ != nullptr && this->frame_ != nullptr && this->pcm_ != nullptr && this->chunk_ != nullptr;
}

void Uplink::start_turn() {
  this->sent_ = 0;
  this->dropped_ = 0;
  this->convert_us_ = 0;
  this->starts_at_ = this->mic_.mark();
}

void Uplink::queue_event(const std::string &event) {
  char queued[EVENT_BYTES];
  if (event.size() >= sizeof(queued)) {
    ESP_LOGW(TAG, "An event of %u bytes is too long to send", static_cast<unsigned>(event.size()));
    return;
  }
  std::memcpy(queued, event.c_str(), event.size() + 1);
  if (xQueueSend(this->events_, queued, 0) != pdTRUE)
    ESP_LOGW(TAG, "Too many events waiting to be sent");
}

void Uplink::drop_events() { xQueueReset(this->events_); }

void Uplink::push_audio(const uint8_t *pcm, size_t len) {
  if (!this->mic_.write(pcm, len))
    this->dropped_ += len;
}

void Uplink::new_connection(uint32_t input_rate) {
  this->converting_ = input_rate != this->mic_rate_;
  this->sending_turn_ = 0;  // whatever turn it is, its audio is found anew
  this->configured_ = false;
}

void Uplink::send_next(Connection &connection, const std::string &session_update, bool ready) {
  if (!this->configured_) {
    this->configured_ = connection.send(session_update.data(), session_update.size());
    return;
  }
  if (!ready)
    return;  // it waits in order
  char queued[EVENT_BYTES];
  if (xQueueReceive(this->events_, queued, 0) == pdTRUE) {
    connection.send(queued, std::strlen(queued));
    return;
  }
  this->send_audio(connection);
}

void Uplink::send_audio(Connection &connection) {
  const uint32_t turn = this->turns_.turn();
  if (this->sending_turn_ != turn) {
    this->sending_turn_ = turn;
    this->mic_.skip_to(this->starts_at_);  // what is left of earlier turns goes
    this->converter_.reset();
  }
  const size_t len = this->mic_.read(this->chunk_, this->chunk_bytes_);
  if (len == 0)
    return;
  const int16_t *audio = reinterpret_cast<const int16_t *>(this->chunk_);
  size_t samples = len / sizeof(int16_t);
  if (this->converting_) {
    const int64_t started = esp_timer_get_time();
    samples = this->converter_.convert(audio, samples, this->pcm_, PCM_SAMPLES);
    this->convert_us_ += esp_timer_get_time() - started;
    audio = this->pcm_;
  }

  const size_t head = sizeof(APPEND_HEAD) - 1, tail = sizeof(APPEND_TAIL) - 1;
  std::memcpy(this->frame_, APPEND_HEAD, head);
  size_t encoded = 0;
  if (mbedtls_base64_encode(reinterpret_cast<unsigned char *>(this->frame_ + head), this->frame_bytes_ - head - tail,
                            &encoded, reinterpret_cast<const unsigned char *>(audio),
                            samples * sizeof(int16_t)) != 0) {
    this->dropped_ += len;
    return;
  }
  std::memcpy(this->frame_ + head + encoded, APPEND_TAIL, tail);
  if (connection.send(this->frame_, head + encoded + tail))
    this->sent_ += len;
  else
    this->dropped_ += len;
}

}  // namespace realtime
