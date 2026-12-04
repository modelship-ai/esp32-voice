#pragma once

// What the device's pages are made of. Plain C++. Text given to these is escaped here.

#include <string>

#include "choice.h"
#include "device_info.h"
#include "page_writer.h"

namespace admin {

// A line above a form: nothing, something that went wrong, or something that went well.
struct Notice {
  std::string error;
  std::string done;
};

// The pages of someone who is logged in, in the order of the links between them.
enum class Section { NONE, SETTINGS, WIFI, LOGS, DEVICE };

// A page's start. title: before " · " and the device's title; style: what it adds to the shared styles.
void begin_page(PageWriter &out, const DeviceInfo &info, const char *title, const char *style);
// The logo and the device's name, with a log out button and the links when section is not NONE; opens <main>.
void page_header(PageWriter &out, const DeviceInfo &info, Section section);
// The start of a page that is one small form: the logo, the name, and nothing else.
void login_header(PageWriter &out, const DeviceInfo &info);
// Closes <main> and the document.
void end_page(PageWriter &out, const DeviceInfo &info);

// A paragraph of class kind, or nothing when text is empty.
void paragraph(PageWriter &out, const char *kind, const std::string &text);
void notices(PageWriter &out, const Notice &notice);
// Small print under a field; nothing for null.
void hint(PageWriter &out, const char *text);
// A labelled input named and identified name; attributes go into the tag as they are.
void input(PageWriter &out, const char *name, const char *label, const std::string &value, const char *attributes,
           const char *help = nullptr);
// A field for a password, empty always; id when it must differ from the name.
void password_input(PageWriter &out, const char *name, const char *label, const char *attributes,
                    const char *id = nullptr);

// A labelled list to pick one of choices from, named and identified name.
void select_input(PageWriter &out, const char *name, const char *label, const Choice *choices, size_t count,
                  const std::string &chosen);

// For a field that holds a name or an address.
static constexpr const char *NAME_FIELD = "class=m spellcheck=false autocapitalize=off";

}  // namespace admin
