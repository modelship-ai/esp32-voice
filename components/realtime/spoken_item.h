#pragma once

// The spoken message being received, so that an interruption can tell the server how much of it was heard.
// Plain C++; whoever shares one between tasks locks it.

#include <cstdint>
#include <cstring>
#include <string>

#include "event.h"
#include "session_message.h"

namespace realtime {

class SpokenItem {
 public:
  // Audio of the message id is at reply byte at; the first of a message's is where it starts.
  void note(const char *id, uint32_t at) {
    if (std::strncmp(id, this->id_, sizeof(this->id_) - 1) == 0)
      return;
    std::strncpy(this->id_, id, sizeof(this->id_) - 1);
    this->starts_at_ = at;
  }
  void forget() { this->id_[0] = '\0'; }
  // The truncation to send when the first played_bytes of the reply were heard, or "" when there is none:
  // no message, or none of it heard. The message is forgotten.
  std::string truncate_after(uint32_t played_bytes) {
    std::string event;
    if (this->id_[0] != '\0' && played_bytes >= this->starts_at_) {
      const uint32_t bytes_per_ms = REPLY_RATE / 1000 * sizeof(int16_t);
      event = truncate_message(this->id_, (played_bytes - this->starts_at_) / bytes_per_ms);
    }
    this->forget();
    return event;
  }

 private:
  char id_[80]{};
  uint32_t starts_at_{0};  // in the turn's reply bytes
};

}  // namespace realtime
