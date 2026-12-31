// Derived from cpp/adapters/Library.cpp of VibeBrass. SPDX-License-Identifier: GPL-3.0-only
#include "Instruments.h"

#include <mutex>
#include <stdexcept>

namespace vibebrass {

std::shared_ptr<const Instrument> instrument(int number) {
  static std::mutex turn;
  static std::vector<std::weak_ptr<const Instrument>> made(embedded().size());
  if (number < 0 || number >= static_cast<int>(made.size())) return nullptr;
  const std::lock_guard<std::mutex> lock(turn);
  auto& known = made[static_cast<std::size_t>(number)];
  if (auto held = known.lock()) return held;
  const Embedded& e = embedded()[static_cast<std::size_t>(number)];
  auto file = std::make_shared<InstrumentFile>();
  if (!file->loadFromMemory(e.bytes, e.size)) throw std::runtime_error(file->error());
  auto out = std::make_shared<const Instrument>(std::move(file));
  known = out;
  return out;
}

int numberOf(const std::string& id) {
  for (std::size_t k = 0; k < embedded().size(); ++k)
    if (id == embedded()[k].id) return static_cast<int>(k);
  return -1;
}

const std::vector<Offered>& offered() {
  static const std::vector<Offered> all = {
      {"One trumpet", {{"trumpet", 1}}, Layout::Line, 1.3, Hall::ChamberHall, 2.8, 1.8},
      {"Three trumpets", {{"trumpet", 1}, {"trumpet", 2}, {"trumpet", 3}}, Layout::Line, 1.2, Hall::ChamberHall, 2.8, 1.8},
      {"Four horns", {{"horn", 1}, {"horn", 2}, {"horn", 3}, {"horn", 4}}, Layout::Square, 1.3, Hall::ChamberHall, 2.8, 1.8},
      {"Two trombones", {{"tenor_trombone", 1}, {"bass_trombone", 2}}, Layout::Line, 1.6, Hall::ChamberHall, 2.8, 1.8},
      {"Brass quintet", {{"trumpet", 1}, {"trumpet", 2}, {"tuba", 5}, {"tenor_trombone", 4}, {"horn", 3}}, Layout::Arc, 1.3, Hall::ChamberHall, 2.8, 1.8},
      {"Eight brass players",
       {{"trumpet", 1}, {"trumpet", 2}, {"trumpet", 3}, {"horn", 4}, {"tenor_trombone", 6}, {"bass_trombone", 7}, {"tuba", 8}, {"horn", 5}},
       Layout::TwoRows, 1.4, Hall::ConcertHall, 3.0, 3.0}};
  return all;
}

std::string noteName(int note) {
  static const char* const names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  return names[note % 12] + std::to_string(note / 12 - 1);
}

}  // namespace vibebrass
