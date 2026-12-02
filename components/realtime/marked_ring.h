#pragma once

// A byte ring in PSRAM between one writing task and one reading task. The writer's mark() lets the reader
// drop what was written before it, so one turn's audio never runs into the next. Used by the client for
// the microphone's audio and the server's.

#include <atomic>
#include <cstddef>
#include <cstdint>

#include <freertos/FreeRTOS.h>
#include <freertos/ringbuf.h>

namespace realtime {

class MarkedRing {
 public:
  bool setup(size_t bytes);
  // Writer: all of data goes in, or nothing and false. Never blocks.
  bool write(const uint8_t *data, size_t len);
  // How much has ever been written.
  uint32_t mark() const { return this->written_.load(); }
  // Reader: drops everything written before mark.
  void skip_to(uint32_t mark);
  // Reader: moves up to room bytes into out and returns how many. Never blocks.
  size_t read(uint8_t *out, size_t room);
  size_t waiting() const;

 private:
  // The next waiting bytes, at most limit, as they lie in the ring; give() them back after use.
  const uint8_t *take(size_t limit, size_t &len);
  void give(const uint8_t *taken);

  RingbufHandle_t ring_{nullptr};
  std::atomic<uint32_t> written_{0};
  uint32_t taken_{0};  // the reader's
};

}  // namespace realtime
