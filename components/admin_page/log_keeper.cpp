#include "log_keeper.h"

#include <esp_heap_caps.h>

#include "esphome/components/logger/logger.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#include "log_text.h"

namespace esphome::admin_page {

static const char *const TAG = "admin.log";
static constexpr size_t LOG_BYTES = 100 * 1024;

void LogKeeper::setup() {
  // external RAM: the internal one is short
  auto *storage = static_cast<char *>(heap_caps_malloc(LOG_BYTES, MALLOC_CAP_SPIRAM));
  if (storage == nullptr || logger::global_logger == nullptr) {
    ESP_LOGE(TAG, "The page will have no logs");
    return;
  }
  this->buffer_.use(storage, LOG_BYTES);
  logger::global_logger->add_log_callback(
      this, [](void *self, uint8_t level, const char *tag, const char *message, size_t len) {
        static_cast<LogKeeper *>(self)->add(level, tag, message, len);
      });
}

// Runs inside the logger: it must not log.
void LogKeeper::add(uint8_t level, const char *tag, const char *message, size_t len) {
  if (level > ESPHOME_LOG_LEVEL_INFO)
    return;
  const std::string text = ::admin::log_text(tag, message, len);
  LockGuard guard(this->lock_);
  this->buffer_.add(millis(), level, text.data(), text.size());
}

uint32_t LogKeeper::next_line() {
  LockGuard guard(this->lock_);
  return this->buffer_.next_line();
}

uint32_t LogKeeper::lines() {
  LockGuard guard(this->lock_);
  return this->buffer_.lines();
}

bool LogKeeper::read(::admin::LogCursor &cursor, ::admin::LogLine &out) {
  LockGuard guard(this->lock_);
  return this->buffer_.read(cursor, out);
}

}  // namespace esphome::admin_page
