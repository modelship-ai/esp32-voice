#pragma once

// The behaviour of the device's own hotspot, over plain HTTP: choosing a network and nothing else. The password
// of the page and the API key never travel here. Plain C++.

#include <string>

#include "http.h"
#include "networks.h"

namespace admin {

class HotspotHost : public virtual WifiHost {
 public:
  // Keeps the choice until the device's button confirms it.
  virtual void offer_wifi(const WifiEntry &entry) = 0;
  // Where the settings page is once the device has joined, such as https://voice-pe-0918ab.local
  virtual std::string home_address() = 0;
};

class HotspotSite : public Handler {
 public:
  // address: the device's own on the hotspot.
  HotspotSite(HotspotHost &host, const char *address) : host_(host), address_(address) {}
  Response handle(const Request &request) override;

 protected:
  HotspotHost &host_;
  const std::string address_;
};

}  // namespace admin
