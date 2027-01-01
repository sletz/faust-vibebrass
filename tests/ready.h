// For tests/compare_band.py: the lines of the reverberation turn slowly, and those of the port have turned for 2048 samples while its programs got ready.
// tests/parity.mk gives this to the Placement of VibeBrass, so that both bands play in the same hall. tests/room.cpp does the same.
//
// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <vector>

#include "Room.h"

inline void ready(vibebrass::Room& room, int sources) {
  const std::vector<double> rest(512);
  std::vector<double> left(512), right(512);
  const std::vector<const double*> from(static_cast<std::size_t>(sources), rest.data());
  double* out[2] = {left.data(), right.data()};
  for (int b = 0; b < 4; ++b) room.process(from.data(), out, 512);
}
