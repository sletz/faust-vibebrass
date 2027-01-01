// One player, note by note as the keys go down. Port of python/vibebrass/live/player.py: the same rules, numbers and order, so that a performance
// without small variations is that of Python.
//
// It does not know what comes next. So a note lasts at least the time to speak, a staccato has a fixed length, a release begins when the key goes up,
// and a fall or a doit then takes its time. Two keys that overlap are slurred. The last key wins; the one before comes back if it is still down.
//
// Modified for Faust VibeBrass: the sound comes from a Faust program (FaustBrass), which also has the brightness, the noises of the valves and of the
// slide, and the sound behind the bell.

#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "FaustBrass.h"
#include "Instrument.h"

namespace vibebrass {

enum class Control { Breath, Vibrato, AutoVibrato, VibratoRate, Brightness, Hand, Bend, Count };
constexpr int kControls = static_cast<int>(Control::Count);
constexpr double kMediumBreath = 0.6;                  // until its controller moves: mf
/// Where each control is before it is moved. Bend is in semitones, the others go from 0 to 1.
constexpr double kUsual[kControls] = {kMediumBreath, 0.0, 0.0, 0.5, 0.5, 0.0, 0.0};

/// What makes a musician differ from the others of an ensemble.
struct Person {
  double tuning = 0.0;                                 // cents
  double loudness = 0.0;                               // dynamics
  double brightness = 0.0;                             // -1 to 1, added to the control
  double vibratoRate = 1.0, vibratoDepth = 1.0;        // factors
  double phase = 0.0;                                  // turns, of the vibrato
};

/// The small variations of a player, which come back after a while. The same tables for all, read from different places.
class Life {
public:
  static constexpr int kSize = 40 * static_cast<int>(kHopRate);
  static const Life& usual();
  static const Life& none();                           // to compare with Python
  std::vector<float> waver, gusts, pace, strength, beat;         // cents; factor on the breath; on the rate of the vibrato; of a flutter tongue

  bool plain = false;                                  // `none`: no variation at all

private:
  explicit Life(bool plain);
};

/// Quick and small: noise from -1 to 1, or bell-shaped of variance 1.
class Dice {
public:
  explicit Dice(std::uint64_t seed) : x_(seed * 0x9E3779B97F4A7C15ull + 0x2545F4914F6CDD1Dull) { for (int k = 0; k < 4; ++k) next(); }
  double flat() { return static_cast<double>(static_cast<std::int64_t>(next())) * 1.0842021724855044e-19; }
  double bell() {
    double sum = 0.0;
    for (int k = 0; k < 6; ++k) sum += flat();
    return sum * 0.7071067811865476;
  }

private:
  std::uint64_t next() {
    x_ ^= x_ << 13, x_ ^= x_ >> 7, x_ ^= x_ << 17;
    return x_;
  }
  std::uint64_t x_;
};

class Performer {
public:
  /// To be made where one may wait. seed: of its noises and of where it begins in the tables of `life`.
  explicit Performer(std::shared_ptr<const Instrument> instrument, int seed = 1, const Life& life = Life::usual());

  // --- messages, which take effect at once
  /// False: the instrument does not have this note, or not with this mute.
  bool noteOn(int note, int velocity);
  void noteOff(int note);
  void control(Control what, double value) { want_[static_cast<int>(what)] = value; }
  double control(Control what) const { return want_[static_cast<int>(what)]; }
  void articulate(Articulation x) { articulation_ = x; }
  void mute(Mute x) { mute_ = x; }
  void panic();
  /// Everything at rest, at once. The controls stay where they are.
  void reset();
  /// From the natural pitch of the instrument, 0, to equal temperament, 1. Heard at the next note for the buzz of the lips, at once for the rest.
  void setEqual(double x) { equal_ = x; }
  void setPerson(const Person& x) { person_ = x; }
  /// Factors on the noise of the breath, and on those of the valves and of the slide.
  void setNoises(double breath, double moves) { breathNoise_ = breath, moveNoise_ = moves; }

  /// Round robin: how much each attack differs from the last one, 0 (the default) to 1.
  void setVariation(double share) { variation_ = share; }

