#pragma once

// The ESPHome side of the logs: keeps what the device logs, from early in its start, for the page to read.

#include "esphome/core/component.h"
#include "esphome/core/helpers.h"

#include "log_buffer.h"

namespace esphome::admin_page {

class LogKeeper : public Component {
 public:
  void setup() override;
  float get_setup_priority() const override { return setup_priority::BUS; }  // before most things log

  // Safe from any task.
  uint32_t next_line();
  uint32_t lines();
  bool read(::admin::LogCursor &cursor, ::admin::LogLine &out);

 protected:
  void add(uint8_t level, const char *tag, const char *message, size_t len);

  Mutex lock_;  // guards buffer_
  ::admin::LogBuffer buffer_;
};

}  // namespace esphome::admin_page
