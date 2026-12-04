#include "hotspot_site.h"

#include "form.h"
#include "page_writer.h"
#include "pending_wifi.h"
#include "wifi_pages.h"

namespace admin {

Response HotspotSite::show(const std::string &error, int status) {
  const DeviceInfo info = this->host_.info();
  const std::vector<Network> networks = this->host_.networks();
  return page_response([=](PageWriter &out) { hotspot_page(out, info, networks, {error, ""}); }, status);
}

Response HotspotSite::handle(const Request &request) {
  // A phone's check for internet access asks for some other name: sending it here makes the phone open the page.
  if (request.host != this->address_)
    return redirect_to("http://" + this->address_ + "/", 302);
  if (request.post && request.path == "/wifi") {
    WifiEntry entry;
    const std::string wrong = wifi_entry(parse_form(request.body), entry);
    if (!wrong.empty())
      return this->show(wrong, 400);
    this->host_.offer_wifi(entry);
    const DeviceInfo info = this->host_.info();
    const std::string ssid = entry.ssid;
    return page_response([=](PageWriter &out) {
      // where the settings page is once the device has joined
      hotspot_confirm_page(out, info, ssid, "https://" + info.name + ".local", PendingWifi::WAIT_MS / 1000);
    });
  }
  if (request.path == "/scan") {
    this->host_.request_scan();
    return redirect_to("/");
  }
  if (request.path != "/")
    return redirect_to("/");
  return this->show("", 200);
}

}  // namespace admin