  /// Pressure at 1 m, Pa, for whole hops at the rate of the engine, ahead of the bell and behind it. The outputs are replaced.
  void run(double* ahead, int hops, double* behind = nullptr);
  bool sounding() const { return sounds_ || asked_; }
  /// Nothing is computed: it has been silent for long.
  bool asleep() const;
  /// The mute that sounds now.
  Mute heardMute() const { return held_ >= 0 ? heldNote_.mute : mute_; }
  /// The note that is played, -1: none.
  int playing() const { return sounds_ && !sound_.stopping ? sound_.note.pitch : -1; }
  const Instrument& instrument() const { return *instrument_; }

private:
  struct Note {
    int pitch = 0;
    double layer = 2.0;
    Articulation articulation = Articulation::Normal;
    Mute mute = Mute::Open;
    bool approaches() const { return articulation == Articulation::Scoop || articulation == Articulation::Rip; }
    bool leaves() const { return articulation == Articulation::Fall || articulation == Articulation::Doit; }
  };
  struct Wanted {
    Note note;
    int row = 0;
    bool slurred = false, released = false;
    long long at = 0;                                  // hop
  };
  struct Sound {
    Note note;
    int row = 0;
    long long start = 0;                               // hop
    bool slurred = false, stopping = false;
    double frequency = 0, buzz = 0, buzzTime = 1, buzzRise = 1, buzzLead = 0, push = 0, bloom = 0, weight = 0, ease = 0, easeBack = 1;
    double ahead = 0;                                  // s before a slur at which the breath began to give way
    double lips = 0;                                   // s, for them to change note
    double out = 0, in = 0;                            // s before and after the middle of a slide that moves alone under a slur; 0: it does not
    double late = 0;                                   // samples that the tube has too much at first: the slide is not there yet, or the lips start flat,
    double lateTime = 0.014;                           // and s for it to go away
    double before[4] = {};                             // pressure and lips of the note before a slur
    const Curve *approach = nullptr, *leave = nullptr;
    long long left = 0, stop = 0;                      // first hops of `leave` and of the release
    double release = 0.035, turns = 0;
    double louder = 0, sharp = 0, attack = 1;          // round robin: dynamics, cents, factor on the time of the tongue
  };
  /// The tube goes to another length: the other slot takes over.
  struct Shift {
    bool on = false;
    long long start = 0;
    double fade = 0, glide = 0, old = 0;               // s; s for the length, 0 when it is there at once; samples
    double out = 0, in = 0;                            // as in Sound: how the length glides
  };
  struct Leap {
    double buzz, ease, tube, lips, rise = 0.010, back = 0.040, louder = 0.25, lead = 0.0;
  };
  struct Change {
    bool same, gliding, eased;
    Leap leap;
    double travel, glide;
    bool alone = false;                                // the slide moves, on the same harmonic,
    double out = 0, in = 0;                            // as in Sound
  };
  Note noteOf(int pitch, double layer) const;
  bool maySlur(const Note& next) const;
  void ask(const Note& note, int row, bool slurred);
  bool crosses(int row) const;
  /// What the player does around the change of a slur with valves.
  struct Bent {
    double lean, flat, touch, pace, ease;              // samples; samples; share of the breath; factors
  };
  Bent bent(int row, const Note& note, bool same) const;
  /// Share of the breath that gives way under a slur, and s for it to come back.
  struct Ease {
    double share, back;
  };
  Ease easeOf(const Change& x) const;
  long long lead(const Note& note, int row);
  void draw();
  double leaning(int row, double share) const;
  double leant(long long t) const;
  long long least() const;
  void release();
  void close(long long at, double release);
  Change change(int row, const Note& note) const;
  void begin();
  /// The pitch wheel, port of `LivePlayer._wheel`: cents of the tube, cents of the lips beyond it, dynamics lost, m of tube that the slide adds.
  struct Wheel {
    double cents, off, lost, travel;
  };
  Wheel wheel(int row, double layer, double cents) const;
  void breeze(double travel, int n);
  void moveNoises(int was, int now, double travel, double lasts);
  void block(double* ahead, double* behind, int n);
  void controls(int n);
  void ramp(Control what, int n, double* along);

  std::shared_ptr<const Instrument> instrument_;
  const Life& life_;
  FaustBrass brass_;
  Dice dice_;
  int offset_;                                         // in the tables of life
  double want_[kControls] = {}, at_[kControls] = {};
  Articulation articulation_ = Articulation::Normal;
  Mute mute_ = Mute::Open;
  Person person_;
  double equal_ = 0.5, breathNoise_ = 1.0, moveNoise_ = 1.0, variation_ = 0.0;
  long long t_ = 0, quiet_ = 0;                          // hops; since the last sound
  int slot_ = 0, route_[2] = {0, 0};
  double phase_ = 0.0, ungated_ = 0.0, strength_ = 1.0;
  bool sounds_ = false, asked_ = false;
  bool leans_ = false;                                 // the slide leaves for another harmonic, or the lips for another note, since leanStart_, by lean_ samples
  long long leanStart_ = 0;
  double lean_ = 0.0;
  bool yields_ = false;                                // the breath gives way before a slur, since yieldStart_
  long long yieldStart_ = 0;
  Ease yield_ = {0.0, 1.0};
  bool drawn_ = false, touches_ = false;               // chance_ is that of the slur that comes; a valve that moves stops touch_ of the breath, around touchAt_
  double chance_[4] = {}, touch_ = 0.0;
  long long touchAt_ = 0;
  Sound sound_;
  Wanted wanted_;
  Shift shift_;
  int held_ = -1;                                      // row for which the tube is set
  Note heldNote_;
  std::array<int, 128> keys_{};
  int down_ = 0;
  Controls c_{};
  int noisy_ = 0;                                      // samples until the valves and the slide are silent
  bool rides_ = false;                                 // the wheel moves the slide, which has travel_ m more of tube; share of its noise at the ends of the block
  double travel_ = 0.0, speed_[2] = {};
};

}  // namespace vibebrass
