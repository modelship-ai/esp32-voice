#pragma once

// Writes a page a piece at a time, so that a whole page is never held in memory. Plain C++.

#include <cstddef>
#include <string>

#include "http.h"

namespace admin {

class PageWriter {
 public:
  static constexpr size_t PIECE_BYTES = 1024;

  explicit PageWriter(const Write &write) : write_(write) {}
  // HTML as it is.
  PageWriter &raw(const char *html);
  PageWriter &raw(const std::string &html);
  // Text that came from outside: escaped for an element or a quoted attribute.
  PageWriter &text(const std::string &text);
  PageWriter &number(long value);
  // Sends what is left.
  void finish();
  // Whether the browser is still there: when not, what is written goes nowhere.
  bool open() const { return this->open_; }

 protected:
  void append(const char *data, size_t len);

  const Write &write_;
  std::string piece_;
  bool open_{true};
};

}  // namespace admin
