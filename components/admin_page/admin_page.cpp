#include "admin_page.h"

#include <cstdio>
#include <ctime>

#include <esp_chip_info.h>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <esp_timer.h>

#include "esphome/core/application.h"
#include "esphome/core/log.h"
#include "esphome/core/version.h"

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
  // stored as "wake" since it held only that
  if (::admin::store_read("wake", stored) && !::admin::decode_behaviour(stored, this->behaviour_))
    ESP_LOGE(TAG, "The stored wake word and conversation can't be read; using the built-in ones");
  ::admin::store_read("password", this->password_);
  this->site_ = std::make_unique<::admin::Site>(*this, settings, this->behaviour_);
  this->hotspot_site_ = std::make_unique<::admin::HotspotSite>(*this, HOTSPOT_ADDRESS);
  if (!::admin::device_certificate(this->certificate_) ||
      !::admin::start_web_servers(*this->site_, *this->hotspot_site_, HOTSPOT_ADDRESS, this->certificate_) ||
      !::admin::start_dns_server(this->hotspot_up_, HOTSPOT_BYTES))
    this->mark_failed();
}

void AdminPage::loop() {
  this->hotspot_up_ = this->wifi_->hotspot();
  this->apply_behaviour_();
  LockGuard guard(this->lock_);
  if (this->has_saved_) {
    this->voice_->configure(this->saved_);
    this->has_saved_ = false;
    ESP_LOGI(TAG, "New settings in use");
  }
  if (this->problem_ != this->voice_->last_problem())
    this->problem_ = this->voice_->last_problem();
}

void AdminPage::apply_behaviour_() {
  ::admin::Behaviour behaviour;
  {
    LockGuard guard(this->lock_);
    if (!this->has_behaviour_)
      return;
    behaviour = this->behaviour_;
    this->has_behaviour_ = false;
  }
  this->voice_->set_conversation(behaviour.follows_up(), behaviour.memory_ms());
  this->wake_trigger_.trigger(behaviour.wake_word, behaviour.sensitivity);
  ESP_LOGI(TAG, "Wake word %s, sensitivity %s; listening again %s, conversations kept %s min",
           behaviour.wake_word.c_str(), behaviour.sensitivity.c_str(), behaviour.follow_up.c_str(),
           behaviour.memory.c_str());
}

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

bool AdminPage::save_behaviour(const ::admin::Behaviour &behaviour) {
  if (!::admin::store_write("wake", ::admin::encode_behaviour(behaviour)))
    return false;
  LockGuard guard(this->lock_);
  this->behaviour_ = behaviour;
  this->has_behaviour_ = true;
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

::admin::DeviceInfo AdminPage::info() {
  ::admin::DeviceInfo info;
  info.name = App.get_name().c_str();
#ifdef ESPHOME_PROJECT_VERSION
  info.version = ESPHOME_PROJECT_VERSION;
#else
  info.version = "without a number";
#endif
  const time_t built = App.get_build_time();
  struct tm utc = {};
  char when[24] = "";
  if (gmtime_r(&built, &utc) != nullptr)
    std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M UTC", &utc);
  info.built = when;
  info.esphome = ESPHOME_VERSION;
  esp_chip_info_t chip;
  esp_chip_info(&chip);
  char model[32];
  std::snprintf(model, sizeof(model), "ESP32-S3 rev%d.%d", chip.revision / 100, chip.revision % 100);
  info.chip = model;
  info.uptime_s = esp_timer_get_time() / 1000000;
  info.internal_free_kb = heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024;
  info.internal_lowest_kb = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024;
  info.psram_free_kb = heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024;
  return info;
}

}  // namespace esphome::admin_page
