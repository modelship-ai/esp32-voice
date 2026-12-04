#include "admin_page.h"

#include <algorithm>
#include <cstdio>
#include <ctime>

#include <esp_chip_info.h>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <soc/soc_caps.h>

#include "esphome/core/application.h"
#include "esphome/core/log.h"
#include "esphome/core/version.h"

#include "dns_server.h"
#include "password.h"
#include "settings_codec.h"
#include "settings_form.h"
#include "store.h"
#include "web_server.h"

namespace esphome::admin_page {

static const char *const TAG = "admin";

void AdminPage::set_hotspot_address(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
  const uint8_t bytes[4] = {a, b, c, d};
  char text[16];
  std::snprintf(text, sizeof(text), "%u.%u.%u.%u", a, b, c, d);
  std::copy(bytes, bytes + 4, this->hotspot_bytes_);
  this->hotspot_address_ = text;
}

void AdminPage::setup() {
  // saved settings replace the YAML's, all of them
  std::string stored;
  ::realtime::Settings settings = this->voice_->settings();
  if (::admin::store_read("settings", stored) && !::admin::decode_settings(stored, settings))
    ESP_LOGE(TAG, "The stored settings can't be read; using the built-in ones");
  ::admin::choose_turn_detection(settings);
  this->voice_->configure(settings);
  const ::admin::WakeWords &wake_words = this->wake_models_.choices();
  this->behaviour_ = ::admin::default_behaviour(wake_words);
  // stored as "wake" since it held only that
  if (::admin::store_read("wake", stored) && !::admin::decode_behaviour(stored, wake_words, this->behaviour_))
    ESP_LOGE(TAG, "The stored wake word and conversation can't be read; using the built-in ones");
  ::admin::store_read("password", this->password_);
  this->site_ = std::make_unique<::admin::Site>(*this, settings, this->behaviour_);
  this->hotspot_site_ = std::make_unique<::admin::HotspotSite>(*this, this->hotspot_address_.c_str());
  if (!::admin::device_certificate(App.get_name().c_str(), this->certificate_) ||
      !::admin::start_web_servers(*this->site_, *this->hotspot_site_, this->hotspot_address_.c_str(),
                                  this->certificate_) ||
      !::admin::start_dns_server(this->hotspot_up_, this->hotspot_bytes_))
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
  this->wake_models_.use(behaviour.wake_word, behaviour.sensitivity);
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
  std::snprintf(model, sizeof(model), "%s rev%d.%d", ESPHOME_VARIANT, chip.revision / 100, chip.revision % 100);
  info.chip = model;
  info.uptime_s = esp_timer_get_time() / 1000000;
  info.internal_free_kb = heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024;
  info.internal_lowest_kb = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024;
  info.psram_free_kb = heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024;
  info.title = this->title_;
  info.button_name = this->button_name_;
#if SOC_WIFI_SUPPORT_5G
  info.five_ghz = true;
#endif
  info.wake_words = this->wake_models_.choices();
  return info;
}

}  // namespace esphome::admin_page
