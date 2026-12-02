// Tone test of the rate converter. With "--convert RATE" it converts raw PCM16 from stdin to 24 kHz on stdout.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "rate_converter.h"

static constexpr uint32_t OUT = 24000;

// feeds 40 ms pieces, as the device does
static std::vector<int16_t> convert(uint32_t rate, const std::vector<int16_t> &in) {
  realtime::RateConverter converter;
  if (!converter.setup(rate, OUT))
    std::exit(2);
  std::vector<int16_t> out;
  const size_t chunk = rate / 25;
  for (size_t at = 0; at < in.size(); at += chunk) {
    int16_t piece[1024];
    const size_t n = in.size() - at < chunk ? in.size() - at : chunk;
    const size_t written = converter.convert(in.data() + at, n, piece, 1024);
    out.insert(out.end(), piece, piece + written);
  }
  return out;
}

static std::vector<int16_t> tone(uint32_t rate, double hz) {
  std::vector<int16_t> samples(rate);  // one second
  for (size_t i = 0; i < samples.size(); i++)
    samples[i] = std::lrint(16000 * std::sin(2 * M_PI * hz * i / rate));
  return samples;
}

// Least-squares fit of a sine at hz: its level against the input's, and its power over the rest.
static void measure(const std::vector<int16_t> &out, double hz, double &gain_db, double &snr_db) {
  const size_t from = 100, to = out.size() - 100;
  double ss = 0, cc = 0, sc = 0, ys = 0, yc = 0;
  for (size_t i = from; i < to; i++) {
    const double s = std::sin(2 * M_PI * hz * i / OUT), c = std::cos(2 * M_PI * hz * i / OUT);
    ss += s * s, cc += c * c, sc += s * c, ys += out[i] * s, yc += out[i] * c;
  }
  const double det = ss * cc - sc * sc, a = (ys * cc - yc * sc) / det, b = (yc * ss - ys * sc) / det;
  double rest = 0;
  for (size_t i = from; i < to; i++) {
    const double e = out[i] - a * std::sin(2 * M_PI * hz * i / OUT) - b * std::cos(2 * M_PI * hz * i / OUT);
    rest += e * e;
  }
  const double amplitude = std::sqrt(a * a + b * b);
  gain_db = 20 * std::log10(amplitude / 16000);
  snr_db = 10 * std::log10(amplitude * amplitude / 2 / (rest / (to - from) + 1e-12));
}

static double level_db(const std::vector<int16_t> &out) {
  double sum = 0;
  for (size_t i = 100; i < out.size() - 100; i++)
    sum += static_cast<double>(out[i]) * out[i];
  return 10 * std::log10(sum / (out.size() - 200) / (16000.0 * 16000 / 2) + 1e-12);
}

int main(int argc, char **argv) {
  if (argc == 3 && std::strcmp(argv[1], "--convert") == 0) {
    std::vector<int16_t> in;
    int16_t sample;
    while (std::fread(&sample, sizeof(sample), 1, stdin) == 1)
      in.push_back(sample);
    const auto out = convert(std::atoi(argv[2]), in);
    std::fwrite(out.data(), sizeof(int16_t), out.size(), stdout);
    return 0;
  }
  bool ok = true;
  for (uint32_t rate : {8000u, 11025u, 16000u, 22050u, 24000u, 32000u, 44100u, 48000u}) {
    for (double hz : {300.0, 1000.0, 3000.0}) {
      const auto out = convert(rate, tone(rate, hz));
      double gain, snr;
      measure(out, hz, gain, snr);
      const bool pass = std::fabs(out.size() - static_cast<double>(OUT)) < 100 && std::fabs(gain) < 0.5 && snr > 55;
      ok &= pass;
      std::printf("%5u Hz in, %4.0f Hz tone: %zu samples, gain %+.2f dB, SNR %.0f dB%s\n", rate, hz, out.size(), gain,
                  snr, pass ? "" : "  FAIL");
    }
  }
  // a tone above 12 kHz must not fold back into the output
  for (uint32_t rate : {32000u, 44100u, 48000u}) {
    const double left = level_db(convert(rate, tone(rate, 14000)));
    ok &= left < -40;
    std::printf("%5u Hz in, 14000 Hz tone: %.0f dB left%s\n", rate, left, left < -40 ? "" : "  FAIL");
  }
  std::puts(ok ? "converter: OK" : "converter: FAILED");
  return ok ? 0 : 1;
}
