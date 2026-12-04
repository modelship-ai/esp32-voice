#include "log_text.h"

namespace admin {

std::string log_text(const char *tag, const char *message, size_t len) {
  std::string plain;
  for (size_t at = 0; at < len; at++) {
    if (message[at] == '\033') {  // ESC [ … m
      while (at + 1 < len && message[at] != 'm')
        at++;
      continue;
    }
    plain += message[at];
  }
  const size_t head = plain.find("]: ");
  if (!plain.empty() && plain[0] == '[' && head != std::string::npos)
    plain.erase(0, head + 3);
  return std::string(tag) + ": " + plain;
}

}  // namespace admin
