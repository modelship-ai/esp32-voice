#include "marked_ring.h"

#include <cstring>

#include <esp_heap_caps.h>
#include <freertos/idf_additions.h>

namespace realtime {

bool MarkedRing::setup(size_t bytes) {
  this->ring_ = xRingbufferCreateWithCaps(bytes, RINGBUF_TYPE_BYTEBUF, MALLOC_CAP_SPIRAM);
  return this->ring_ != nullptr;
}

bool MarkedRing::write(const uint8_t *data, size_t len) {
  if (xRingbufferSend(this->ring_, data, len, 0) != pdTRUE)
    return false;
  this->written_ += len;
  return true;
}

const uint8_t *MarkedRing::take(size_t limit, size_t &len) {
  auto *taken = static_cast<const uint8_t *>(xRingbufferReceiveUpTo(this->ring_, &len, 0, limit));
  if (taken != nullptr)
    this->taken_ += len;
  return taken;
}

void MarkedRing::give(const uint8_t *taken) { vRingbufferReturnItem(this->ring_, const_cast<uint8_t *>(taken)); }

void MarkedRing::skip_to(uint32_t mark) {
  // signed, as the counts wrap
  while (static_cast<int32_t>(mark - this->taken_) > 0) {
    size_t len = 0;
    const uint8_t *stale = this->take(mark - this->taken_, len);
    if (stale == nullptr)
      return;
    this->give(stale);
  }
}

size_t MarkedRing::read(uint8_t *out, size_t room) {
  size_t copied = 0;
  // twice at most: the waiting bytes may wrap round the end of the ring
  while (copied < room) {
    size_t len = 0;
    const uint8_t *data = this->take(room - copied, len);
    if (data == nullptr)
      break;
    std::memcpy(out + copied, data, len);
    this->give(data);
    copied += len;
  }
  return copied;
}

size_t MarkedRing::waiting() const {
  UBaseType_t waiting = 0;
  vRingbufferGetInfo(this->ring_, nullptr, nullptr, nullptr, nullptr, &waiting);
  return waiting;
}

}  // namespace realtime
