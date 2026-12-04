#include "log_buffer.h"

#include <cstring>

namespace admin {

namespace {

// What precedes each line's text.
struct Header {
  uint32_t ms;
  uint16_t len;
  uint8_t level;
};

}  // namespace

void LogBuffer::put(size_t at, const void *bytes, size_t len) {
  at %= this->size_;
  const size_t first = len < this->size_ - at ? len : this->size_ - at;
  std::memcpy(this->storage_ + at, bytes, first);
  std::memcpy(this->storage_, static_cast<const char *>(bytes) + first, len - first);  // around the end
}

void LogBuffer::get(size_t at, void *bytes, size_t len) const {
  at %= this->size_;
  const size_t first = len < this->size_ - at ? len : this->size_ - at;
  std::memcpy(bytes, this->storage_ + at, first);
  std::memcpy(static_cast<char *>(bytes) + first, this->storage_, len - first);
}

void LogBuffer::add(uint32_t ms, uint8_t level, const char *text, size_t len) {
  if (this->storage_ == nullptr)
    return;
  if (len > TEXT_BYTES)
    len = TEXT_BYTES;
  const size_t need = sizeof(Header) + len;
  if (need > this->size_)
    return;
  while (this->size_ - this->used_ < need) {
    Header oldest;
    this->get(this->oldest_at_, &oldest, sizeof(oldest));
    this->oldest_at_ = (this->oldest_at_ + sizeof(oldest) + oldest.len) % this->size_;
    this->used_ -= sizeof(oldest) + oldest.len;
    this->oldest_++;
  }
  const Header header = {ms, static_cast<uint16_t>(len), level};
  this->put(this->oldest_at_ + this->used_, &header, sizeof(header));
  this->put(this->oldest_at_ + this->used_ + sizeof(header), text, len);
  this->used_ += need;
  this->added_++;
}

bool LogBuffer::read(LogCursor &cursor, LogLine &out) const {
  if (cursor.line <= this->oldest_) {
    cursor.line = this->oldest_;
    cursor.at = this->oldest_at_;
  }
  if (cursor.line >= this->added_)
    return false;
  Header header;
  this->get(cursor.at, &header, sizeof(header));
  out.ms = header.ms;
  out.level = header.level;
  out.text.resize(header.len);
  if (header.len > 0)
    this->get(cursor.at + sizeof(header), &out.text[0], header.len);
  cursor.at = (cursor.at + sizeof(header) + header.len) % this->size_;
  cursor.line++;
  return true;
}

}  // namespace admin
