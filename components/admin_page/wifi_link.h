#pragma once

// The ESPHome side of the pages' Wi-Fi needs: what networks there are, joining one, and the choice that waits
// for the button. The web servers ask from their own tasks; ESPHome's Wi-Fi is only touched on the main loop.

#include <string>
#include <vector>

#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"

#include "networks.h"
#include "pending_wifi.h"

namespace esphome::admin_page {

class WifiLink : public Component, public wifi::WiFiScanResultsListener {
 public:
  void setup() override;
  void loop() override;
  float get_setup_priority() const override { return setup_priority::AFTER_WIFI; }

  // From any task.
  std::vector<::admin::Network> networks();
  void request_scan();
  ::admin::WifiStatus status();
  void offer(const ::admin::WifiEntry &entry);
  // Stores the network and restarts, after long enough for the page's answer to leave.
  void join(const ::admin::WifiEntry &entry);

  // Main loop only.
  // Joins the offered network, if one is waiting.
  bool confirm();
  bool confirming();
  // Whether the device's own hotspot is up and it is on no network.
  bool hotspot() const;
  // A scan has finished.
  void on_wifi_scan_results(const wifi::wifi_scan_vector_t<wifi::WiFiScanResult> &results) override;

 protected:
  void copy_status();
  void scan();

  Mutex lock_;  // guards what follows
  std::vector<::admin::Network> networks_;
  ::admin::WifiStatus status_;
  ::admin::PendingWifi pending_;
  ::admin::WifiEntry joining_;
  uint32_t join_asked_ms_{0};
  bool join_{false};
  bool scan_wanted_{false};

  // the main loop's
  uint32_t copied_ms_{0};
  uint32_t scanned_ms_{0};
  bool hotspot_was_up_{false};
};

}  // namespace esphome::admin_page
