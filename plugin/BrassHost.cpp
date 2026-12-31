// See BrassHost.h. SPDX-License-Identifier: GPL-3.0-only

#include "BrassHost.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace vibebrass {
namespace {

struct Known {
  const char *name, *unit;
  double step;
};
constexpr Known kOfEach[kEach] = {{"Channel", "", 1}, {"Level", "dB", 0.1}, {"Articulation", "", 1}, {"Mute", "", 1}, {"Breath", "%", 0.01}, {"Vibrato", "%", 0.01},
                                  {"Auto vibrato", "%", 0.01}, {"Vibrato rate", "%", 0.01}, {"Brightness", "%", 0.01}, {"Plunger", "%", 0.01}};
constexpr Known kOfAll[kWhole] = {{"Volume", "dB", 0.1}, {"Bend range", "st", 0.1}, {"Humanise", "%", 0.01}, {"Unison", "", 1}, {"Round robin", "%", 0.01},
                                  {"In tune", "%", 0.01}, {"Noises", "dB", 0.1}, {"Layout", "", 1}, {"Spacing", "m", 0.1}, {"Hall", "", 1}, {"Room level", "dB", 0.1},
                                  {"Microphones", "", 1}, {"Mic. back", "m", 0.1}, {"Mic. height", "m", 0.1}};
/// The names of a parameter that is a list, in the order of the enumerations.
std::vector<std::string> choicesOf(int k) {
  if (k >= kInstrumentOf) {
    std::vector<std::string> names{"Nobody"};
    for (const auto& e : embedded()) {                  // "tenor_trombone": the name of its file is too long for a chair
      std::string name = e.id;
      name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
      std::replace(name.begin(), name.end(), '_', ' ');
      names.push_back(std::move(name));
    }
    return names;
  }
  if (k < kChairs * kEach) {
    switch (static_cast<Each>(k % kEach)) {
      case Each::Channel: return {"All", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16"};
      case Each::Articulation: return {"Normal", "Tenuto", "Accent", "Staccato", "Staccatissimo", "Flutter", "Scoop", "Rip", "Fall", "Doit"};
      case Each::Mute: return {"Open", "Straight", "Cup", "Harmon", "Plunger", "Stopped"};
      default: return {};
    }
  }
  switch (static_cast<Whole>(k - kChairs * kEach)) {
    case Whole::Unison: return {"Off", "On"};
    case Whole::Layout: return {"Line", "Square", "Arc", "Two rows"};
    case Whole::Hall: return {"Off", "Small room", "Chamber hall", "Concert hall", "Church"};
    case Whole::Array: return {"A/B", "X/Y", "ORTF", "NOS", "Blumlein", "Decca tree", "Mid-side"};
    default: return {};
  }
}

std::vector<Parameter> makeParameters() {
  std::vector<Parameter> all;
  for (int k = 0; k < kParameters; ++k) {
    Parameter p;
    p.choices = choicesOf(k);
    if (k >= kInstrumentOf) {
      p.name = std::to_string(k - kInstrumentOf + 1) + " Instrument";
      p.unit = "", p.low = 0.0, p.high = static_cast<double>(embedded().size()), p.step = 1.0, p.usual = k == kInstrumentOf ? 1.0 : 0.0;
    } else {
      const bool each = k < kChairs * kEach;
      const Known& x = each ? kOfEach[k % kEach] : kOfAll[k - kChairs * kEach];
      const Range r = rangeOf(k);
      p.name = each ? std::to_string(k / kEach + 1) + " " + x.name : x.name;
      p.unit = x.unit, p.low = r.low, p.high = r.high, p.step = x.step, p.usual = r.usual;
    }
    all.push_back(std::move(p));
  }
  return all;
}

}  // namespace

const Parameter& parameter(int number) {
  static const std::vector<Parameter> all = makeParameters();
  return all[static_cast<std::size_t>(number)];
}

BrassHost::BrassHost() {
  chosen_[0].store(parameter(kInstrumentOf).usual);
  seated_.fill(-1);
  // The first piece lies around the middle of what a trumpet plays: the others take it one octave lower, or two.
  const auto middle = [](int i) { return (instrument(i)->lowest + instrument(i)->highest) / 2; };
  for (int i = 0; i < static_cast<int>(embedded().size()); ++i) octaves_.push_back(12 * static_cast<int>(std::lround((middle(i) - middle(0)) / 12.0)));
  for (const Offered& e : offered()) {
    ensembles_.emplace_back();
    for (const auto& seat : e.seats) ensembles_.back().emplace_back(numberOf(seat.id) + 1, seat.channel);
  }
}

// --- main

void BrassHost::prepare(double rate, int longest) {
  rate = std::clamp(rate, 8000.0, 768000.0);           // Resampler throws outside: no host works there, but the VST3 validator tries
  {
    const std::lock_guard<std::mutex> turn(main_);
    band_.prepare(rate, longest);
    rate_ = rate;
  }
  refresh();
}

void BrassHost::refresh() {
  const std::lock_guard<std::mutex> turn(main_);
  bool same = true;
  std::array<int, static_cast<std::size_t>(kChairs)> wanted{};
  for (std::size_t k = 0; k < wanted.size(); ++k) {
    wanted[k] = static_cast<int>(chosen_[k].load());
    same = same && wanted[k] == seated_[k];
  }
  if (!same) {
    Cast cast;
    for (std::size_t k = 0; k < wanted.size(); ++k) {
      cast[k] = instrument(wanted[k] - 1);
      const int mute = number(static_cast<int>(k), Each::Mute);
      if (cast[k] && !cast[k]->has(static_cast<Mute>(static_cast<int>(band_.get(mute))))) {      // a horn has no plunger
        band_.set(mute, 0.0);
        moved_[static_cast<std::size_t>(mute)].store(true);
      }
    }
    band_.use(cast);
    seated_ = wanted;
  }
  band_.refresh();
}

// --- any thread

void BrassHost::set(int parameter, double value) {
  if (parameter < kSettings) band_.set(parameter, value);
  else chosen_[static_cast<std::size_t>(parameter - kInstrumentOf)].store(std::clamp(std::round(value), 0.0, static_cast<double>(embedded().size())));
}

bool BrassHost::moved(int parameter) {
  if (parameter >= kSettings) return false;
  auto& own = moved_[static_cast<std::size_t>(parameter)];
  const bool mine = own.load() && own.exchange(false);
  return band_.moved(parameter) || mine;
}

std::vector<std::pair<int, double>> BrassHost::form(int ensemble) {
  const Offered& e = offered()[static_cast<std::size_t>(ensemble)];
  std::vector<std::pair<int, double>> out;
  for (int k = 0; k < kChairs; ++k) {
    const bool taken = k < static_cast<int>(e.seats.size());
    const auto* seat = taken ? &e.seats[static_cast<std::size_t>(k)] : nullptr;
    out.emplace_back(kInstrumentOf + k, seat ? numberOf(seat->id) + 1 : 0);
    out.emplace_back(number(k, Each::Channel), seat ? seat->channel : k + 1);
  }
  out.emplace_back(number(Whole::Unison), 0);
  out.emplace_back(number(Whole::Layout), static_cast<int>(e.layout));
  out.emplace_back(number(Whole::Spacing), e.spacing);
  out.emplace_back(number(Whole::Hall), static_cast<int>(e.hall));
  out.emplace_back(number(Whole::ArrayBack), e.back);
  out.emplace_back(number(Whole::ArrayHeight), e.height);
  return out;
}

int BrassHost::ensemble() const {
  for (std::size_t e = 0; e < ensembles_.size(); ++e) {
    const auto& seats = ensembles_[e];
    bool same = get(number(Whole::Unison)) < 0.5;
    for (int k = 0; same && k < kChairs; ++k) {
      const bool taken = k < static_cast<int>(seats.size());
      same = static_cast<int>(get(kInstrumentOf + k)) == (taken ? seats[static_cast<std::size_t>(k)].first : 0) &&
             (!taken || static_cast<int>(band_.get(k, Each::Channel)) == seats[static_cast<std::size_t>(k)].second);
    }
    if (same) return static_cast<int>(e);
  }
  return -1;
}

const Piece& BrassHost::piece() const { return pieces()[static_cast<std::size_t>(std::max(0, ensemble()))]; }

void BrassHost::key(int chair, int note, bool down) {
  if (chair < 0 || chair >= kChairs || note < 0 || note > 127) return;
  const std::uint64_t bit = std::uint64_t(1) << (note & 63);
  if (down) keys_[chair][note >> 6].fetch_or(bit);
  else keys_[chair][note >> 6].fetch_and(~bit);
}

void BrassHost::stop() {
  demo_.store(false);
  for (auto& chair : keys_)
    for (auto& word : chair) word.store(0);
  band_.stop();
}

// --- audio

/// The demonstration. An ensemble of the list plays its own piece; any other one plays the first in unison, each musician in the octave that suits them.
void BrassHost::play(int frames) {
  if (const bool on = demo_.load(); on != playing_) {
    playing_ = on;
    for (int c = 0; c < 16; ++c) band_.midi(0, 0xB0 | c, Assignments::kNotesOff, 0);
    if (!on) return;
    const int seated = ensemble();
    piece_ = &pieces()[static_cast<std::size_t>(std::max(0, seated))];
    time_ = 0.0;
    next_ = 0;
    unsigned told = 0u;                                // the channels: those who share one are told once
    for (int k = 0; k < kChairs; ++k) {
      parts_[k] = {-1, 0};
      const int i = static_cast<int>(get(kInstrumentOf + k)) - 1;
      if (seated >= 0) parts_[k].voice = k < piece_->chairs ? k : -1;
      else if (i >= 0 && !(told >> channel(k) & 1u)) parts_[k] = {0, octaves_[static_cast<std::size_t>(i)]};
      told |= 1u << channel(k);
    }
  }
  if (!playing_) return;
  const double to = time_ + frames / rate_;
  for (; next_ < piece_->count && piece_->events[next_].time < to; ++next_) {
    const Piece::Event& e = piece_->events[next_];
    const int offset = std::clamp(static_cast<int>((e.time - time_) * rate_), 0, frames - 1);
    for (int k = 0; k < kChairs; ++k) {
      if (parts_[k].voice != e.chair) continue;
      if (e.what == Piece::Strike || e.what == Piece::Release) {
        band_.midi(offset, (e.what == Piece::Strike ? 0x90 : 0x80) | channel(k), e.value + parts_[k].up, e.velocity);
        continue;
      }
      const int setting = number(k, e.what == Piece::Mute ? Each::Mute : Each::Articulation);
      band_.set(setting, e.value);
      moved_[static_cast<std::size_t>(setting)].store(true);
    }
  }
  time_ = to;
  if (next_ >= piece_->count) demo_.store(playing_ = false);
}

void BrassHost::process(double* left, double* right, int frames) {
  for (int k = 0; k < kChairs; ++k)
    for (int w = 0; w < 2; ++w) {
      const std::uint64_t now = keys_[k][w].load(), other = now ^ applied_[k][w];
      for (int b = 0; other && b < 64; ++b)
        if (other >> b & 1) band_.midi(0, (now >> b & 1 ? 0x90 : 0x80) | channel(k), 64 * w + b, 100);
      applied_[k][w] = now;
    }
  play(frames);
  band_.process(left, right, frames);
}

}  // namespace vibebrass
