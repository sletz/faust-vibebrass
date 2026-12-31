// Plays a demonstration with the host of the plugin and of the page, as a 32-bit WAV file:
//   render_demo OUT.wav ENSEMBLE [rate=48000] [block=128] [seconds=0: the whole piece] [PARAMETER=VALUE ...]     PARAMETER: its number
// SPDX-License-Identifier: GPL-3.0-only
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#include "BrassHost.h"

using namespace vibebrass;

int main(int argc, char** argv) {
  if (argc < 3) return std::puts("render_demo OUT.wav ENSEMBLE [rate=] [block=] [seconds=] [PARAMETER=VALUE ...]"), 1;
  BrassHost host;
  int rate = 48000, block = 128;
  double seconds = 0.0;
  for (const auto& [k, x] : BrassHost::form(std::atoi(argv[2]))) host.set(k, x);
  for (int a = 3; a < argc; ++a) {
    const std::string s = argv[a], name = s.substr(0, s.find('='));
    const double x = std::atof(s.substr(name.size() + 1).c_str());
    if (name == "rate") rate = static_cast<int>(x);
    else if (name == "block") block = static_cast<int>(x);
    else if (name == "seconds") seconds = x;
    else host.set(std::atoi(name.c_str()), x);
  }
  host.prepare(rate, block);
  host.demo(true);
  std::vector<double> left(static_cast<std::size_t>(block)), right(left);
  std::vector<float> all;
  double after = 0.0;
  while (seconds > 0.0 ? static_cast<double>(all.size()) < 2 * seconds * rate : after < 3.0) {
    host.process(left.data(), right.data(), block);
    for (std::size_t i = 0; i < left.size(); ++i) all.push_back(static_cast<float>(left[i])), all.push_back(static_cast<float>(right[i]));
    if (!host.demo()) after += static_cast<double>(block) / rate;
  }
  double peak = 0.0, sum = 0.0;
  for (const float x : all) peak = std::max(peak, std::abs(static_cast<double>(x))), sum += static_cast<double>(x) * x;
  std::printf("%s: %.1f s, peak %.3f, level %.1f dB, load %.2f, notes refused %d, faults %d\n", host.piece().title, static_cast<double>(all.size()) / 2 / rate, peak,
              10 * std::log10(sum / static_cast<double>(all.size()) + 1e-30), host.band().load(), host.band().refused(), host.band().faults());
  std::ofstream file(argv[1], std::ios::binary);
  const auto put = [&](std::uint32_t x, int bytes) { for (; bytes; --bytes, x >>= 8) file.put(static_cast<char>(x & 255)); };
  const auto size = static_cast<std::uint32_t>(4 * all.size());
  file << "RIFF", put(36 + size, 4), file << "WAVEfmt ", put(16, 4), put(3, 2), put(2, 2), put(static_cast<std::uint32_t>(rate), 4), put(static_cast<std::uint32_t>(8 * rate), 4), put(8, 2), put(32, 2);
  file << "data", put(size, 4);
  file.write(reinterpret_cast<const char*>(all.data()), static_cast<std::streamsize>(size));
  return file ? 0 : 1;
}
