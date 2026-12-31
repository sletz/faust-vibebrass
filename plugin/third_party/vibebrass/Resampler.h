// From the rate of the engine to the one of the host, block by block. Port of python/vibebrass/live/rate.py.

#pragma once

#include <vector>

#include "Numeric.h"

namespace vibebrass {

class Resampler {
public:
  /// To be made where one may wait. Throws if the rate cannot be used. longest: samples asked for at once.
  Resampler(double from, double to, int longest);
  void clear();
  int need(int n) const;                               // samples to give for n more
  double* room() { return buffer_.data() + kept_; }    // where to write them
  void give(int given, int n, double* out);
  double delay() const { return delay_; }              // s

private:
  Buffer bank_, buffer_;                               // [phase, coefficient]
  int up_ = 1, down_ = 1, taps_ = 1, kept_ = 0, first_ = 0, phase_ = 0;
  double delay_ = 0.0;
};

}  // namespace vibebrass
