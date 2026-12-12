#pragma once

// Reads the few string fields the device needs from a Realtime server event, without a JSON parser:
// audio events are tens of kilobytes. Plain C++, so it can be tested on a computer.

#include <cstddef>
#include <cstring>

namespace realtime {

// Where the string value of the first "key" starts in msg, spaced or not; nullptr if it has none.
// quoted_key includes its quotes, e.g. "\"type\"".
inline const char *string_value(const char *msg, const char *quoted_key) {
  const size_t key_len = std::strlen(quoted_key);
  for (const char *p = std::strstr(msg, quoted_key); p != nullptr; p = std::strstr(p + 1, quoted_key)) {
    const char *v = p + key_len;
    while (*v == ' ')
      v++;
    if (*v != ':')
      continue;  // the key's text appeared as a value
    v++;
    while (*v == ' ')
      v++;
    return *v == '"' ? v + 1 : nullptr;
  }
  return nullptr;
}

// Whether the string starting at value is exactly expected.
inline bool string_is(const char *value, const char *expected) {
  if (value == nullptr)
    return false;
  const size_t len = std::strlen(expected);
  return std::strncmp(value, expected, len) == 0 && value[len] == '"';
}

// How many "key"s in msg have the string value expected.
inline size_t count_values(const char *msg, const char *quoted_key, const char *expected) {
  const size_t key_len = std::strlen(quoted_key);
  size_t count = 0;
  for (const char *p = std::strstr(msg, quoted_key); p != nullptr; p = std::strstr(p + key_len, quoted_key)) {
    if (string_is(string_value(p, quoted_key), expected))
      count++;
  }
  return count;
}

// Whether any "key" in msg has the string value expected.
inline bool has_value(const char *msg, const char *quoted_key, const char *expected) {
  return count_values(msg, quoted_key, expected) > 0;
}

// Whether the string starting at value ends in a question mark, closing quotes and brackets aside.
inline bool ends_with_question(const char *value) {
  if (value == nullptr)
    return false;
  size_t end = 0;
  while (value[end] != '\0' && value[end] != '"')
    end += value[end] == '\\' && value[end + 1] != '\0' ? 2 : 1;
  while (end > 0) {
    if (end >= 2 && value[end - 2] == '\\')
      end -= 2;  // an escaped quote or line break
    else if (value[end - 1] == ' ' || value[end - 1] == '\'' || value[end - 1] == ')')
      end--;
    else
      break;
  }
  if (end > 0 && value[end - 1] == '?')
    return true;
  return end >= 3 && std::strncmp(value + end - 3, "\xef\xbc\x9f", 3) == 0;  // the full-width one
}

// Copies the string starting at value into out (always terminated), for logging. \" and \\ are
// unescaped and \n becomes a space; other escapes are kept as written.
inline void copy_string(const char *value, char *out, size_t cap) {
  size_t n = 0;
  if (value != nullptr) {
    for (const char *p = value; *p != '\0' && *p != '"' && n + 1 < cap; p++) {
      if (*p == '\\' && p[1] != '\0') {
        if (p[1] == '"' || p[1] == '\\') {
          out[n++] = *++p;
        } else if (p[1] == 'n') {
          out[n++] = ' ';
          p++;
        } else {
          out[n++] = *p;
        }
        continue;
      }
      out[n++] = *p;
    }
  }
  out[n] = '\0';
}

}  // namespace realtime
