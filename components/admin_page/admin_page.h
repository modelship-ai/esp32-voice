#pragma once

// The ESPHome side of the settings page: loads what is stored, serves the page and hands what it saves to the
// voice. The page runs on the web server's task, the voice on the main loop; they meet only here.

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "esphome/components/realtime/realtime_voice.h"
#include "esphome/core/automation.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"

#include "certificate.h"
#include "hotspot_site.h"
#include "log_keeper.h"
#include "site.h"
#include "wake_models.h"
#include "wifi_link.h"

namespace esphome::admin_page {

class AdminPage : public Component, public ::admin::SiteHost, public ::admin::HotspotHost {
 public:
  void set_voice(realtime_voice::RealtimeVoice *voice) { this->voice_ = voice; }
  void set_log_keeper(LogKeeper *logs) { this->logs_ = logs; }
  void set_wifi_link(WifiLink *wifi) { this->wifi_ = wifi; }
  // The board's: set before setup().
  void set_title(const char *title) { this->title_ = title; }
  void set_button_name(const char *name) { this->button_name_ = name; }
  void set_hotspot_address(uint8_t a, uint8_t b, uint8_t c, uint8_t d);
  WakeModels &wake_models() { return this->wake_models_; }
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::AFTER_WIFI; }

  // SiteHost, on the web server's task
  bool has_password() override { return !this->password_.empty(); }
  bool set_password(const std::string &password) override;
  bool check_password(const std::string &password) override;
  bool save_settings(const ::realtime::Settings &settings) override;
  bool save_behaviour(const ::admin::Behaviour &behaviour) override;
  std::string last_problem() override;
  std::string random_token() override;
  int64_t now_ms() override;
  uint32_t kept_log_lines() override { return this->logs_->lines(); }
  uint32_t next_log_line() override { return this->logs_->next_line(); }
  bool read_log(::admin::LogCursor &cursor, ::admin::LogLine &out) override { return this->logs_->read(cursor, out); }
  ::admin::WifiStatus wifi_status() override { return this->wifi_->status(); }
  void join_network(const std::string &ssid, const std::string &password) override { this->wifi_->join({ssid, password}); }
  // WifiHost and HotspotHost, on either web server's task
  std::vector<::admin::Network> networks() override { return this->wifi_->networks(); }
  void request_scan() override { this->wifi_->request_scan(); }
  void offer_wifi(const ::admin::WifiEntry &entry) override { this->wifi_->offer(entry); }
  // DeviceHost
  ::admin::DeviceInfo info() override;

 protected:
  void apply_behaviour_();

  realtime_voice::RealtimeVoice *voice_{nullptr};
  LogKeeper *logs_{nullptr};
  WifiLink *wifi_{nullptr};
  WakeModels wake_models_;
  const char *title_{""};
  const char *button_name_{"button"};
  uint8_t hotspot_bytes_[4]{};  // the device's address on its hotspot
  std::string hotspot_address_;  // the same, as text
  std::unique_ptr<::admin::Site> site_;
  std::unique_ptr<::admin::HotspotSite> hotspot_site_;
  std::atomic<bool> hotspot_up_{false};  // for the name server's task
  ::admin::Certificate certificate_;
  std::string password_;  // the stored record, empty before the first visit; the web server's after setup()

  Mutex lock_;  // guards what follows
  ::realtime::Settings saved_;
  bool has_saved_{false};  // the voice has not taken saved_ yet
  ::admin::Behaviour behaviour_;
  bool has_behaviour_{true};  // the voice and the wake models have not been given behaviour_ yet
  std::string problem_;
};

}  // namespace esphome::admin_page
