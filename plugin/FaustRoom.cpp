// SPDX-License-Identifier: GPL-3.0-only
#include "FaustRoom.h"

#include <algorithm>
#include <cmath>

#include "FaustBrass.h"
#include "Zones.h"

namespace vibebrass {

namespace {

constexpr double kSpeed = 343.21462268256795;          // m/s, of sound at 20 degrees: `speed` of dsp/halls.lib
constexpr double kLongest[] = {0.0, 0.576, 1.905, 2.392, 3.879};     // s, to fall by 60 dB, where it takes longest: `longest_decay`
constexpr int kLatest = 32768 + 8;                     // samples: the longest way to a microphone
constexpr int kDesign = 2048;                          // samples, for the programs to prepare their filters and their echoes

double distance(const Point& a, const Point& b) { return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }

/// Where the microphones of the array are: the two of a pair, and the third one of a tree.
std::vector<Point> microphones(Array kind, const Point& centre, const Point& size) {
  constexpr double spacing[] = {0.60, 0, 0.17, 0.30, 0, 2.0, 0};
  const double half = spacing[static_cast<int>(kind)] / 2;
  std::vector<Point> out = {{centre[0] - half, centre[1], centre[2]}, {centre[0] + half, centre[1], centre[2]}};
  if (kind == Array::DeccaTree) out.push_back({centre[0], centre[1] - 1.5, centre[2]});
  for (Point& p : out)
    for (std::size_t k = 0; k < 3; ++k) p[k] = std::max(0.3, std::min(size[k] - 0.3, p[k]));
  return out;
}

/// The ways, m, of the 18 reflections on two surfaces from a source to a place (Allen and Berry 1979).
void reflections(const Point& from, const Point& to, const Point& size, std::vector<double>& out) {
  constexpr int axis[6][3] = {{0, 0, 0}, {0, 1, 1}, {1, 1, 1}, {1, 0, 2}, {-1, 0, 2}, {-1, 1, 3}};      // lengths, turned, surfaces that it meets
  for (const auto& x : axis)
    for (const auto& y : axis)
      for (const auto& z : axis) {
        if (x[2] + y[2] + z[2] != 2) continue;
        const int* side[3] = {x, y, z};
        Point image;
        for (std::size_t k = 0; k < 3; ++k) image[k] = (1 - 2 * side[k][1]) * from[k] + 2 * side[k][0] * size[k];
        out.push_back(distance(image, to));
      }
}

}  // namespace

FaustRoom::FaustRoom(Hall hall, const Point& size, Array array, const Point& centre, double back, double height, const std::vector<Source>& bells)
    : buses_(kBuses, kChunk), heard_(kBuses, kChunk) {
  // What depends on all the musicians: when the first sound comes, which nobody waits for; when that of the farthest one comes; and when the
  // reverberation takes over from the first reflections.
  const auto places = microphones(array, centre, size);
  Point middle{};
  for (const Point& p : places)
    for (std::size_t k = 0; k < 3; ++k) middle[k] += p[k] / static_cast<double>(places.size());
  double nearest = 1e9, farthest = 0.0;
  std::vector<double> second;
  for (const Source& s : bells) {
    for (const Point& p : places) nearest = std::min(nearest, distance(s.position, p));
    farthest = std::max(farthest, distance(s.position, middle));
    reflections(s.position, middle, size, second);
  }
  std::sort(second.begin(), second.end());
  const std::size_t half = second.size() / 2;
  const auto prepare = [&](::dsp& program) {
    Zones z;
    program.init(static_cast<int>(kEngineRate));
    program.buildUserInterface(&z);
    *z.find("scene/hall") = static_cast<int>(hall) - 1, *z.find("scene/array") = static_cast<int>(array);
    *z.find("scene/back") = back, *z.find("scene/height") = height;
    *z.find("scene/sooner") = std::max(0.0, std::floor(std::min(nearest / 343.3 * kEngineRate, nearest / kSpeed * kEngineRate - 2)));
    return z;
  };
  hall_ = makeHall();
  const Zones shared = prepare(*hall_);
  *shared.find("scene/mixing") = 0.5 * (second[half - 1] + second[half]) / kSpeed, *shared.find("scene/farthest") = farthest / kSpeed;
  level_ = shared.find("scene/level");
  life_ = static_cast<long long>((1.4 * kLongest[static_cast<int>(hall)] + 0.5) * kEngineRate);
  for (const Source& s : bells) {
    seats_.push_back({makeSeat(), 0});
    const Zones z = prepare(*seats_.back().program);
    *z.find("bell/x") = s.position[0], *z.find("bell/y") = s.position[1], *z.find("bell/z") = s.position[2];
    *z.find("bell/sideways") = s.axis[0], *z.find("bell/onward") = s.axis[1], *z.find("bell/upward") = s.axis[2];
  }
  // The programs take the scene, and prepare what depends on it, while nothing sounds.
  double *in[kBuses], *out[kBuses];
  buses_.clear();
  for (int k = 0; k < kBuses; ++k) in[k] = buses_[k], out[k] = heard_[k];
  for (int done = 0; done < kDesign; done += kChunk) {
    for (Seat& s : seats_) s.program->compute(kChunk, in, out);
    hall_->compute(kChunk, in, out);
  }
  for (Seat& s : seats_) s.quiet = kLatest;
  quiet_ = life_;
}

FaustRoom::~FaustRoom() = default;

void FaustRoom::process(const double* const* sources, double* const* out, int frames, double wet) {
  *level_ = wet;
  double *bus[kBuses], *heard[kBuses];
  for (int k = 0; k < kBuses; ++k) bus[k] = buses_[k], heard[k] = heard_[k];
  for (int at = 0; at < frames; at += kChunk) {
    const int n = std::min(kChunk, frames - at);
    buses_.clear();
    bool sound = false;
    for (std::size_t s = 0; s < seats_.size(); ++s) {
      const double* in[2] = {sources[2 * s] + at, sources[2 * s + 1] + at};
      const auto silent = [n](const double* x) { return std::all_of(x, x + n, [](double v) { return v == 0.0; }); };
      Seat& seat = seats_[s];
      seat.quiet = silent(in[0]) && silent(in[1]) ? std::min<long long>(seat.quiet + n, 1 << 30) : 0;
      if (seat.quiet > kLatest + kChunk) continue;     // its last reflection is over
      sound = true;
      seat.program->compute(n, const_cast<double**>(in), heard);
      for (int k = 0; k < kBuses; ++k)
        for (int i = 0; i < n; ++i) bus[k][i] += heard[k][i];
    }
    quiet_ = sound ? 0 : std::min<long long>(quiet_ + n, 1 << 30);
    if (quiet_ > life_) continue;
    hall_->compute(n, bus, heard);
    for (int side = 0; side < 2; ++side)
      for (int i = 0; i < n; ++i) out[side][at + i] += heard[side][i];
  }
}

}  // namespace vibebrass
