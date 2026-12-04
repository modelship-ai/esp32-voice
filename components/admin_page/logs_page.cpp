#include "logs_page.h"

#include <cstdio>

#include "styles.h"

namespace admin {

std::string since_start(uint32_t ms) {
  const uint32_t seconds = ms / 1000;
  char text[24];
  std::snprintf(text, sizeof(text), "+%lu:%02lu:%02lu", static_cast<unsigned long>(seconds / 3600),
                static_cast<unsigned long>(seconds / 60 % 60), static_cast<unsigned long>(seconds % 60));
  return text;
}

void logs_start(PageWriter &out, const DeviceInfo &info) {
  begin_page(out, info, "Logs", styles::LOGS);
  page_header(out, info, Section::LOGS);
  out.raw("<div class=logs>");
}

void logs_line(PageWriter &out, const LogLine &line) {
  // "tag: message", the tag in bold
  const size_t colon = line.text.find(": ");
  const std::string tag = colon == std::string::npos ? "" : line.text.substr(0, colon);
  const std::string message = colon == std::string::npos ? line.text : line.text.substr(colon + 2);
  out.raw("<p class=\"log l").number(line.level).raw("\"><time>").raw(since_start(line.ms)).raw("</time>");
  out.raw("<b>").text(tag).raw("</b> ").text(message).raw("</p>");
}

void logs_end(PageWriter &out, const DeviceInfo &info, uint32_t count, bool again) {
  // A link to the address being shown only scrolls to #end, so Refresh alternates between two addresses.
  out.raw("</div><div class=bar><span>")
      .number(count)
      .raw(" lines \xc2\xb7 cleared on restart</span><a class=\"btn ghost\" href=\"")
      .raw(again ? "/logs#end" : "/logs?again#end")
      .raw("\">Refresh</a></div><div id=end></div>");
  end_page(out, info);
}

}  // namespace admin
