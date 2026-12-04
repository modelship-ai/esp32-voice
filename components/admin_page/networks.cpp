#include "networks.h"

#include <algorithm>

namespace admin {

std::vector<Network> tidy_networks(const std::vector<Network> &seen) {
  std::vector<Network> out;
  for (const Network &network : seen) {
    if (network.ssid.empty())
      continue;  // hidden: its name has to be typed
    const auto same = std::find_if(out.begin(), out.end(), [&](const Network &n) { return n.ssid == network.ssid; });
    if (same == out.end())
      out.push_back(network);
    else if (network.rssi > same->rssi)
      *same = network;
  }
  std::stable_sort(out.begin(), out.end(), [](const Network &a, const Network &b) { return a.rssi > b.rssi; });
  return out;
}

std::string wifi_entry(const Fields &fields, WifiEntry &out) {
  const std::string typed = field(fields, "hidden");
  out.ssid = typed.empty() ? field(fields, "network") : typed;
  out.password = field(fields, "password");
  // the limits of the 802.11 standard and of WPA
  if (out.ssid.empty())
    return "Pick a network, or type the name of a hidden one.";
  if (out.ssid.size() > 32)
    return "A network name has at most 32 characters.";
  if (!out.password.empty() && (out.password.size() < 8 || out.password.size() > 64))
    return "A Wi-Fi password has 8 to 64 characters. Leave it empty for an open network.";
  return "";
}

}  // namespace admin
