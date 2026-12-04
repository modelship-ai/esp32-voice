#include "wake_models.h"

namespace esphome::admin_page {

#ifdef USE_MICRO_WAKE_WORD

void WakeModels::add(const char *value, const char *label, micro_wake_word::WakeWordModel *model, uint8_t slight,
                     uint8_t moderate, uint8_t very) {
  this->choices_.push_back({value, label});
  this->models_.push_back({model, {slight, moderate, very}});
}

void WakeModels::use(const std::string &word, const std::string &sensitivity) {
  const int level = sensitivity == "very" ? 2 : sensitivity == "moderate" ? 1 : 0;
  for (size_t i = 0; i < this->models_.size(); i++) {
    const Model &each = this->models_[i];
    if (word == this->choices_[i].value) {
      each.model->set_probability_cutoff(each.cutoffs[level]);
      each.model->enable();
    } else {
      each.model->disable();
    }
  }
}

#else

void WakeModels::use(const std::string &, const std::string &) {}

#endif

}  // namespace esphome::admin_page
