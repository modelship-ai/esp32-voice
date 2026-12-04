#pragma once

// What the device itself offers during setup: its button confirms a network and, held, erases everything; its
// ring says which of these is going on. A short press at other times is the owner's to use.

#include <string>

#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/core/automation.h"
#include "esphome/core/component.h"

#include "hold_button.h"
#include "wifi_link.h"

namespace esphome::admin_page {

class SetupPanel : public Component {
 public:
  void set_button(binary_sensor::BinarySensor *button) { this->button_ = button; }
  void set_wifi_link(WifiLink *wifi) { this->wifi_ = wifi; }
  void setup() override;
  void loop() override;

  Trigger<> *get_short_press_trigger() { return &this->short_press_trigger_; }
  // Fires when what the ring should show changes: "reset" (with how far, 0 to 100), "confirm", "setup" or "none".
  Trigger<std::string, int> *get_ring_trigger() { return &this->ring_trigger_; }
  // Whether the ring is taken by setup, so nothing else should draw on it.
  bool owns_ring() const { return this->shown_ != "none"; }

 protected:
  void on_button(bool pressed);
  void show();

  binary_sensor::BinarySensor *button_{nullptr};
  WifiLink *wifi_{nullptr};
  ::admin::HoldButton hold_;
  Trigger<> short_press_trigger_;
  Trigger<std::string, int> ring_trigger_;
  std::string shown_{"none"};
  int percent_{0};
};

}  // namespace esphome::admin_page
