#include "rate_converter.h"

#include <cmath>
#include <cstring>

#include "resampler.h"

namespace realtime {

static constexpr int TAPS = 32;
static constexpr int DOWN_TAPS = 96;  // the anti-alias filter needs more
static constexpr int FILTERS = 64;
static constexpr double ANTI_ALIAS = 0.9;  // of the output's Nyquist frequency, when converting down
static constexpr float FULL_SCALE = 32768.0f;

static Resample *resample(void *resampler) { return static_cast<Resample *>(resampler); }

RateConverter::~RateConverter() {
  if (this->resampler_ != nullptr)
    resampleFree(resample(this->resampler_));
}

bool RateConverter::setup(uint32_t in_rate, uint32_t out_rate) {
  if (in_rate == 0 || out_rate == 0)
    return false;
  if (this->resampler_ != nullptr)
    resampleFree(resample(this->resampler_));
  this->resampler_ = nullptr;
  this->ratio_ = static_cast<double>(out_rate) / in_rate;
  if (in_rate == out_rate)
    return true;
  const double lowpass = this->ratio_ < 1.0 ? this->ratio_ * ANTI_ALIAS : 1.0;
  this->resampler_ = resampleInit(1, this->ratio_ < 1.0 ? DOWN_TAPS : TAPS, FILTERS, lowpass, SUBSAMPLE_INTERPOLATE | BLACKMAN_HARRIS);
  return this->resampler_ != nullptr;
}

void RateConverter::reset() {
  if (this->resampler_ != nullptr)
    resampleReset(resample(this->resampler_));
}

size_t RateConverter::convert(const int16_t *in, size_t count, int16_t *out, size_t room) {
  if (this->resampler_ == nullptr) {
    const size_t copied = count < room ? count : room;
    std::memcpy(out, in, copied * sizeof(int16_t));
    return copied;
  }
  size_t written = 0;
  while (count > 0) {
    const size_t block = count < BLOCK ? count : BLOCK;
    for (size_t i = 0; i < block; i++)
      this->in_[i] = in[i] / FULL_SCALE;
    size_t used = 0;
    // a full out_ stops the resampler early, so it takes the block in as many calls as it needs
    while (used < block) {
      const ResampleResult result = resampleProcessInterleaved(resample(this->resampler_), this->in_ + used, block - used,
                                                               this->out_, BLOCK, this->ratio_);
      used += result.input_used;
      for (size_t i = 0; i < result.output_generated && written < room; i++) {
        const long sample = lrintf(this->out_[i] * FULL_SCALE);
        out[written++] = sample > INT16_MAX ? INT16_MAX : sample < INT16_MIN ? INT16_MIN : sample;
      }
    }
    in += block;
    count -= block;
  }
  return written;
}

}  // namespace realtime
