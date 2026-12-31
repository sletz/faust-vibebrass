// One to eight musicians who play together, in unison or not, never quite in the same way. The live counterpart of
// python/vibebrass/performance/ensemble.py, with its numbers. What comes next is not known here: nobody can play ahead of the keys, so the first
// one to play is on time and the others are late.
//
// Modified for Faust VibeBrass: the sound of the musicians is at the rate of the engine.

#pragma once

#include <memory>
#include <vector>

#include "Helper.h"
#include "Musician.h"

namespace vibebrass {

class Ensemble {
public:
  static constexpr int kMost = 8;
  static constexpr double kMostHuman = 3.0;

  /// To be made where one may wait. Throws if there are not one to eight instruments. rate: of the host; longest: samples of the engine at once.
  Ensemble(const std::vector<std::shared_ptr<const Instrument>>& instruments, double rate, int longest);
  int size() const { return static_cast<int>(people_.size()); }

  // --- before a block
  /// How far each departs from the part: 0 is together and in tune, 1 is usual. Nothing for one musician alone.
  void setHuman(double x) { human_ = within(x, 0.0, kMostHuman); }
  /// Who plays the same part: musicians with the same number are spread in pitch around it.
  void setGroups(const int* groups);
  void setVariation(double share);
  void setEqual(double x);
  /// Factor on the noises of the breath, of the valves and of the slides.
  void setNoise(double x);
  void setLevel(int who, double gain) { people_[static_cast<std::size_t>(who)]->wanted = gain; }

  /// To one musician, at once. offset: samples from the start of the next block.
  void send(int who, int offset, const Event& event) { people_[static_cast<std::size_t>(who)]->musician.send(offset, event); }
  /// A key for these musicians, one bit each, who play it in their own time. octaves: those who do not reach the note play it octaves away.
  void key(unsigned who, int offset, int note, int velocity, bool octaves);           // velocity 0: up
  void panic();

  /// samples: at the rate of the engine; frames: of the host, that go by meanwhile.
  void render(int samples, int frames);
  /// Two for each musician, ahead of the bell and behind it, in Pa at 1 m.
  const double* const* out() const { return out_.data(); }

  const Musician& musician(int who) const { return people_[static_cast<std::size_t>(who)]->musician; }
  int faults() const;

private:
  struct Chair {
    Chair(std::shared_ptr<const Instrument> i, double rate, int longest, int seed);
    Musician musician;
    double habit, tuning, bright, rate, depth, phase, place;                    // of unit variance; the last two from 0 to 1
    double late = 0.0, drawn = 0.0;                    // s, of the note that sounds; of this beat
    long long last = -1, onset = -1;                   // samples of the host: of the last message, of the last note
    bool played = true;                                // in this beat
    int shift = 0;                                     // octaves
    signed char moved[128] = {};                       // of the keys that are down
    int group = 0;
    double level = 1.0, wanted = 1.0;
    Buffer ahead, behind;
  };
  void beat(long long now);
  void differ();
  int inReach(Chair& p, int note, long long now) const;

  std::vector<std::unique_ptr<Chair>> people_;
  std::vector<const double*> out_;
  std::unique_ptr<Helper> helper_;
  double rate_, human_ = 1.0, applied_ = -1.0;
  long long clock_ = 0, beat_ = -1;
  Dice dice_;
  int samples_ = 0, frames_ = 0;
};

}  // namespace vibebrass
