#include "form.h"

namespace admin {

namespace {

int hex_value(char c) {
  if (c >= '0' && c <= '9')
    return c - '0';
  if (c >= 'a' && c <= 'f')
    return c - 'a' + 10;
  if (c >= 'A' && c <= 'F')
    return c - 'A' + 10;
  return -1;
}

std::string decoded(const std::string &text) {
  std::string out;
  for (size_t at = 0; at < text.size(); at++) {
    char c = text[at];
    if (c == '+') {
      c = ' ';
    } else if (c == '%' && at + 2 < text.size() && hex_value(text[at + 1]) >= 0 && hex_value(text[at + 2]) >= 0) {
      c = static_cast<char>(hex_value(text[at + 1]) * 16 + hex_value(text[at + 2]));
      at += 2;
    }
    if (c != '\r')  // browsers send CR LF
      out += c;
  }
  return out;
}

}  // namespace

Fields parse_form(const std::string &body) {
  Fields fields;
  size_t start = 0;
  while (start < body.size()) {
    size_t end = body.find('&', start);
    if (end == std::string::npos)
      end = body.size();
    const std::string pair = body.substr(start, end - start);
    const size_t equals = pair.find('=');
    if (equals != std::string::npos)
      fields[decoded(pair.substr(0, equals))] = decoded(pair.substr(equals + 1));
    start = end + 1;
  }
  return fields;
}

std::string field(const Fields &fields, const char *name) {
  const auto found = fields.find(name);
  return found == fields.end() ? "" : found->second;
}

std::string escape_html(const std::string &text) {
  std::string out;
  for (const char c : text) {
    switch (c) {
      case '&':
        out += "&amp;";
        break;
      case '<':
        out += "&lt;";
        break;
      case '>':
        out += "&gt;";
        break;
      case '"':
        out += "&quot;";
        break;
      case '\'':
        out += "&#39;";
        break;
      default:
        out += c;
    }
  }
  return out;
}

}  // namespace admin
