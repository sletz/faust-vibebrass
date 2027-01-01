// One brass instrument, from the lips to 1 m from the bell, computed by a Faust program made with dsp/vibebrass.lib (dsp/<instrument>_host.dsp): what
// stands in for the Kernel of VibeBrass, and for what its Performer and its Musician compute themselves: the brightness, the noises of the valves and
// of the slide, the sound behind the bell. The hands of the original (Performer) give it the same numbers at the same samples.
//
// Derived from cpp/engine/Kernel.h of VibeBrass. SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <memory>
#include <string>
#include <vector>

#include "Numeric.h"

class dsp;

namespace vibebrass {

constexpr double kEngineRate = 96000.0;                // Hz
constexpr int kHop = 16;                               // samples between two values of the controls
constexpr int kSegments = 4;                           // of the outward tube
constexpr int kLine = 4096;                            // samples: the longest tube
constexpr double kHopRate = kEngineRate / kHop;
constexpr int kLargest = 32;                           // hops computed at once
constexpr double kSoundSpeed = 347.2, kAirDensity = 1.177;      // m/s, kg/m3

/// Rows of the controls. DelayA and DelayB: samples of the way back; Fade goes from A (0) to B (1). PlaceA and PlaceB: of a plunger.
/// Buzz: of the lips under a slur, in step with the swing that they have when it is 0, BuzzLead turns ahead.
enum ControlRow { kMouth, kLipFrequency, kLipOpening, kLipMass, kLipQuality, kDelayA, kDelayB, kFade, kBreathNoise, kPlaceA, kPlaceB, kBuzz, kBuzzFrequency, kBuzzLead, kRows };

/// The first column is the end of the block before; then one value for each hop, with straight lines in between.
struct Controls {
  double x[kRows][kLargest + 1];
};

/// The Faust program of an instrument, null if there is none. Written by scripts/embed_instruments.py.
std::unique_ptr<::dsp> makeBrass(const std::string& instrument);

class FaustBrass {
public:
  /// To be made where one may wait. seed: of its noises.
  FaustBrass(const std::string& instrument, int seed);
  ~FaustBrass();
  FaustBrass(FaustBrass&&) noexcept;
  /// Nothing sounds and nothing moves.
  void reset();
  /// The pressure at 1 m, Pa, for whole hops, ahead of the bell and behind it. route: the bells before and after a valve moves.
  void process(double* ahead, double* behind, const Controls& controls, const int (&route)[2], int hops);

  // --- for the next block on
  /// -1 to 1: 7 dB less or more at high frequency.
  void brightness(double tone);
  /// Of what the sound comes out of, m: the sound behind it is the duller for it.
  void radius(double metres);
  /// Valves land, a little after: factors on the frequencies and on the levels of three modes.
  void knock(double level, const double (&detuned)[3], const double (&gained)[3]);
  /// The slide moves for these seconds.
  void slide(double level, double seconds);
  /// The wheel moves the slide: rms of its noise at the start and at the end of the next block, Pa. Only for this block.
  void breeze(double from, double to) { breeze_[0] = from, breeze_[1] = to; }

private:
  struct Handles;
  std::unique_ptr<::dsp> program_;
  std::unique_ptr<Handles> zones_;
  Buffer in_, lost_;                                   // [row][sample]: those of the controls, then the noise of the wheel
  double breeze_[2] = {};
  int knocks_ = 0, slides_ = 0;
};

}  // namespace vibebrass
