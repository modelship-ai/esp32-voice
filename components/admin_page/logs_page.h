#pragma once

// The page of the kept log. It is written a line at a time as the lines are read, so it comes as a start, lines and
// an end. Plain C++.

#include <cstdint>
#include <string>

#include "html.h"
#include "log_buffer.h"

namespace admin {

void logs_start(PageWriter &out, const DeviceInfo &info);
void logs_line(PageWriter &out, const LogLine &line);
// The line count and Refresh sit below the lines, where the page opens. count: how many lines were written.
// again: this page was itself loaded by Refresh.
void logs_end(PageWriter &out, const DeviceInfo &info, uint32_t count, bool again);
// The time since the device started, as +h:mm:ss; the device has no clock.
std::string since_start(uint32_t ms);

}  // namespace admin
