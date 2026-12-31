// The hall around the instruments, and the microphones that hear them, computed by two Faust programs made with `room` of dsp/vibebrass.lib: one for
// each seat (dsp/seat.dsp), and one for what they share (dsp/hall.dsp). What stands in for the Room of VibeBrass.
//
// Derived from cpp/engine/Room.h of VibeBrass. SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <array>
#include <memory>
#include <vector>

#include "Numeric.h"

class dsp;

namespace vibebrass {

/// m: x from left to right as heard by a listener who faces the stage, y from the stage wall to the back wall, z up. From a corner on the floor.
using Point = std::array<double, 3>;

/// Where a bell is, and the way that it points, of length 1.
struct Source {
  Point position{}, axis{};
};

/// The usual stereo arrays, in the order of the menu.
enum class Array { AB, XY, ORTF, NOS, Blumlein, DeccaTree, MidSide, Count };

/// Rooms in the order of the menu. Saved in the sessions by their number: add at the end only.
enum class Hall { None, SmallRoom, ChamberHall, ConcertHall, Church, Count };

/// The Faust programs. Written with them by the Makefile.
std::unique_ptr<::dsp> makeSeat();
std::unique_ptr<::dsp> makeHall();

class FaustRoom {
public:
  /// To be made where one may wait. size: of the hall, m; centre: of the array; bells: one for each musician.
  FaustRoom(Hall hall, const Point& size, Array array, const Point& centre, double back, double height, const std::vector<Source>& bells);
  ~FaustRoom();
  /// Adds n samples to both outputs. sources: pressures at 1 m, two for each musician, ahead of the bell and behind it. wet: gain of the reflections
  /// and of the reverberation, 1 for the balance of the room.
  void process(const double* const* sources, double* const* out, int n, double wet);
  /// A sound of 2 Pa at 1 m from all the places has the same loudness in all the halls: the programs see to it.

private:
  static constexpr int kChunk = 512, kBuses = 17;
  struct Seat {
    std::unique_ptr<::dsp> program;
    long long quiet = 0;                               // samples without a sound
  };
  std::vector<Seat> seats_;
  std::unique_ptr<::dsp> hall_;
  double* level_ = nullptr;
  long long quiet_ = 0, life_ = 0;
  Table buses_, heard_;
};

}  // namespace vibebrass
