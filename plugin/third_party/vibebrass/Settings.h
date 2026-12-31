// The settings of the plug-in: those of each musician and those of all of them, their ranges, and the MIDI controllers that move them.

#pragma once

#include <array>
#include <atomic>
#include <cmath>

#include "Ensemble.h"
#include "Placement.h"

namespace vibebrass {

constexpr int kChairs = Ensemble::kMost;

/// Saved in the sessions by their number: add at the end of `Whole` only.
enum class Each { Channel, Level, Articulation, Mute, Breath, Vibrato, AutoVibrato, VibratoRate, Brightness, Hand, Count };
enum class Whole { Volume, BendRange, Human, Unison, Variation, Equal, Noise, Layout, Spacing, Hall, RoomLevel, Array, ArrayBack, ArrayHeight, Count };
constexpr int kEach = static_cast<int>(Each::Count), kWhole = static_cast<int>(Whole::Count);
/// Numbers of the parameters of the plug-in: the settings of the first musician, those of the second...
constexpr int kSettings = kChairs * kEach + kWhole;
constexpr int number(int chair, Each x) { return chair * kEach + static_cast<int>(x); }
constexpr int number(Whole x) { return kChairs * kEach + static_cast<int>(x); }

struct Range {
  double low, high, usual;
  bool whole;                                          // a choice in a list, or a switch
};
constexpr double kSilence = -40.0;                     // dB: the lowest level is none at all
inline constexpr Range kEachRange[kEach] = {
    {0, 16, 1, true},                                                                       // Channel; 0: all of them. Usually 1, 2, 3...
    {kSilence, 12, 0, false},                                                               // Level, dB
    {0, kArticulations - 1, 0, true},                                                       // Articulation
    {0, kMutes - 1, 0, true},                                                               // Mute
    {0, 1, kMediumBreath, false}, {0, 1, 0, false}, {0, 1, 0, false}, {0, 1, 0.5, false},   // Breath, Vibrato, AutoVibrato, VibratoRate
    {0, 1, 0.5, false}, {0, 1, 0, false}};                                                  // Brightness, Hand
inline constexpr Range kWholeRange[kWhole] = {
    {-60, 12, 0, false},                                                                    // Volume, dB
    {0, 2, 2, false},                                                                       // BendRange, semitones
    {0, Ensemble::kMostHuman, 1, false},                                                    // Human
    {0, 1, 0, true},                                                                        // Unison: everyone plays what the first musician is given
    {0, 1, 0.5, false},                                                                     // Variation: the round robin
    {0, 1, 0.5, false},                                                                     // Equal: from the pitch of the instruments to equal temperament
    {kSilence, 12, 0, false},                                                               // Noise, dB
    {0, static_cast<double>(static_cast<int>(vibebrass::Layout::Count) - 1), 2, true},      // Layout
    {0.8, 4, 1.3, false},                                                                   // Spacing, m
    {0, static_cast<double>(static_cast<int>(vibebrass::Hall::Count) - 1), 2, true},        // Hall
    {kSilence, 12, 0, false},                                                               // RoomLevel, dB around the balance of the room
    {0, static_cast<double>(static_cast<int>(vibebrass::Array::Count) - 1), 2, true},       // Array
    {-3, 20, 2.8, false}, {0.5, 12, 1.8, false}};                                           // ArrayBack, m behind the conductor; ArrayHeight, m
inline Range rangeOf(int setting) {
  const int each = kChairs * kEach;
  Range r = setting < each ? kEachRange[setting % kEach] : kWholeRange[setting - each];
  if (setting < each && setting % kEach == 0) r.usual = 1 + setting / kEach;
  return r;
}
inline double decibels(double x) { return x <= kSilence ? 0.0 : std::pow(10.0, x / 20.0); }

/// What a controller can move: one of the settings of the musicians who listen to its channel, or a setting of all.
constexpr int kMovable = kEach + kWhole;
constexpr int kNoController = -1;
/// The controller of a setting when none was chosen. 1 is the wheel, 2 the breath, 4 the foot; 74 and 76 as in General MIDI 2.
inline int usualController(int movable) {
  if (movable >= kEach) return kNoController;
  switch (static_cast<Each>(movable)) {
    case Each::Breath: return 2;
    case Each::Vibrato: return 1;
    case Each::Brightness: return 74;
    case Each::VibratoRate: return 76;
    case Each::Hand: return 4;
    case Each::Level: return 7;
    default: return kNoController;
  }
}

/// Read and changed from any thread, without waiting. One controller can move several settings.
class Assignments {
public:
  static constexpr int kUsual = -1, kNobody = -1, kSoundOff = 120, kReset = 121, kNotesOff = 123;

  Assignments() { clear(); }
  /// From 120 on, the controllers are messages for the whole channel.
  static bool valid(int controller) { return controller >= 0 && controller < kSoundOff; }
  int of(int movable) const { return controllers_[static_cast<std::size_t>(movable)].load(); }
  /// The one that moves it now; kNoController: none.
  int moving(int movable) const { return of(movable) == kUsual ? usualController(movable) : of(movable); }
  void assign(int movable, int controller) { controllers_[static_cast<std::size_t>(movable)].store(valid(controller) ? controller : kUsual); }
  void clear() {
    for (auto& x : controllers_) x.store(kUsual);
    learning_.store(kNobody);
  }
  /// The next controller that moves is for this setting.
  void learn(int movable) { learning_.store(movable); }
  void cancel() { learning_.store(kNobody); }
  int learning() const { return learning_.load(); }

  /// Audio thread, for each message that arrives.
  void hear(int status, int first) {
    int who = learning_.load();
    if (who == kNobody || (status & 0xF0) != 0xB0 || !learnable(first)) return;
    if (learning_.compare_exchange_strong(who, kNobody)) controllers_[static_cast<std::size_t>(who)].store(first);
  }

private:
  /// Not those that keyboards send by themselves with others: banks, data entry and the numbers of registered parameters. They can be typed.
  static bool learnable(int controller) {
    return valid(controller) && controller != 0 && controller != 32 && controller != 6 && controller != 38 && !(controller >= 96 && controller <= 101);
  }
  std::array<std::atomic<int>, static_cast<std::size_t>(kMovable)> controllers_;
  std::atomic<int> learning_{kNobody};
};

/// Keys that choose an articulation or a mute, from a C under the lowest note of the instrument or, for a low one, above its highest one. The same as
/// `usual_switches` in python/vibebrass/live/midi.py.
struct Switches {
  int first = 0, count = 0;
  const Instrument* instrument = nullptr;
  Switches() = default;
  explicit Switches(const Instrument& i) : count(kArticulations + static_cast<int>(i.mutes.size())), instrument(&i) {
    constexpr int lowest = 24;                         // C1: lower ones are missing on most keyboards
    first = i.lowest >= count ? (i.lowest - count) / 12 * 12 : 0;
    if (first < lowest) first = (i.highest + 12) / 12 * 12;
  }
  bool has(int note) const { return note >= first && note < first + count; }
  bool chooses(int note, Articulation& x) const { return has(note) && note - first < kArticulations && ((x = static_cast<Articulation>(note - first)), true); }
  bool chooses(int note, Mute& x) const { return has(note) && note - first >= kArticulations && ((x = instrument->mutes[static_cast<std::size_t>(note - first - kArticulations)]), true); }
};

}  // namespace vibebrass
