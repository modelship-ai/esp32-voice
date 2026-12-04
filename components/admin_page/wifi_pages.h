#pragma once

// The HTML for choosing a Wi-Fi network, on the home network and on the device's own hotspot. Plain C++.

#include <string>
#include <vector>

#include "html.h"
#include "networks.h"

namespace admin {

// The logged-in owner's Wi-Fi page. current: the network the device is on.
std::string wifi_page(const std::string &current, const std::vector<Network> &networks, const Notice &notice);
// Said while the device restarts to join ssid.
std::string wifi_restarting_page(const std::string &ssid);
// The hotspot's only page.
std::string hotspot_page(const std::vector<Network> &networks, const Notice &notice);
// After the hotspot's form: the device waits for its button. address: where the settings page will be.
std::string hotspot_confirm_page(const std::string &ssid, const std::string &address, int seconds);

}  // namespace admin
