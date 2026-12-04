#include "setup_panel.h"

#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"

namespace esphome::admin_page {

static const char *const TAG = "admin.panel";

void SetupPanel::setup() {
  this->button_->add_on_state_callback([this](bool pressed) { this->on_button(pressed); });
}

void SetupPanel::on_button(bool pressed) {
  if (pressed) {
    this->hold_.press(millis());
    return;
  }
  if (this->hold_.release(millis()) != ::admin::Press::SHORT)
    return;
  if (!this->wifi_->confirm() && !this->wifi_->hotspot())
    this->short_press_trigger_.trigger();
}

void SetupPanel::loop() {
  if (this->hold_.tick(millis()) == ::admin::Press::RESET) {
    // everything stored goes: the network, the settings and key, the password and the certificate
    ESP_LOGW(TAG, "Factory reset: erasing the storage and restarting");
    global_preferences->reset();
    App.safe_reboot();
    return;
  }
  this->show();
}

void SetupPanel::show() {
  const int countdown = this->hold_.countdown(millis());
  const char *now = countdown >= 0               ? "reset"
                    : this->wifi_->confirming()  ? "confirm"
                    : this->wifi_->hotspot()     ? "setup"
                                                 : "none";
  const int percent = countdown >= 0 ? countdown / 5 * 5 : 0;  // in steps, so the ring isn't redrawn all the time
  if (this->shown_ == now && this->percent_ == percent)
    return;
  this->shown_ = now;
  this->percent_ = percent;
  this->ring_trigger_.trigger(this->shown_, percent);
}

}  // namespace esphome::admin_page
