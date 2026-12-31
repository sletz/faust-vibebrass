// A program of Faust, played offline, for tests/compare_players.py: the program is the class PROGRAM of the header HEADER.
//
//     render messages.txt sound.f64 seconds
//
// One message per line: the sample, the control ("group/label", or "label"), and its value.
//
// SPDX-License-Identifier: GPL-3.0-only

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "Zones.h"
#include HEADER

int main(int count, char** a) {
  if (count != 4) return 2;
  static PROGRAM program;
  program.init(96000);
  vibebrass::Zones zones;
  program.buildUserInterface(&zones);
  const long long size = static_cast<long long>(std::atof(a[3]) * 96000);
  std::vector<double> sound(static_cast<std::size_t>(size));
  std::ifstream in(a[1]);
  long long now = 0;
  const auto run = [&](long long to) {
    while (now < to) {
      const int n = static_cast<int>(std::min<long long>(512, to - now));
      double* out[] = {sound.data() + now};
      program.compute(n, nullptr, out);
      now += n;
    }
  };
  for (std::string line; std::getline(in, line);) {
    std::istringstream words(line);
    long long at;
    std::string name;
    double x;
    if (!(words >> at >> name >> x)) continue;
    run(std::min(at, size));
    *zones.find(name) = x;
  }
  run(size);
  std::ofstream(a[2], std::ios::binary).write(reinterpret_cast<const char*>(sound.data()), static_cast<std::streamsize>(sound.size() * sizeof(double)));
}
