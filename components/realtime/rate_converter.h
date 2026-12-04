#pragma once

// Converts mono PCM16 from a microphone's rate to the rate a server takes, as one continuous stream.
// Plain C++ over David Bryant's resampler (resampler.c, BSD), for the client's sending task.

#include <cstddef>
#include <cstdint>

namespace realtime {

class RateConverter {
 public:
  RateConverter() = default;
  RateConverter(const RateConverter &) = delete;
  RateConverter &operator=(const RateConverter &) = delete;
  ~RateConverter();

  // False when a rate is 0 or memory runs out. Equal rates pass the audio through.
  bool setup(uint32_t in_rate, uint32_t out_rate);
  // Forgets the audio before a break in the stream.
  void reset();
  // Converts count samples and returns how many were written to out, at most room.
  size_t convert(const int16_t *in, size_t count, int16_t *out, size_t room);

 private:
  static constexpr size_t BLOCK = 128;

  // resampler.h's Resample, kept out of this header: its names collide with ESPHome's own resampler
  void *resampler_{nullptr};  // null when the rates are equal
  double ratio_{1.0};             // output samples per input sample
  float in_[BLOCK];
  float out_[BLOCK];
};

}  // namespace realtime
