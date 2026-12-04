#pragma once

// The building blocks of the device's pages. Plain C++. Text given to them is escaped here.

#include <string>

namespace admin {

// A line above a form: nothing, something that went wrong, or something that went well.
struct Notice {
  std::string error;
  std::string done;
};

// Everything up to the page's own content, and what closes it.
std::string page_head();
extern const char PAGE_END[];
std::string page(const std::string &body);

// A paragraph of class kind, or nothing when text is empty.
std::string line(const char *kind, const std::string &text);
std::string lines(const Notice &notice);
std::string hint(const char *text);  // small print under a field; null for none
// A labelled input; attributes go into the tag as they are.
std::string input(const char *name, const char *label, const std::string &value, const std::string &attributes,
                  const char *help = nullptr);

// For a field that is a name or an address.
static constexpr const char *PLAIN = "autocapitalize=none autocorrect=off spellcheck=false autocomplete=off";

}  // namespace admin
