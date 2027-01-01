// An impulse from a musician alone in a hall, by `soloist` of vibebrass.lib (tests/soloist.dsp), for tests/compare_room.py.
//
//     soloist OUT SECONDS hall array back height KIND
//
// The arguments and the output are those of tests/room.cpp, for one player who stands in the usual place.
//
// SPDX-License-Identifier: GPL-3.0-only

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "Zones.h"
#include "soloist.h"

int main(int count, char** a) {
  if (count != 8) return 2;
  constexpr double kPlaces[4][2] = {{2.5, 2.4}, {6.15, 6.87}, {9.55, 14.67}, {7.0, 10.5}};                       // m: of the conductor in each hall
  constexpr double kBells[4][3] = {{0, -10, 1.45}, {0, -5, 1.4}, {-150, -10, 0.9}, {0, 75, 1.4}};               // degrees, degrees, m: as plugin/.../Placement.cpp
  static soloist program;
  program.init(96000);
  vibebrass::Zones z;
  program.buildUserInterface(&z);
  const int hall = std::atoi(a[3]) - 1, kind = std::atoi(a[7]);
  const double yaw = kBells[kind][0] * M_PI / 180, tilt = kBells[kind][1] * M_PI / 180;
  *z.find("hall") = hall, *z.find("array") = std::atoi(a[4]), *z.find("back") = std::atof(a[5]), *z.find("height") = std::atof(a[6]), *z.find("kind") = kind;
  *z.find("x") = kPlaces[hall][0], *z.find("y") = kPlaces[hall][1] - 1.5, *z.find("z") = kBells[kind][2];
  *z.find("sideways") = std::sin(yaw) * std::cos(tilt), *z.find("onward") = std::cos(yaw) * std::cos(tilt), *z.find("upward") = std::sin(tilt);
  static double left[512], right[512];
  double* out[] = {left, right};
  std::FILE* f = std::fopen(a[1], "wb");
  if (!f) return 1;
  for (int b = 0; b < 4 + static_cast<int>(std::atof(a[2]) * 96000 / 512); ++b) {
    program.compute(512, nullptr, out);
    if (b < 4) continue;                               // the program prepares the hall
    for (int i = 0; i < 512; ++i) std::fwrite(left + i, sizeof(double), 1, f), std::fwrite(right + i, sizeof(double), 1, f);
  }
  return std::fclose(f);
}
