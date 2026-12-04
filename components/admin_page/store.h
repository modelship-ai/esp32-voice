#pragma once

// What the page keeps in flash (NVS): small named blobs of bytes. Plain ESP-IDF.

#include <string>

namespace admin {

// False when there is nothing under key, or it can't be read.
bool store_read(const char *key, std::string &out);
// Replaces what is under key, whole or not at all. False when it can't.
bool store_write(const char *key, const std::string &bytes);

}  // namespace admin
