#include "device_page.h"

#include "styles.h"

namespace admin {

namespace {

void fact(PageWriter &out, const char *name, const std::string &value) {
  out.raw("<dt>").raw(name).raw("</dt><dd>").text(value).raw("</dd>");
}

}  // namespace

std::string uptime_text(uint32_t seconds) {
  const uint32_t minutes = seconds / 60, hours = minutes / 60, days = hours / 24;
  if (days > 0)
    return std::to_string(days) + " d " + std::to_string(hours % 24) + " h";
  if (hours > 0)
    return std::to_string(hours) + " h " + std::to_string(minutes % 60) + " min";
  return std::to_string(minutes) + " min";
}

void device_page(PageWriter &out, const DeviceInfo &info, const Notice &notice) {
  begin_page(out, info, "Device", styles::DEVICE);
  page_header(out, info, Section::DEVICE);
  notices(out, notice);
  out.raw("<fieldset><legend>About</legend><dl class=kv>");
  fact(out, "Firmware", info.version);
  fact(out, "Built", info.built);
  fact(out, "ESPHome", info.esphome);
  fact(out, "Chip", info.chip);
  fact(out, "Uptime", uptime_text(info.uptime_s));
  fact(out, "Memory free",
       std::to_string(info.internal_free_kb) + " KB internal \xc2\xb7 " + std::to_string(info.psram_free_kb) + " KB PSRAM");
  fact(out, "Lowest free", std::to_string(info.internal_lowest_kb) + " KB internal");
  out.raw("</dl></fieldset><form method=post action=/password><fieldset><legend>Password</legend>");
  password_input(out, "current", "Current password", "autocomplete=current-password required", "cur");
  password_input(out, "new", "New password", "autocomplete=new-password minlength=8 required");
  password_input(out, "again", "The same again", "autocomplete=new-password minlength=8 required");
  out.raw("<small>At least 8 characters.</small><button>Change password</button></fieldset></form>");
  end_page(out, info);
}

}  // namespace admin
