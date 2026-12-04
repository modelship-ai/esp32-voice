#pragma once

// What a browser's form and an HTML page need of text. Plain C++.

#include <map>
#include <string>

namespace admin {

using Fields = std::map<std::string, std::string>;

// The fields of an application/x-www-form-urlencoded body. A line break arrives as "\n" alone.
Fields parse_form(const std::string &body);
// value, or an empty string when the form has no such field.
std::string field(const Fields &fields, const char *name);
// text, safe to put in an element or in a quoted attribute.
std::string escape_html(const std::string &text);

}  // namespace admin
