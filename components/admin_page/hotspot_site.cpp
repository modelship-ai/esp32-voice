#include "hotspot_site.h"

#include "form.h"
#include "pending_wifi.h"
#include "wifi_pages.h"

namespace admin {

Response HotspotSite::handle(const Request &request) {
  // A phone's check for internet access asks for some other name: sending it here makes the phone open the page.
  if (request.host != this->address_)
    return redirect_to("http://" + this->address_ + "/", 302);
  if (request.post && request.path == "/wifi") {
    WifiEntry entry;
    const std::string wrong = wifi_entry(parse_form(request.body), entry);
    if (!wrong.empty())
      return html_response(hotspot_page(this->host_.networks(), {wrong, ""}), 400);
    this->host_.offer_wifi(entry);
    return html_response(
        hotspot_confirm_page(entry.ssid, this->host_.home_address(), PendingWifi::WAIT_MS / 1000));
  }
  if (request.path == "/scan") {
    this->host_.request_scan();
    return redirect_to("/");
  }
  if (request.path != "/")
    return redirect_to("/");
  return html_response(hotspot_page(this->host_.networks(), {}));
}

}  // namespace admin
