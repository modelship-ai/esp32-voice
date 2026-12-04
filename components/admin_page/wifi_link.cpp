#include "wifi_link.h"

#include <esp_timer.h>

#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::admin_page {

static const char *const TAG = "admin.wifi";
static constexpr uint32_t COPY_MS = 2000;
static constexpr uint32_t SCAN_APART_MS = 5000;
static constexpr uint32_t JOIN_AFTER_MS = 1500;

static int64_t now_ms() { return esp_timer_get_time() / 1000; }

std::vector<::admin::Network> WifiLink::networks() {
  LockGuard guard(this->lock_);
  return this->networks_;
}

void WifiLink::request_scan() {
  LockGuard guard(this->lock_);
  this->scan_wanted_ = true;
}

::admin::WifiStatus WifiLink::status() {
  LockGuard guard(this->lock_);
  return this->status_;
}

void WifiLink::offer(const ::admin::WifiEntry &entry) {
  ESP_LOGI(TAG, "A network was chosen on the hotspot: press the button to confirm");
  LockGuard guard(this->lock_);
  this->pending_.offer(entry, now_ms());
}

void WifiLink::join(const ::admin::WifiEntry &entry) {
  LockGuard guard(this->lock_);
  this->joining_ = entry;
  this->join_asked_ms_ = millis();
  this->join_ = true;
}

bool WifiLink::confirm() {
  ::admin::WifiEntry entry;
  {
    LockGuard guard(this->lock_);
    if (!this->pending_.take(entry, now_ms()))
      return false;
  }
  this->join(entry);
  return true;
}

bool WifiLink::confirming() {
  LockGuard guard(this->lock_);
  return this->pending_.waiting(now_ms());
}

bool WifiLink::hotspot() const {
  auto *wifi = wifi::global_wifi_component;
  return wifi->is_ap_active() && !wifi->is_connected();
}

void WifiLink::setup() { wifi::global_wifi_component->add_scan_results_listener(this); }

// The list is copied only here: a copy takes internal memory, which is short.
void WifiLink::on_wifi_scan_results(const wifi::wifi_scan_vector_t<wifi::WiFiScanResult> &results) {
  std::vector<::admin::Network> seen;
  for (const auto &result : results)
    seen.push_back({std::string(result.get_ssid().c_str()), result.get_rssi(), result.get_with_auth()});
  if (seen.empty())
    return;  // the last list stays
  std::vector<::admin::Network> tidied = ::admin::tidy_networks(seen);
  LockGuard guard(this->lock_);
  this->networks_ = std::move(tidied);
}

void WifiLink::copy_status() {
  auto *wifi = wifi::global_wifi_component;
  ::admin::WifiStatus status;
  if (wifi->is_connected()) {
    char ssid[wifi::SSID_BUFFER_SIZE];
    status.ssid = wifi->wifi_ssid_to(ssid);
    status.rssi = wifi->wifi_rssi();
    for (const auto &address : wifi->wifi_sta_ip_addresses()) {
      if (address.is_set() && address.is_ip4()) {
        char text[network::IP_ADDRESS_BUFFER_SIZE];
        address.str_to(text);
        status.ip = text;
        break;
      }
    }
  }
  LockGuard guard(this->lock_);
  this->status_ = status;
}

// Scanning without breaking what the Wi-Fi component is doing.
void WifiLink::scan() {
  auto *wifi = wifi::global_wifi_component;
  this->scanned_ms_ = millis();
  if (wifi->is_connected())
    wifi->force_roam_check();  // a scan that keeps the connection
  else if (!wifi->has_sta())
    wifi->start_scanning();
  // else it is trying its network, which scans anyway
}

void WifiLink::loop() {
  auto *wifi = wifi::global_wifi_component;
  bool wanted, join;
  ::admin::WifiEntry entry;
  {
    LockGuard guard(this->lock_);
    wanted = this->scan_wanted_ && millis() - this->scanned_ms_ >= SCAN_APART_MS;
    if (wanted)
      this->scan_wanted_ = false;
    join = this->join_ && millis() - this->join_asked_ms_ >= JOIN_AFTER_MS;
    if (join) {
      this->join_ = false;
      entry = this->joining_;
    }
  }
  if (join) {
    ESP_LOGI(TAG, "Storing the new network and restarting");
    wifi->save_wifi_sta(entry.ssid, entry.password);
    App.safe_reboot();
    return;
  }
  // a hotspot with no network to try would list nothing until asked
  const bool up = wifi->is_ap_active();
  if (up && !this->hotspot_was_up_ && !wifi->has_sta())
    wanted = true;
  this->hotspot_was_up_ = up;
  if (wanted)
    this->scan();
  if (millis() - this->copied_ms_ >= COPY_MS) {
    this->copied_ms_ = millis();
    this->copy_status();
  }
}

}  // namespace esphome::admin_page
