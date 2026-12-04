#pragma once

// Wi-Fi networks as the pages offer and take them. Plain C++.

#include <string>
#include <vector>

#include "form.h"

namespace admin {

struct Network {
  std::string ssid;
  int rssi{0};     // signal, in dBm
  bool locked{false};
};

// What the pages need of the radio.
class WifiHost {
 public:
  // The networks last seen, each once, strongest first.
  virtual std::vector<Network> networks() = 0;
  virtual void request_scan() = 0;
};

// A network someone chose, with its password.
struct WifiEntry {
  std::string ssid;
  std::string password;  // empty for an open network
};

// Each named network once with its strongest signal, strongest first.
std::vector<Network> tidy_networks(const std::vector<Network> &seen);
// The network a form chose: the typed name, else the one picked. Returns what is wrong, or an empty string.
std::string wifi_entry(const Fields &fields, WifiEntry &out);

}  // namespace admin
