#include "downlink.h"

#include <cstring>

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <freertos/task.h>
#include <mbedtls/base64.h>

#include "clock.h"
#include "realtime_json.h"
#include "server_events.h"

namespace realtime {

static const char *const TAG = "realtime.downlink";

static constexpr size_t REPLY_RING_BYTES = 3 * 1024 * 1024;  // a minute of reply
static constexpr size_t BASE64_PIECE = 4096;  // characters decoded at a time, a multiple of 4
static constexpr uint32_t QUEUED_EVENTS = 16;

bool Downlink::setup() {
  if (!this->reply_.setup(REPLY_RING_BYTES))
    return false;
  this->events_ = xQueueCreate(QUEUED_EVENTS, sizeof(Event));
  this->lock_ = xSemaphoreCreateMutex();
  this->decoded_ = static_cast<uint8_t *>(heap_caps_malloc(BASE64_PIECE / 4 * 3, MALLOC_CAP_SPIRAM));
  return this->events_ != nullptr && this->lock_ != nullptr && this->decoded_ != nullptr;
}

void Downlink::start_turn() {
  xQueueReset(this->events_);
  this->reply_bytes_ = 0;
  xSemaphoreTake(this->lock_, portMAX_DELAY);
  this->item_.forget();  // an earlier turn's message is not this one's to truncate
  xSemaphoreGive(this->lock_);
}

bool Downlink::poll(Event &event) {
  while (xQueueReceive(this->events_, &event, 0) == pdTRUE) {
    if (event.connection == this->wanted_)
      return true;
  }
  return false;
}

bool Downlink::reply_ready() {
  const uint32_t wanted = this->wanted_;
  if (wanted == 0 || this->current_ != wanted || !this->turns_.answering())
    return false;
  this->reply_.skip_to(this->reply_starts_at_);  // an earlier turn's
  return true;
}

size_t Downlink::read_reply(uint8_t *out, size_t room) {
  return this->reply_ready() ? this->reply_.read(out, room) : 0;
}

size_t Downlink::reply_waiting() { return this->reply_ready() ? this->reply_.waiting() : 0; }

std::string Downlink::truncate_after(uint32_t played_bytes) {
  xSemaphoreTake(this->lock_, portMAX_DELAY);
  const std::string event = this->item_.truncate_after(played_bytes);
  xSemaphoreGive(this->lock_);
  return event;
}

void Downlink::report(EventKind kind, const char *value, bool question, const char *detail) {
  Event event;
  event.kind = kind;
  event.connection = this->current_;
  event.question = question;
  copy_string(value, event.text, sizeof(event.text));
  const size_t used = std::strlen(event.text);
  if (detail != nullptr && used + 2 < sizeof(event.text)) {
    event.text[used] = ' ';
    copy_string(detail, event.text + used + 1, sizeof(event.text) - used - 1);
  }
  xQueueSend(this->events_, &event, 0);
}

void Downlink::take(char *message) {
  const ServerEvent event = read_server_event(message, this->turns_, this->calls_);
  switch (event.kind) {
    case ServerEvent::Kind::NOTHING:
      break;
    case ServerEvent::Kind::REPORT:
      this->report(event.report, event.value, event.question, event.detail);
      break;
    case ServerEvent::Kind::REPLY_BEGAN:
      if (!this->turns_.chained())  // a response after tool calls goes on with the reply, what it held included
        this->reply_starts_at_ = this->reply_.mark();  // before the reader may look for it
      this->turns_.begin_response();
      break;
    case ServerEvent::Kind::REPLY_AUDIO:
      this->store_audio(message, const_cast<char *>(event.value));
      break;
    case ServerEvent::Kind::SESSION_CREATED:
      this->listing_.session_created(now_ms());
      break;
    case ServerEvent::Kind::LISTING_BEGAN:
      this->listing_.listing_began();
      break;
    case ServerEvent::Kind::LISTING_ENDED:
      this->listing_.listing_ended();
      break;
    case ServerEvent::Kind::NOT_TAKEN: {
      char why[160];
      copy_string(event.value, why, sizeof(why));
      ESP_LOGI(TAG, "The server did not take an event: %s", why);
      break;
    }
  }
}

// Decodes the audio of an audio event into the reply buffer, waiting for room until its turn is over or the
// connection is not wanted.
void Downlink::store_audio(const char *message, char *base64) {
  const uint32_t turn = this->turns_.response_turn();
  char item[80];
  copy_string(string_value(message, "\"item_id\""), item, sizeof(item));
  xSemaphoreTake(this->lock_, portMAX_DELAY);
  this->item_.note(item, this->reply_bytes_);
  xSemaphoreGive(this->lock_);
  if (base64 == nullptr)
    return;
  const size_t len = unescape_base64(base64);  // over the message, which is read no further
  for (size_t at = 0; at < len; at += BASE64_PIECE) {
    const size_t piece = len - at < BASE64_PIECE ? len - at : BASE64_PIECE;
    size_t bytes = 0;
    if (mbedtls_base64_decode(this->decoded_, BASE64_PIECE / 4 * 3, &bytes,
                              reinterpret_cast<const unsigned char *>(base64 + at), piece) != 0)
      return;
    while (true) {
      if (this->turns_.turn() != turn || this->wanted_ != this->current_)
        return;  // nobody will read it
      if (this->reply_.write(this->decoded_, bytes))
        break;
      vTaskDelay(pdMS_TO_TICKS(20));
    }
    this->reply_bytes_ += bytes;
  }
}

}  // namespace realtime
