#include "page_writer.h"

#include <cstring>

#include "form.h"

namespace admin {

void PageWriter::append(const char *data, size_t len) {
  while (this->open_ && len > 0) {
    const size_t room = PIECE_BYTES - this->piece_.size();
    const size_t part = len < room ? len : room;
    this->piece_.append(data, part);
    data += part;
    len -= part;
    if (this->piece_.size() == PIECE_BYTES) {
      this->open_ = this->write_(this->piece_);
      this->piece_.clear();
    }
  }
}

PageWriter &PageWriter::raw(const char *html) {
  this->append(html, std::strlen(html));
  return *this;
}

PageWriter &PageWriter::raw(const std::string &html) {
  this->append(html.data(), html.size());
  return *this;
}

PageWriter &PageWriter::text(const std::string &text) { return this->raw(escape_html(text)); }

PageWriter &PageWriter::number(long value) { return this->raw(std::to_string(value)); }

void PageWriter::finish() {
  if (this->open_ && !this->piece_.empty())
    this->open_ = this->write_(this->piece_);
  this->piece_.clear();
}

}  // namespace admin
