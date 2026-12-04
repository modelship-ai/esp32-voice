#pragma once

// An ESPHome log message as the page shows it. Plain C++.

#include <cstddef>
#include <string>

namespace admin {

// tag and what the message says, without the colour codes and the "[I][tag:123]: " it comes with.
std::string log_text(const char *tag, const char *message, size_t len);

}  // namespace admin
