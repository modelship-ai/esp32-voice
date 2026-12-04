#include "wifi_pages.h"

#include "form.h"
#include "pages.h"

namespace admin {

namespace {

// The networks to pick from, a box for a hidden one, and the password.
std::string picker(const std::string &action, const std::string &scan, const std::vector<Network> &networks) {
  std::string out = "<form method=post action=" + action + "><fieldset><legend>Network</legend>";
  if (networks.empty())
    out += "<p>No networks seen yet.</p>";
  for (const Network &network : networks) {
    out += "<label><input type=radio name=network value=\"" + escape_html(network.ssid) + "\">" +
           escape_html(network.ssid) + " <small>" + (network.locked ? "locked" : "open") + ", " +
           std::to_string(network.rssi) + " dBm</small></label>";
  }
  out += "<p><a href=\"" + scan + "\">Scan again</a></p>";
  out += input("other", "Other network", "", PLAIN, "The name of a hidden network. It wins over the list.");
  out += input("password", "Password", "", "type=password autocomplete=off", "Empty for an open network.");
  return out + "<small>The device only joins 2.4 GHz networks.</small><button>Save</button></fieldset></form>";
}

}  // namespace

std::string wifi_page(const std::string &current, const std::vector<Network> &networks, const Notice &notice) {
  const std::string on = current.empty() ? "" : "<p>Connected to " + escape_html(current) + ".</p>";
  return page(nav() + lines(notice) + on +
              "<p class=warn>Saving restarts the device. If it can't join, it opens its own hotspot after about a "
              "minute.</p>" +
              picker("/wifi", "/wifi?scan", networks));
}

std::string wifi_restarting_page(const std::string &ssid) {
  return page("<p class=done>Restarting to join " + escape_html(ssid) +
              ".</p><p>Reload this address in a minute. If it doesn't answer, look for the device's own hotspot.</p>");
}

std::string hotspot_page(const std::vector<Network> &networks, const Notice &notice) {
  return page(lines(notice) + "<p>Choose the Wi-Fi network for this device.</p>" +
              picker("/wifi", "/scan", networks));
}

std::string hotspot_confirm_page(const std::string &ssid, const std::string &address, int seconds) {
  return page("<p class=warn><b>Now press the centre button on the device</b>, within " + std::to_string(seconds) +
              " seconds.</p><p>It then restarts and joins " + escape_html(ssid) +
              ". Put your phone back on that network and open <b>" + escape_html(address) +
              "</b></p><p>Note the address: this hotspot closes. If it appears again after a minute or two, the "
              "device could not join; connect to it and try again.</p>");
}

}  // namespace admin
