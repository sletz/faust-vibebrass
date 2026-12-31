// The instruments of the program itself: what the plugin and the page can put on a chair. SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "Settings.h"

namespace vibebrass {

struct Embedded {
  const char* id;                                      // that of instruments/<id>.vbinst and of dsp/<id>_host.dsp
  const void* bytes;
  std::size_t size;
};
/// Written by scripts/embed_instruments.py, in the order of the menus.
const std::vector<Embedded>& embedded();

/// By its number in this list. Made when it is asked for the first time, then shared by all the chairs. Main threads only; null: there is none.
std::shared_ptr<const Instrument> instrument(int number);
/// -1: there is none of this name.
int numberOf(const std::string& id);

/// Ensembles ready made: those of VibeBrass, and a trumpet alone.
struct Offered {
  struct Seat {
    const char* id;
    int channel;
  };
  const char* name;
  std::vector<Seat> seats;
  Layout layout;
  double spacing;                                      // m
  Hall hall;
  double back, height;                                 // microphones, m
};
const std::vector<Offered>& offered();

/// What shows an ensemble (music/pieces.txt), in the order of `offered()`.
struct Piece {
  enum { Release, Articulate, Mute, Strike };
  struct Event {
    double time;                                       // s; they are in this order
    int chair, what, value, velocity;                  // a key, or the number of an articulation or of a mute
  };
  const char* title;
  int chairs;
  const Event* events;
  int count;
};
const std::vector<Piece>& pieces();

/// "A#3": middle C is C4.
std::string noteName(int note);

}  // namespace vibebrass
