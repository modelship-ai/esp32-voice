#pragma once

// The newest log lines, in a block of memory the owner gives: adding a line drops the oldest ones that are in the
// way. Plain C++; not safe to use from two threads at once.

#include <cstddef>
#include <cstdint>
#include <string>

namespace admin {

struct LogLine {
  uint32_t ms{0};    // since the device started
  uint8_t level{0};  // ESPHome's: 1 an error, 2 a warning, 3 information
  std::string text;
};

// A place in the buffer. A new one is at the oldest line.
struct LogCursor {
  uint32_t line{0};  // the number of the line, counting all ever added
  size_t at{0};      // where it starts
};

class LogBuffer {
 public:
  static constexpr size_t TEXT_BYTES = 400;  // of one line; the rest is cut off

  // storage must outlive the buffer and be bigger than one line.
  void use(char *storage, size_t size) {
    this->storage_ = storage;
    this->size_ = size;
  }
  void add(uint32_t ms, uint8_t level, const char *text, size_t len);
  // The number the next line added will have.
  uint32_t next_line() const { return this->added_; }
  // How many lines are kept.
  uint32_t lines() const { return this->added_ - this->oldest_; }
  // The line at cursor, which moves past it. False when there is none yet. A cursor whose line has been dropped
  // goes on from the oldest.
  bool read(LogCursor &cursor, LogLine &out) const;

 protected:
  void put(size_t at, const void *bytes, size_t len);
  void get(size_t at, void *bytes, size_t len) const;

  char *storage_{nullptr};
  size_t size_{0};
  size_t oldest_at_{0};
  size_t used_{0};
  uint32_t oldest_{0};  // the number of the oldest line kept
  uint32_t added_{0};
};

}  // namespace admin
