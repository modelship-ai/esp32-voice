#include "html.h"

#include "styles.h"

namespace admin {

namespace {

struct Link {
  Section section;
  const char *path;
  const char *label;
};
// "#end" opens the logs at their newest line, there being no script to scroll there
const Link LINKS[] = {{Section::SETTINGS, "/", "Settings"},
                      {Section::WIFI, "/wifi", "Wi-Fi"},
                      {Section::LOGS, "/logs#end", "Logs"},
                      {Section::DEVICE, "/device", "Device"}};

}  // namespace

void begin_page(PageWriter &out, const DeviceInfo &info, const char *title, const char *style) {
  out.raw("<!doctype html><html lang=en><head><meta charset=utf-8>"
          "<meta name=viewport content=\"width=device-width,initial-scale=1\">"
          "<link rel=icon href=\"data:,\"><title>")  // or the browser asks for an icon on a connection of its own
      .raw(title)
      .raw(" \xc2\xb7 ")
      .text(info.title)
      .raw("</title><style>")
      .raw(styles::BASE)
      .raw(style)
      .raw("</style></head><body>");
}

void page_header(PageWriter &out, const DeviceInfo &info, Section section) {
  out.raw("<header>").raw(styles::LOGO).raw("<div><h1>").text(info.title).raw("</h1><small>").text(info.name);
  out.raw("</small></div>");
  if (section != Section::NONE)
    out.raw("<form method=post action=/logout><button class=ghost>Log out</button></form>");
  out.raw("</header>");
  if (section != Section::NONE) {
    out.raw("<nav>");
    for (const Link &link : LINKS) {
      out.raw("<a href=").raw(link.path).raw(link.section == section ? " aria-current=page>" : ">").raw(link.label);
      out.raw("</a>");
    }
    out.raw("</nav>");
  }
  out.raw("<main>");
}

void login_header(PageWriter &out, const DeviceInfo &info) {
  out.raw("<main class=login>").raw(styles::LOGO).raw("<h1>").text(info.title).raw("</h1><small>").text(info.name);
  out.raw("</small>");
}

void end_page(PageWriter &out, const DeviceInfo &info) {
  out.raw("</main><footer>Firmware ")
      .text(info.version)
      .raw(" \xc2\xb7 powered by <a href=https://github.com/modelship-ai/modelship>modelship</a></footer></body></html>");
}

void paragraph(PageWriter &out, const char *kind, const std::string &text) {
  if (!text.empty())
    out.raw("<p class=").raw(kind).raw(" role=status>").text(text).raw("</p>");
}

void notices(PageWriter &out, const Notice &notice) {
  paragraph(out, "error", notice.error);
  paragraph(out, "done", notice.done);
}

void hint(PageWriter &out, const char *text) {
  if (text != nullptr)
    out.raw("<small>").raw(text).raw("</small>");
}

void input(PageWriter &out, const char *name, const char *label, const std::string &value, const char *attributes,
           const char *help) {
  out.raw("<label for=").raw(name).raw(">").raw(label).raw("</label><input id=").raw(name).raw(" name=").raw(name);
  if (!value.empty())
    out.raw(" value=\"").text(value).raw("\"");
  out.raw(" ").raw(attributes).raw(">");
  hint(out, help);
}

void select_input(PageWriter &out, const char *name, const char *label, const Choice *choices, size_t count,
                  const std::string &chosen) {
  out.raw("<label for=").raw(name).raw(">").raw(label).raw("</label><select id=").raw(name).raw(" name=").raw(name);
  out.raw(">");
  for (size_t i = 0; i < count; i++) {
    out.raw("<option value=\"").raw(choices[i].value).raw(chosen == choices[i].value ? "\" selected>" : "\">");
    out.raw(choices[i].label).raw("</option>");
  }
  out.raw("</select>");
}

void password_input(PageWriter &out, const char *name, const char *label, const char *attributes, const char *id) {
  const char *known_as = id != nullptr ? id : name;
  out.raw("<label for=").raw(known_as).raw(">").raw(label).raw("</label><input id=").raw(known_as).raw(" name=").raw(name);
  out.raw(" type=password ").raw(attributes).raw(">");
}

}  // namespace admin
