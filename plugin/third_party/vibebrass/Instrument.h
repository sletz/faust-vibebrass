// What an exported file says of an instrument, ready for any number of players. Read only once made.
//
//     auto instrument = std::make_shared<const Instrument>(file);      // on a thread that may wait; throws if the file cannot be played
//
// Port of what python/vibebrass/model/instrument.py and calibration/notes.py answer while a note is played. The curves of the scoops, rips, falls
// and doits (`_bend` and `_way_out` of performance/player.py) are computed here too, once for each note.
//
// Modified for Faust VibeBrass: the air column is in the Faust program of the instrument (dsp/<id>.lib) and no longer in the file.

#pragma once

#include <array>
#include <memory>
#include <string>
#include <vector>

#include "FaustBrass.h"
#include "InstrumentFile.h"

namespace vibebrass {

/// Saved in the sessions by their number: add at the end only.
enum class Articulation { Normal, Tenuto, Accent, Staccato, Staccatissimo, Flutter, Scoop, Rip, Fall, Doit, Count };
/// What the bell can hold. The same numbers as `notes/mute` in the file, and the hand of a horn.
enum class Mute { Open, Straight, Cup, Harmon, Plunger, Stopped, Count };
enum class Kind { Valved, Slide, Horn, Tuba };
constexpr int kArticulations = static_cast<int>(Articulation::Count), kMutes = static_cast<int>(Mute::Count);
constexpr int kLayers = 5;                             // pp, p, mf, f, ff

const char* nameOf(Articulation x);
const char* nameOf(Mute x);

constexpr double kShortest = 24.0, kLongest = kLine - 24.0;      // samples, of the way back while a note bends

/// A pitch that leaves a note or comes to it, one value for each hop.
struct Curve {
  std::vector<float> bend;                             // semitones, of the lips
  std::vector<float> tubes[2];                         // samples that the tube gains: two lengths, which take turns
  std::vector<float> other;                            // share of the second one
  std::vector<float> lost, buzz;                       // dynamics; share of the buzz of the lips
  bool turns = false;                                  // the second one is heard at some time
  int size() const { return static_cast<int>(bend.size()); }
};
enum class Bending { Scoop, Rip, Fall, Doit, Count };
constexpr double kBendings[] = {-2.0, -9.0, -7.0, 5.0};          // semitones

struct Lips {
  double soft, loud, mass, tension, quality, width, slope, roundness;
  struct Setting {
    double frequency, opening, mass;
  };
  /// lift: added to the share of the note at which the lips resonate.
  Setting at(double f, double pressure, double layer, double lift = 0.0) const;
};

class Instrument {
public:
  explicit Instrument(std::shared_ptr<const InstrumentFile> file);

  std::string id, name;
  Kind kind = Kind::Valved;
  int lowest = 0, highest = 0;
  double loudest = 104.0;                              // dB at 1 m
  double breathNoise = 0.0, valveNoise = 0.0, slideNoise = 0.0;
  double unaided = 0.7;                                // share of the rise that is left once the tongue and the lips help
  Lips lips{};
  std::vector<Mute> mutes;                             // in the order of the switches: open, the mutes, stopped

  bool has(Mute x) const;
  /// Radius of what the sound comes out of, m.
  double radius(Mute x) const { return radius_[x == Mute::Stopped ? 0 : static_cast<std::size_t>(x)]; }

  // --- the ways to play a note, by their row in the file
  /// -1: the instrument does not have this note, or it does not speak with this mute. With a plunger, that of the closed one.
  int row(int note, Mute mute) const;
  /// Samples of the way back in the tube without a valve.
  double restDelay() const { return delay_[0]; }
  int note(int row) const { return ways_[static_cast<std::size_t>(row)].note; }
  int harmonic(int row) const { return ways_[static_cast<std::size_t>(row)].harmonic; }
  int route(int row) const { return ways_[static_cast<std::size_t>(row)].route; }
  bool stopped(int route) const { return kind == Kind::Horn && route >= 2 * side_ && route < 3 * side_; }
  unsigned pressed(int route) const { return pressed_[static_cast<std::size_t>(route) % pressed_.size()]; }
  double slideLength() const { return slideLength_; }  // m of tube
  double slide(int row) const { return ways_[static_cast<std::size_t>(row)].slide; }
  /// equal: from the natural pitch of the instrument, 0, to equal temperament, 1.
  double frequency(int row, double equal = 0.0) const;
  double rise(int row) const { return ways_[static_cast<std::size_t>(row)].rise; }       // s, at mf
  const Curve& curve(int row, Bending x) const { return curves_[static_cast<std::size_t>(ways_[static_cast<std::size_t>(row)].bare)][static_cast<std::size_t>(x)]; }

  /// Values of the kernel for a way of playing, port of `Player._targets`. place: of the plunger, from 0 to 4. bends: whether the curve moves
  /// the note in this block; bend: semitones; tube: samples. beyond: cents by which the lips are off the tube.
  struct Target {
    double pressure, frequency, opening, mass, delay;
  };
  Target target(int row, double layer, double cents, double place, bool bends, double bend, double tube, double equal, double beyond = 0.0) const;
  int places() const { return static_cast<int>(openings_); }       // of the plunger

private:
  struct Way {
    int note, harmonic, route, bare;
    double natural, equal, lift, rise, slide, beyond;
    double logPressure[kLayers], trim[kLayers];
    bool speaks;
  };
  Target plain(const Way& way, double layer, double cents, bool bends, double bend, double tube, double equal, double beyond = 0.0) const;
  void prepareCurves();
  struct Out;
  Out wayOut(int row, const std::vector<double>& bend) const;
  Curve bendingOf(int row, Bending x) const;

  std::vector<Way> ways_;
  std::array<std::array<int, 128>, static_cast<std::size_t>(kMutes)> rows_{};
  int bare_ = 0, mutable_ = 0, side_ = 7;
  std::size_t openings_ = 0;
  std::vector<double> delay_;                          // samples of the way back, by route
  std::vector<double> routes_;                         // m added, without a mute
  double slideLength_ = 0.0;
  std::vector<unsigned> pressed_;
  std::array<double, 5> radius_{};
  std::vector<std::array<Curve, static_cast<std::size_t>(Bending::Count)>> curves_;
};

inline double smooth(double x) {
  x = x < 0.0 ? 0.0 : x > 1.0 ? 1.0 : x;
  return x * x * (3 - 2 * x);
}
inline double within(double x, double low, double high) { return x < low ? low : x > high ? high : x; }

}  // namespace vibebrass
