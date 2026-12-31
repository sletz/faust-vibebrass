#include "Resampler.h"

#include <cmath>
#include <numeric>
#include <stdexcept>

#include "Simd.h"

namespace vibebrass {

namespace {

constexpr double kHalf = 24.0;                         // coefficients on each side, at the lower rate

double bessel(double x) {
  double sum = 1.0, term = 1.0;
  for (int k = 1; k < 60; ++k) sum += term *= (0.5 * x / k) * (0.5 * x / k);
  return sum;
}

}  // namespace

Resampler::Resampler(double from, double to, int longest) {
  const long a = std::lround(from), b = std::lround(to);
  if (a <= 0 || b < 8000 || b > 768000) throw std::runtime_error("this sample rate cannot be used");
  const long common = std::gcd(a, b);
  up_ = static_cast<int>(b / common), down_ = static_cast<int>(a / common);
  if (up_ != down_) {
    const double ratio = static_cast<double>(down_) / up_;
    taps_ = 2 * static_cast<int>(std::ceil(kHalf * std::max(1.0, ratio)));
    const auto phases = static_cast<std::size_t>(up_), taps = static_cast<std::size_t>(taps_);
    const double cut = 0.92 * std::min(1.0, 1.0 / ratio) / up_, middle = 0.5 * (static_cast<double>(taps * phases) - 1);
    bank_.resize(phases * taps);
    for (std::size_t p = 0; p < phases; ++p) {
      double sum = 0.0;
      for (std::size_t m = 0; m < taps; ++m) {
        const double x = static_cast<double>(m * phases + p) - middle, window = bessel(7.0 * std::sqrt(std::max(0.0, 1.0 - x * x / (middle * middle))));
        sum += bank_[p * taps + taps - 1 - m] = window * (x == 0.0 ? cut : std::sin(kPi * cut * x) / (kPi * x));
      }
      for (std::size_t m = 0; m < taps; ++m) bank_[p * taps + m] /= sum;
    }
    delay_ = 0.5 * (taps_ - 1.0 / up_) / static_cast<double>(a);
  }
  buffer_.resize(static_cast<std::size_t>(2 * taps_ + static_cast<int>(std::ceil(static_cast<double>(longest) * down_ / up_)) + 8));
  clear();
}

void Resampler::clear() {
  std::fill(buffer_.begin(), buffer_.end(), 0.0);
  kept_ = taps_ - 1;
  first_ = phase_ = 0;
}

int Resampler::need(int n) const {
  if (up_ == down_) return n;
  const long long last = first_ + (phase_ + static_cast<long long>(n - 1) * down_) / up_ + taps_;
  return static_cast<int>(std::max(0ll, last - kept_));
}

void Resampler::give(int given, int n, double* out) {
  if (up_ == down_) {
    std::copy(buffer_.data(), buffer_.data() + n, out);
    return;
  }
  int first = first_, phase = phase_;
  for (int i = 0; i < n; ++i) {
    out[i] = dot(bank_.data() + static_cast<std::size_t>(phase) * static_cast<std::size_t>(taps_), buffer_.data() + first, taps_);
    phase += down_;
    first += phase / up_;
    phase %= up_;
  }
  const int have = kept_ + given, used = std::min(first, have);
  std::copy(buffer_.data() + used, buffer_.data() + have, buffer_.data());
  kept_ = have - used;
  first_ = first - used;
  phase_ = phase;
}

}  // namespace vibebrass
