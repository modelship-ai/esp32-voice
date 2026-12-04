#pragma once

// The pages for choosing a Wi-Fi network, on the home network and on the device's own hotspot. Plain C++.

#include <string>
#include <vector>

#include "html.h"
#include "networks.h"

namespace admin {

// The logged-in owner's Wi-Fi page.
void wifi_page(PageWriter &out, const DeviceInfo &info, const WifiStatus &status, const std::vector<Network> &networks,
               const Notice &notice);
// Said while the device restarts to join ssid.
void wifi_restarting_page(PageWriter &out, const DeviceInfo &info, const std::string &ssid);
// The hotspot's only page.
void hotspot_page(PageWriter &out, const DeviceInfo &info, const std::vector<Network> &networks, const Notice &notice);
// After the hotspot's form: the device waits for its button. address: where the settings page will be.
void hotspot_confirm_page(PageWriter &out, const DeviceInfo &info, const std::string &ssid, const std::string &address,
                          int seconds);
// How many of four bars a signal of rssi dBm shows.
int signal_bars(int rssi);

}  // namespace admin
