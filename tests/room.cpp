// The hall alone, for tests/compare_room.py: compiled with the Placement of VibeBrass (-DORIGINAL), and with that of the port.
//
//     room OUT SECONDS hall array back height layout spacing player WHICH KIND [KIND ...]
//
// An impulse of 1 Pa from one of the players, or from all with -1. WHICH: 0 ahead of the bell, 1 behind it, 2 both. OUT: raw doubles, left then right
// for each sample at 96 kHz. Prints the seconds of the processor.
//
// SPDX-License-Identifier: GPL-3.0-only

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <vector>

#include "Placement.h"

namespace vb = vibebrass;

int main(int count, char** a) {
  if (count < 12) return 2;
  constexpr int kBlock = 512;
  vb::Scene scene;
  scene.hall = static_cast<vb::Hall>(std::atoi(a[3])), scene.array = static_cast<vb::Array>(std::atoi(a[4]));
  scene.back = std::atof(a[5]), scene.height = std::atof(a[6]);
  scene.layout = static_cast<vb::Layout>(std::atoi(a[7])), scene.spacing = std::atof(a[8]);
  const int player = std::atoi(a[9]), which = std::atoi(a[10]);
  std::vector<vb::Kind> kinds;
  for (int k = 11; k < count; ++k) kinds.push_back(static_cast<vb::Kind>(std::atoi(a[k])));
#ifdef ORIGINAL
  vb::Placement place(kinds, 96000.0, kBlock);
#else
  vb::Placement place(kinds, kBlock);
#endif
  place.set(scene, true);
  std::vector<std::vector<double>> rows(2 * kinds.size(), std::vector<double>(kBlock, 0.0));
  std::vector<const double*> from;
  for (const auto& r : rows) from.push_back(r.data());
  std::vector<double> left(kBlock), right(kBlock), both;
#ifdef ORIGINAL
  // The programs run for 2048 samples while they get ready: the lines of the network, which turn slowly, are to be at the same place
  for (int b = 0; b < 2048 / kBlock; ++b) place.process(from.data(), left.data(), right.data(), kBlock, 1.0);
#endif
  for (int k = 0; k < static_cast<int>(kinds.size()); ++k)
    for (int side = 0; side < 2; ++side)
      if ((player < 0 || player == k) && (which == 2 || which == side)) rows[static_cast<std::size_t>(2 * k + side)][0] = 1.0;
  const int blocks = static_cast<int>(std::atof(a[2]) * 96000 / kBlock);
  const std::clock_t start = std::clock();
  for (int b = 0; b < blocks; ++b) {
    place.process(from.data(), left.data(), right.data(), kBlock, 1.0);
    for (std::size_t i = 0; i < kBlock; ++i) both.push_back(left[i]), both.push_back(right[i]);
    if (b == 0)
      for (auto& r : rows) r[0] = 0.0;
  }
  std::printf("%.3f\n", static_cast<double>(std::clock() - start) / CLOCKS_PER_SEC);
  std::ofstream(a[1], std::ios::binary).write(reinterpret_cast<const char*>(both.data()), static_cast<std::streamsize>(both.size() * sizeof(double)));
}
