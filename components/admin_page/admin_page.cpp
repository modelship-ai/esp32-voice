#include "admin_page.h"

#include <cstdio>

#include <esp_heap_caps.h>
#include <esp_random.h>
#include <esp_timer.h>

#include "esphome/core/application.h"
#include "esphome/core/log.h"

#include "dns_server.h"
#include "password.h"
#include "settings_codec.h"
#include "store.h"
#include "web_server.h"

namespace esphome::admin_page {

static const char *const TAG = "admin";

// the device's address on its hotspot, as the wifi: ap: settings give it
static const char *const HOTSPOT_ADDRESS = "192.168.7.1";
static const uint8_t HOTSPOT_BYTES[4] = {192, 168, 7, 1};

void AdminPage::setup() {
  // saved settings replace the YAML's, all of them
  std::string stored;
  ::realtime::Settings settings = this->voice_->settings();
  if (::admin::store_read("settings", stored)) {
    if (::admin::decode_settings(stored, settings))
      this->voice_->configure(settings);
    else
      ESP_LOGE(TAG, "The stored settings can't be read; using the built-in ones");
  }
  ::admin::store_read("password", this->password_);
  this->site_ = std::make_unique<::admin::Site>(*this, settings);
  this->hotspot_site_ = std::make_unique<::admin::HotspotSite>(*this, HOTSPOT_ADDRESS);
  if (!::admin::device_certificate(this->certificate_) ||
      !::admin::start_web_servers(*this->site_, *this->hotspot_site_, HOTSPOT_ADDRESS, this->certificate_) ||
      !::admin::start_dns_server(this->hotspot_up_, HOTSPOT_BYTES))
    this->mark_failed();
}

void AdminPage::loop() {
  this->hotspot_up_ = this->wifi_->hotspot();
  LockGuard guard(this->lock_);
  if (this->has_saved_) {
    this->voice_->configure(this->saved_);
    this->has_saved_ = false;
    ESP_LOGI(TAG, "New settings in use");
  }
  if (this->problem_ != this->voice_->last_problem())
    this->problem_ = this->voice_->last_problem();
}

std::string AdminPage::home_address() { return std::string("https://") + App.get_name().c_str() + ".local"; }

void AdminPage::dump_config() {
  ESP_LOGCONFIG(TAG, "Settings page: https://%s.local, password %s", App.get_name().c_str(),
                this->password_.empty() ? "not set yet" : "set");
}

bool AdminPage::set_password(const std::string &password) {
  const std::string record = ::admin::password_record(password);
  if (record.empty() || !::admin::store_write("password", record))
    return false;
  this->password_ = record;
  ESP_LOGI(TAG, "The page's password is set");
  return true;
}

bool AdminPage::check_password(const std::string &password) {
  const bool matches = ::admin::password_matches(this->password_, password);
  if (!matches)
    ESP_LOGW(TAG, "Wrong password on the page");
  return matches;
}

bool AdminPage::save_settings(const ::realtime::Settings &settings) {
  if (!::admin::store_write("settings", ::admin::encode_settings(settings)))
    return false;
  ESP_LOGI(TAG, "Settings saved; least internal memory free so far: %u KB",
           static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024));
  LockGuard guard(this->lock_);
  this->saved_ = settings;
  this->has_saved_ = true;
  return true;
}

std::string AdminPage::last_problem() {
  LockGuard guard(this->lock_);
  return this->problem_;
}

std::string AdminPage::random_token() {
  std::string token;
  for (int word = 0; word < 4; word++) {
    char hex[9];
    std::snprintf(hex, sizeof(hex), "%08lx", static_cast<unsigned long>(esp_random()));
    token += hex;
  }
  return token;
}

int64_t AdminPage::now_ms() { return esp_timer_get_time() / 1000; }

::admin::Firmware AdminPage::firmware() {
  char built[Application::BUILD_TIME_STR_SIZE];
  App.get_build_time_string(built);
#ifdef ESPHOME_PROJECT_VERSION
  const char *version = ESPHOME_PROJECT_VERSION;
#else
  const char *version = "without a number";
#endif
  return {version, built};
}

}  // namespace esphome::admin_page
