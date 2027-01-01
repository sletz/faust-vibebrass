// Where the players sit in a room, which way their bells point, where the microphones are, and the change from one such scene to another while the
// sound goes on. The layouts and the bells are those of python/vibebrass/performance/stage.py.
//
// Modified for Faust VibeBrass: the hall is computed by Faust programs (FaustRoom), at the rate of the engine.

#pragma once

#include <atomic>
#include <memory>
#include <vector>

#include "FaustRoom.h"
#include "Instrument.h"

namespace vibebrass {

struct HallShape {
  const char* name;
  Point size;                                          // m
  double conductor[2];                                 // m, from the left wall and from the stage wall
};
const HallShape& hall(Hall which);

/// Saved by their number too.
enum class Layout { Line, Square, Arc, TwoRows, Count };

/// What the player chooses. Lengths in m.
struct Scene {
  Hall hall = Hall::None;
  Array array = Array::ORTF;
  double back = 2.8, height = 1.8;                     // microphones: behind the conductor, above the floor
  Layout layout = Layout::Arc;
  double spacing = 1.3;                                // between two players
  bool operator==(const Scene& o) const {
    return hall == o.hall && layout == o.layout && spacing == o.spacing && (hall == Hall::None || (array == o.array && back == o.back && height == o.height));
  }
};

/// Everything is kept this far from the walls, m.
constexpr double kGap = 0.3;
/// Centre of the array, inside the room.
Point microphonePlace(const Scene& scene);

/// From the conductor, in m: to the right as the hall sees it, and to the hall. yaw: degrees, where the player looks, 0 being the hall.
struct Seat {
  double x, y, yaw;
};
std::vector<Seat> seats(Layout layout, double spacing, int players);
/// The bell of each player, inside the room, and what it sends ahead.
std::vector<Source> bells(const Scene& scene, const std::vector<Kind>& players);
/// Gain that makes this instrument as loud as the others at the same dynamics, in a room or without one.
double balance(Kind kind, bool inRoom);

/// The musicians of an ensemble, in the scene that was chosen last. "Main" and "audio" threads as in Player.h.
class Placement {
public:
  static constexpr int kMostSources = 16;

  Placement(std::vector<Kind> players, int longest);
  ~Placement();
  Placement(const Placement&) = delete;
  Placement& operator=(const Placement&) = delete;

  // --- main: one thread at a time
  /// Prepares the room if the scene is not the one that was last asked for. `now`: no block is running, it is there at once.
  void set(const Scene& scene, bool now = false);
  void tidy() { delete done_.exchange(nullptr); }

  // --- audio
  /// sources: two for each player, ahead of the bell and behind it. The outputs are replaced. wet: gain of the reflections and of the reverberation.
  void process(const double* const* sources, double* left, double* right, int n, double wet);

private:
  /// A room, or none: then the players are only spread between left and right.
  struct Place {
    std::unique_ptr<FaustRoom> room;
    double pan[kMostSources][2] = {};
    double balance[kMostSources] = {};                 // gain of each source
    int life = 0;                                      // samples it is still heard once nobody plays in it
  };
  std::unique_ptr<Place> make(const Scene& scene) const;
  void play(Place& place, const double* const* sources, double* const* out, int n, double in, double step, double wet);

  std::vector<Kind> players_;
  int sources_;                                        // two for each
  int fade_;                                           // samples
  Scene asked_;                                        // main
  std::atomic<Place*> next_{nullptr}, done_{nullptr};
  Place *playing_, *leaving_ = nullptr;                // audio
  int moved_ = 0, left_ = 0;                           // samples: of the way into the new place; of the life of the old one, then it fades out
  Table fed_, tail_;
};

}  // namespace vibebrass
