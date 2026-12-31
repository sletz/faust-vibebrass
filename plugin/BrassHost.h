// What the plugin and the page both play: the band of VibeBrass, the instruments of its chairs, a demonstration and the keys of the window.
//
// Two threads, as in Band.h. "Main": prepare, refresh. "Audio": midi, process. Any thread: the rest.
// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "Band.h"
#include "Instruments.h"

namespace vibebrass {

/// Numbers of the parameters: the settings of the band (Settings.h), then the instrument of each chair, 0 for nobody. Add at the end only.
constexpr int kInstrumentOf = kSettings;
constexpr int kParameters = kSettings + kChairs;

struct Parameter {
  std::string name;                                    // "2 Breath": of the second musician
  const char* unit;                                    // "%": the value goes from 0 to 1 in the engine
  double low, high, step, usual;                       // in the units of the engine
  std::vector<std::string> choices;                    // not empty: a list
};
const Parameter& parameter(int number);

class BrassHost {
public:
  BrassHost();

  // --- main
  /// Before the first block, and when the rate or the longest block changes: no block may be running.
  void prepare(double rate, int longest);
  /// Brings the musicians and the room to what the parameters ask for. Call it now and then, and before an offline render.
  void refresh();
  int latency() const { return band_.latency(); }
  Cast cast() const { return band_.cast(); }

  // --- any thread
  void set(int parameter, double value);
  double get(int parameter) const { return parameter < kSettings ? band_.get(parameter) : chosen_[static_cast<std::size_t>(parameter - kInstrumentOf)].load(); }
  /// Whether MIDI or the demonstration moved this parameter since the last call.
  bool moved(int parameter);
  /// The parameters that sit down an ensemble of `offered()`: instruments, channels, places and room. What each musician does with the sound stays.
  static std::vector<std::pair<int, double>> form(int ensemble);
  /// The one that is seated, by its instruments and channels; -1: another.
  int ensemble() const;
  /// A key pressed on the window, for this musician and those who share the channel.
  void key(int chair, int note, bool down);
  void stop();
  void demo(bool on) { demo_.store(on); }
  bool demo() const { return demo_.load(); }
  /// What the demonstration plays now.
  const Piece& piece() const;
  Band& band() { return band_; }
  const Band& band() const { return band_; }

  // --- audio
  void midi(int offset, int status, int first, int second) { band_.midi(offset, status, first, second); }
  void process(double* left, double* right, int frames);

private:
  int channel(int chair) const { return std::max(1, static_cast<int>(band_.get(chair, Each::Channel))) - 1; }
  void play(int frames);

  Band band_;
  std::mutex main_;
  double rate_ = 48000.0;
  std::array<std::atomic<double>, static_cast<std::size_t>(kChairs)> chosen_{};
  std::array<int, static_cast<std::size_t>(kChairs)> seated_{};       // main
  std::array<std::atomic<bool>, static_cast<std::size_t>(kSettings)> moved_{};
  std::atomic<std::uint64_t> keys_[kChairs][2]{};
  std::uint64_t applied_[kChairs][2]{};                              // audio
  std::atomic<bool> demo_{false};
  std::vector<int> octaves_;                                         // of each instrument, in semitones, for the first piece; then as `offered()`: instruments and channels
  std::vector<std::vector<std::pair<int, int>>> ensembles_;
  bool playing_ = false;                                             // audio, all below
  const Piece* piece_ = nullptr;
  double time_ = 0.0;
  int next_ = 0;
  struct Part {
    int voice, up;                                                   // of the piece, -1: none; semitones
  } parts_[kChairs]{};
};

}  // namespace vibebrass
