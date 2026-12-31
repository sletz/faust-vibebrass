// A player and the messages of the host, each in its time: blocks of sound out, ahead of the bell and behind it.
//
// Modified for Faust VibeBrass: the sound stays at the rate of the engine, for the room is computed at this rate too (Band resamples its result), and
// the filter from the axis of a bell to that behind it is in the Faust program.

#pragma once

#include <memory>
#include <vector>

#include "Performer.h"

namespace vibebrass {

struct Event {
  enum Kind { NoteOn, NoteOff, Control, Articulation, Mute, Panic } kind = Panic;
  int a = 0, b = 0;                                    // note and velocity; number of the control, of the articulation or of the mute
  double x = 0.0;
};
Event noteOn(int note, int velocity);
Event noteOff(int note);
/// From 0 to 1; semitones for the bend.
Event control(Control what, double value);
Event articulation(Articulation what);
Event mute(Mute what);
Event panic();

class Musician {
public:
  /// To be made where one may wait. rate: of the host; longest: samples at the rate of the engine that are asked for at once.
  Musician(std::shared_ptr<const Instrument> instrument, double rate, int longest, int seed = 1);

  /// offset: samples of the host from the start of the next block; later: seconds after it. Messages of the same time keep their order.
  void send(int offset, const Event& event, double later = 0.0);
  /// Up to `longest` samples at the rate of the engine, in `ahead` and `behind`: Pa, at 1 m from the bell. frames: of the host, that go by meanwhile.
  void render(int samples, int frames);
  const double* ahead() const { return ahead_.data(); }
  const double* behind() const { return behind_.data(); }
  /// Everything at rest, and the controls where they are.
  void reset();

  Performer& performer() { return performer_; }
  const Performer& performer() const { return performer_; }
  const Instrument& instrument() const { return performer_.instrument(); }
  int faults = 0, refused = 0, lastRefused = -1;       // restarts; notes that the instrument does not have

private:
  struct Timed {
    long long hop;
    Event event;
  };
  void handle(const Event& event);
  void put(long long hop, const Event& event);

  Performer performer_;
  double rate_;
  long long now_ = 0, clock_ = 0;                      // hop; sample of the host
  std::vector<Timed> queue_, inbox_;                   // the latest first; those of the next block, with their offset instead of the hop
  std::vector<double> inboxLater_;
  double kept_[2][kLargest * kHop];                    // whole hops are computed: what is beyond the last block
  int have_ = 0;
  Buffer ahead_, behind_;
};

}  // namespace vibebrass
