// The sound of one player, lips to bell: the original Kernel and `brass` of dsp/vibebrass.lib, with the same controls and without breath noise.
//
//     compare_kernel INSTRUMENT.vbinst
//
// Several notes over the range, from pp to ff, some slurred to the next with a valve that moves, some with a buzz of the lips, with each mute and
// between the places of the plunger. Prints the largest difference of each case, relative to the largest sample of the original.

#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>

#include "Denormals.h"
#include "Instrument.h"
#include "Kernel.h"
#include "kernel_dsp.h"

using namespace vibebrass;

constexpr int kLate = 3;

struct Zones : public UI {
  std::map<std::string, FAUSTFLOAT*> at;
  void openTabBox(const char*) override {}
  void openHorizontalBox(const char*) override {}
  void openVerticalBox(const char*) override {}
  void closeBox() override {}
  void add(const char* n, FAUSTFLOAT* z) { at[n] = z; }
  void addButton(const char* n, FAUSTFLOAT* z) override { add(n, z); }
  void addCheckButton(const char* n, FAUSTFLOAT* z) override { add(n, z); }
  void addVerticalSlider(const char* n, FAUSTFLOAT* z, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT) override { add(n, z); }
  void addHorizontalSlider(const char* n, FAUSTFLOAT* z, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT) override { add(n, z); }
  void addNumEntry(const char* n, FAUSTFLOAT* z, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT) override { add(n, z); }
  void addHorizontalBargraph(const char*, FAUSTFLOAT*, FAUSTFLOAT, FAUSTFLOAT) override {}
  void addVerticalBargraph(const char*, FAUSTFLOAT*, FAUSTFLOAT, FAUSTFLOAT) override {}
  void addSoundfile(const char*, const char*, Soundfile**) override {}
};

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  const NoDenormals fast;
  const auto file = std::make_shared<InstrumentFile>();
  if (!file->load(argv[1])) return std::printf("%s\n", file->error().c_str()), 2;
  const Instrument it(file);
  kernel_dsp faust;
  faust.init(static_cast<int>(kEngineRate));
  Zones zones;
  faust.buildUserInterface(&zones);
  double worst = 0, tOne = 0, tTwo = 0;
  long long samples = 0;
  const int hops = static_cast<int>(0.6 * kHopRate);
  for (const Mute mute : it.mutes)
    for (int kind = 0; kind < 3; ++kind)
      for (int note = it.lowest; note <= it.highest; note += kind ? 7 : 3) {
        const int a = it.row(note, mute), b = kind ? it.row(note + 2, mute) : a;
        if (a < 0 || b < 0) continue;
        const double layer = (note * 5 + kind) % 9 / 2.0;
        const double place = mute == Mute::Plunger ? 0.5 * (note % 8) : 0.0;
        const auto x = it.target(a, layer, 0, place, false, 0, 0, 0.5), y = it.target(b, layer, 0, place, false, 0, 0, 0.5);
        const int route[2] = {it.route(a), it.route(b)};
        Kernel original(it.air);
        faust.instanceConstants(static_cast<int>(kEngineRate)), faust.instanceClear();      // the first one for the table of the wave at the bell
        double top = 0, apart = 0;
        double last[kRows] = {}, before[kLate] = {};
        std::vector<double> out(kLargest * kHop), rows(kRows * kLargest * kHop), mine(kLargest * kHop);
        for (int h = 0; h < hops; h += kLargest) {
          Controls c;
          for (int k = 0; k <= kLargest; ++k) {
            const double t = (h + k) / kHopRate, rise = std::min(t / 0.02, 1.0), way = within((t - 0.3) / 0.02, 0, 1);
            const auto mix = [&](double p, double q) { return p + way * (q - p); };
            double v[kRows];
            v[kMouth] = rise * mix(x.pressure, y.pressure), v[kLipFrequency] = mix(x.frequency, y.frequency), v[kLipOpening] = mix(x.opening, y.opening);
            v[kLipMass] = mix(x.mass, y.mass), v[kLipQuality] = it.lips.quality, v[kDelayA] = x.delay, v[kDelayB] = y.delay, v[kFade] = kind ? way : 0;
            v[kBreathNoise] = 0, v[kPlaceA] = place, v[kPlaceB] = kind == 2 && place > 0 ? within(place + way, 0, 4) : place;
            v[kBuzz] = kind == 2 ? 0.8 * smooth(1 - std::abs(t - 0.32) / 0.02) : 0, v[kBuzzFrequency] = y.frequency, v[kBuzzLead] = 0.1 * way;
            for (int j = 0; j < kRows; ++j) c.x[j][k] = k ? v[j] : h ? last[j] : v[j];
            if (k == kLargest) std::memcpy(last, v, sizeof last);
          }
          *zones.at.at("routeA") = route[0], *zones.at.at("routeB") = route[1];
          FAUSTFLOAT* in[kRows];
          for (int j = 0; j < kRows; ++j) {
            in[j] = rows.data() + j * kLargest * kHop;
            const double unit = j == kDelayA || j == kDelayB ? 1 / 4096.0 : j == kPlaceA || j == kPlaceB ? 1 / 8.0 : 1;
            for (int k = 0; k < kLargest; ++k)
              for (int i = 0; i < kHop; ++i) in[j][k * kHop + i] = unit * (c.x[j][k] + i * ((c.x[j][k + 1] - c.x[j][k]) / kHop));
          }
          const auto t0 = std::chrono::steady_clock::now();
          original.process(out.data(), c, route, kLargest);
          const auto t1 = std::chrono::steady_clock::now();
          FAUSTFLOAT* outs[] = {mine.data()};
          faust.compute(kLargest * kHop, in, outs);
          const auto t2 = std::chrono::steady_clock::now();
          tOne += std::chrono::duration<double>(t1 - t0).count(), tTwo += std::chrono::duration<double>(t2 - t1).count();
          samples += kLargest * kHop;
          // The Faust program computes the bell for four samples at once, and gives them three samples late.
          for (int i = 0; i < kLargest * kHop; ++i) {
            const double x = i < kLate ? before[i] : out[i - kLate];
            top = std::max(top, std::abs(x)), apart = std::max(apart, std::abs(x - mine[i]));
          }
          std::copy(out.end() - kLate, out.end(), before);
        }
        const double error = top > 0 ? apart / top : 1;
        worst = std::max(worst, error);
        if (std::getenv("VERBOSE") || error > 1e-3 || !(error == error)) std::printf("%s key %d %s layer %.1f: %.2e of %.3g Pa\n", nameOf(mute), note, kind == 0 ? "held" : kind == 1 ? "slurred" : "slurred with a buzz", layer, error, top);
      }
  const double s = samples / kEngineRate;
  std::printf("%s: largest difference %.2e; share of a core: %.4f, original %.4f\n", it.name.c_str(), worst, tTwo / s, tOne / s);
  return !(worst < 1e-3);
}
