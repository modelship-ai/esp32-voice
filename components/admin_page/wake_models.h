#pragma once

// The wake words the board recognises itself, as its YAML lists them: one is on at a time, at the sensitivity
// chosen. Empty on a board without micro_wake_word.

#include <cstdint>
#include <string>
#include <vector>

#include "esphome/core/defines.h"
#ifdef USE_MICRO_WAKE_WORD
#include "esphome/components/micro_wake_word/streaming_model.h"
#endif

#include "behaviour.h"

namespace esphome::admin_page {

class WakeModels {
 public:
#ifdef USE_MICRO_WAKE_WORD
  // value: the model's id, which is stored; label: what the page shows. The cutoffs are the probability the word
  // must reach, out of 255, for slightly, moderately and very sensitive.
  void add(const char *value, const char *label, micro_wake_word::WakeWordModel *model, uint8_t slight,
           uint8_t moderate, uint8_t very);
#endif
  const ::admin::WakeWords &choices() const { return this->choices_; }
  // Main loop only.
  void use(const std::string &word, const std::string &sensitivity);

 private:
  ::admin::WakeWords choices_;
#ifdef USE_MICRO_WAKE_WORD
  struct Model {
    micro_wake_word::WakeWordModel *model;
    uint8_t cutoffs[3];
  };
  std::vector<Model> models_;  // in choices_' order
#endif
};

}  // namespace esphome::admin_page
