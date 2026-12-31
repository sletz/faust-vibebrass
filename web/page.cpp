// The host of the plugin (plugin/BrassHost.h) for the page: one WebAssembly module with the five instruments and the halls, 128 samples at a time.
// SPDX-License-Identifier: GPL-3.0-only

#include <emscripten.h>

#include <cstdio>
#include <memory>
#include <string>

#include "BrassHost.h"

using namespace vibebrass;

namespace {
constexpr int kBlock = 128;
std::unique_ptr<BrassHost> host;
double left[kBlock], right[kBlock];
float out[2 * kBlock];

std::string quoted(const std::string& x) { return "\"" + x + "\""; }
std::string list(const std::vector<std::string>& names) {
  std::string s = "[";
  for (const auto& n : names) s += (s.size() > 1 ? "," : "") + quoted(n);
  return s + "]";
}
std::string number(double x) {
  char text[32];
  std::snprintf(text, sizeof text, "%.6g", x);
  return text;
}
}  // namespace

extern "C" {

EMSCRIPTEN_KEEPALIVE void vb_start(double rate) {
  if (!host) host = std::make_unique<BrassHost>();
  host->prepare(rate, kBlock);
}
EMSCRIPTEN_KEEPALIVE void vb_set(int parameter, double value) { host->set(parameter, value); }
EMSCRIPTEN_KEEPALIVE double vb_get(int parameter) { return host->get(parameter); }
/// The musicians and the hall as the parameters ask for: after a change of an instrument or of the hall.
EMSCRIPTEN_KEEPALIVE void vb_refresh() { host->refresh(); }
EMSCRIPTEN_KEEPALIVE int vb_moved(int parameter) { return host->moved(parameter); }
/// Sits an ensemble of the list down.
EMSCRIPTEN_KEEPALIVE void vb_form(int ensemble) {
  for (const auto& [k, x] : BrassHost::form(ensemble)) host->set(k, x);
  host->refresh();
}
EMSCRIPTEN_KEEPALIVE int vb_ensemble() { return host->ensemble(); }
EMSCRIPTEN_KEEPALIVE void vb_midi(int status, int first, int second) { host->midi(0, status, first, second); }
EMSCRIPTEN_KEEPALIVE void vb_key(int chair, int note, int down) { host->key(chair, note, down != 0); }
EMSCRIPTEN_KEEPALIVE void vb_demo(int on) { host->demo(on != 0); }
EMSCRIPTEN_KEEPALIVE int vb_playing() { return host->demo(); }
EMSCRIPTEN_KEEPALIVE void vb_stop() { host->stop(); }
/// The note of a musician, -1: none.
EMSCRIPTEN_KEEPALIVE int vb_note(int chair) { return host->band().playing(chair); }
EMSCRIPTEN_KEEPALIVE int vb_refused() { return host->band().refused(); }
/// The controllers: the next one that moves is for this setting; -1 cancels, -2 gives the usual ones back to all.
EMSCRIPTEN_KEEPALIVE void vb_learn(int movable) {
  auto& midi = host->band().assignments();
  if (movable >= 0) midi.learn(movable);
  else if (movable == -1) midi.cancel();
  else midi.clear();
}
EMSCRIPTEN_KEEPALIVE int vb_learning() { return host->band().assignments().learning(); }

/// 128 samples of the left channel, then 128 of the right one.
EMSCRIPTEN_KEEPALIVE const float* vb_process() {
  host->process(left, right, kBlock);
  for (int i = 0; i < kBlock; ++i) out[i] = static_cast<float>(left[i]), out[kBlock + i] = static_cast<float>(right[i]);
  return out;
}

/// What the page has to know before it starts the sound, as JSON: parameters, instruments, ensembles, halls, and the seats of each layout.
EMSCRIPTEN_KEEPALIVE const char* vb_describe() {
  static std::string s;
  if (!host) host = std::make_unique<BrassHost>();
  s = "{\"each\":" + std::to_string(kEach) + ",\"chairs\":" + std::to_string(kChairs) + ",\"whole\":" + std::to_string(kWhole) + ",\"parameters\":[";
  for (int k = 0; k < kParameters; ++k) {
    const Parameter& p = parameter(k);
    s += (k ? ",\n[" : "\n[") + quoted(p.name) + "," + quoted(p.unit) + "," + number(p.low) + "," + number(p.high) + "," + number(p.step) + "," + number(p.usual);
    // The choices are the same for all the musicians
    if (!p.choices.empty() && (k < kEach || k >= kChairs * kEach) && k <= kInstrumentOf) s += "," + list(p.choices);
    s += "]";
  }
  s += "],\n\"instruments\":[";
  for (int i = 0; i < static_cast<int>(embedded().size()); ++i) {
    const auto x = instrument(i);
    const Switches keys(*x);
    std::string mutes;
    for (int m = 0; m < kMutes; ++m)
      if (x->has(static_cast<Mute>(m))) mutes += (mutes.empty() ? "" : ",") + std::to_string(m);
    s += (i ? ",\n{" : "\n{") + std::string("\"id\":") + quoted(embedded()[static_cast<std::size_t>(i)].id) + ",\"name\":" + quoted(x->name) + ",\"low\":" + std::to_string(x->lowest) + ",\"high\":" +
         std::to_string(x->highest) + ",\"mutes\":[" + mutes + "],\"first\":" + std::to_string(keys.first) + ",\"count\":" + std::to_string(keys.count) + "}";
  }
  s += "],\n\"ensembles\":[";
  for (std::size_t e = 0; e < offered().size(); ++e) {
    s += (e ? ",\n[" : "\n[") + quoted(offered()[e].name) + "," + quoted(pieces()[e].title) + ",[";
    bool first = true;
    for (const auto& [k, x] : BrassHost::form(static_cast<int>(e))) s += std::string(first ? "" : ",") + "[" + std::to_string(k) + "," + number(x) + "]", first = false;
    s += "]]";
  }
  s += "],\n\"halls\":[null";
  for (int h = 1; h < static_cast<int>(Hall::Count); ++h) {
    const HallShape& x = hall(static_cast<Hall>(h));
    s += ",[" + number(x.size[0]) + "," + number(x.size[1]) + "," + number(x.size[2]) + "," + number(x.conductor[0]) + "," + number(x.conductor[1]) + "]";
  }
  s += "]}\n";
  return s.c_str();
}
/// The seats of so many musicians, as they stand: x, y (m, around the conductor) and yaw of each.
EMSCRIPTEN_KEEPALIVE const float* vb_seats(int layout, double spacing, int players) {
  static float places[3 * kChairs];
  const auto all = seats(static_cast<Layout>(layout), spacing, players);
  for (std::size_t k = 0; k < all.size(); ++k)
    places[3 * k] = static_cast<float>(all[k].x), places[3 * k + 1] = static_cast<float>(all[k].y), places[3 * k + 2] = static_cast<float>(all[k].yaw);
  return places;
}
}
