// SPDX-License-Identifier: GPL-3.0-only
#include "FaustBrass.h"

#include <stdexcept>

#include "Zones.h"

namespace vibebrass {

struct FaustBrass::Handles : public Zones {
  // Taken once: nothing is looked for while the sound is computed
  double *tube[2]{}, *tone = nullptr, *radius = nullptr, *knock = nullptr, *knocks = nullptr, *detuned[3]{}, *gained[3]{}, *slide = nullptr, *seconds = nullptr, *slides = nullptr;
};

FaustBrass::FaustBrass(const std::string& instrument, int seed) : program_(makeBrass(instrument)), zones_(std::make_unique<Handles>()) {
  if (!program_) throw std::runtime_error("no Faust program for " + instrument);
  program_->init(static_cast<int>(kEngineRate));
  program_->buildUserInterface(zones_.get());
  Handles& z = *zones_;
  z.tube[0] = z.find("tube 0"), z.tube[1] = z.find("tube 1"), z.tone = z.find("tone"), z.radius = z.find("radius");
  z.knock = z.find("knock/level"), z.knocks = z.find("knock/count"), z.slide = z.find("slide/level"), z.seconds = z.find("slide/seconds"), z.slides = z.find("slide/count");
  for (int m = 0; m < 3; ++m) {
    z.detuned[m] = z.find("knock/detuned " + std::to_string(m));
    z.gained[m] = z.find("knock/gain " + std::to_string(m));
  }
  *z.find("seed") = seed;
  in_.assign(static_cast<std::size_t>((kRows + 1) * kLargest * kHop), 0.0);
  lost_.assign(static_cast<std::size_t>(kLargest * kHop), 0.0);
}
FaustBrass::~FaustBrass() = default;
FaustBrass::FaustBrass(FaustBrass&&) noexcept = default;

void FaustBrass::reset() {
  *zones_->knocks = knocks_ = 0;
  *zones_->slides = slides_ = 0;
  program_->instanceConstants(static_cast<int>(kEngineRate));      // it also clears the wave at the bell, which is in a table
  program_->instanceClear();
}

void FaustBrass::brightness(double tone) { *zones_->tone = tone; }
void FaustBrass::radius(double metres) { *zones_->radius = metres; }

void FaustBrass::knock(double level, const double (&detuned)[3], const double (&gained)[3]) {
  *zones_->knock = level;
  for (int m = 0; m < 3; ++m) *zones_->detuned[m] = detuned[m], *zones_->gained[m] = gained[m];
  *zones_->knocks = knocks_ = (knocks_ + 1) % 1000000;
}

void FaustBrass::slide(double level, double seconds) {
  *zones_->slide = level, *zones_->seconds = seconds;
  *zones_->slides = slides_ = (slides_ + 1) % 1000000;
}

void FaustBrass::process(double* ahead, double* behind, const Controls& controls, const int (&route)[2], int hops) {
  *zones_->tube[0] = route[0], *zones_->tube[1] = route[1];
  double* in[kRows + 1];
  for (int j = 0; j <= kRows; ++j) in[j] = in_.data() + j * kLargest * kHop;
  const int size = hops * kHop;
  for (int i = 0; i < size; ++i) in[kRows][i] = breeze_[0] + (breeze_[1] - breeze_[0]) * (i + 1) / size;
  breeze_[0] = breeze_[1] = 0.0;
  for (int j = 0; j < kRows; ++j) {
    const double unit = j == kDelayA || j == kDelayB ? 1 / 4096.0 : j == kPlaceA || j == kPlaceB ? 1 / 8.0 : 1.0;      // see dsp/host.lib
    for (int k = 0; k < hops; ++k) {
      const double from = unit * controls.x[j][k], step = (unit * controls.x[j][k + 1] - from) / kHop;
      for (int i = 0; i < kHop; ++i) in[j][k * kHop + i] = from + i * step;
    }
  }
  double* out[] = {ahead, behind ? behind : lost_.data()};
  program_->compute(size, in, out);
}

}  // namespace vibebrass
