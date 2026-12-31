#include "Ensemble.h"

#include <cmath>
#include <stdexcept>
#include <thread>

#include "Denormals.h"

namespace vibebrass {

namespace {
// See python/vibebrass/performance/ensemble.py: standard deviations, with `human` at 1.
constexpr double kTuning = 1.5, kTuningSpread = 4.0;               // cents: of each; half of the distance between the ends of a unison
constexpr double kHabit = 0.006, kTiming = 0.016, kLatest = 0.040, kGapShare = 0.2;      // s: of each player, of each note, the most; share of the time between notes
constexpr double kLoudness = 0.12, kBrightness = 0.10, kVibratoRate = 0.04, kVibratoDepth = 0.12;
constexpr double kBeat = 0.050;                        // s: keys that are closer are played together
constexpr double kForget = 2.0;                        // s without a note, after which the octave is chosen again
}  // namespace

Ensemble::Chair::Chair(std::shared_ptr<const Instrument> i, double r, int longest, int seed)
    : musician(std::move(i), r, longest, seed), ahead(static_cast<std::size_t>(longest)), behind(static_cast<std::size_t>(longest)) {
  Dice dice(static_cast<std::uint64_t>(seed) * 101);
  const auto mild = [&] { return within(dice.bell(), -2, 2); };
  habit = mild(), tuning = mild(), bright = mild(), rate = mild(), depth = mild();
  phase = 0.5 + 0.5 * dice.flat(), place = dice.flat();
}

Ensemble::Ensemble(const std::vector<std::shared_ptr<const Instrument>>& instruments, double rate, int longest) : rate_(rate), dice_(5) {
  if (instruments.empty() || instruments.size() > static_cast<std::size_t>(kMost)) throw std::runtime_error("an ensemble has 1 to 8 musicians");
  for (std::size_t k = 0; k < instruments.size(); ++k) {
    people_.push_back(std::make_unique<Chair>(instruments[k], rate, longest, static_cast<int>(k) + 1));
    people_.back()->group = static_cast<int>(k);
    out_.push_back(people_.back()->ahead.data());
    out_.push_back(people_.back()->behind.data());
  }
  // Half of the threads of the processor: two on the same core would share its arithmetic.
  const int threads = std::min(size() - 1, static_cast<int>(std::thread::hardware_concurrency()) / 2);
  if (threads > 0) helper_ = std::make_unique<Helper>(threads);
}

void Ensemble::setGroups(const int* groups) {
  for (std::size_t k = 0; k < people_.size(); ++k)
    if (people_[k]->group != groups[k]) people_[k]->group = groups[k], applied_ = -1.0;
}
void Ensemble::setVariation(double share) { for (auto& p : people_) p->musician.performer().setVariation(share); }
void Ensemble::setEqual(double x) { for (auto& p : people_) p->musician.performer().setEqual(x); }
void Ensemble::setNoise(double x) { for (auto& p : people_) p->musician.performer().setNoises(x, x); }

/// Gives each musician its small differences.
void Ensemble::differ() {
  const double human = size() > 1 ? human_ : 0.0;
  if (human == applied_) return;
  applied_ = human;
  for (const auto& p : people_) {
    // A unison is spread evenly: by chance alone, two players could be too close to be heard as two.
    int count = 0, rank = 0;
    for (const auto& o : people_)
      if (o->group == p->group) ++count, rank += o->place < p->place;
    Person x;
    x.tuning = human * (kTuning * p->tuning + (count > 1 ? kTuningSpread * (2.0 * rank / (count - 1) - 1) : 0.0));
    x.loudness = human * kLoudness * p->habit;
    x.brightness = human * kBrightness * p->bright;
    x.vibratoRate = 1 + human * kVibratoRate * p->rate;
    x.vibratoDepth = std::max(0.0, 1 + human * kVibratoDepth * p->depth);
    x.phase = human > 0.0 ? p->phase : 0.0;
    p->musician.performer().setPerson(x);
  }
}

/// Everyone gets ready for a beat: how late each will be, the first one being on time.
void Ensemble::beat(long long now) {
  beat_ = now;
  double first = 1.0;
  for (auto& p : people_) {
    const double gap = p->onset < 0 ? 10.0 : static_cast<double>(now - p->onset) / rate_, most = std::min(human_ * kLatest, kGapShare * gap);
    p->drawn = within(human_ * (kHabit * p->habit + kTiming * dice_.bell()), -most, most);
    p->played = false;
    first = std::min(first, p->drawn);
  }
  for (auto& p : people_) p->drawn = size() > 1 ? p->drawn - first : 0.0;
}

/// Octaves by which a note is moved for this instrument to have it. The same as for the note before, if it can be.
int Ensemble::inReach(Chair& p, int note, long long now) const {
  const Instrument& i = p.musician.instrument();
  const auto has = [&](int octaves) { return note + 12 * octaves >= i.lowest && note + 12 * octaves <= i.highest; };
  if (p.onset < 0 || static_cast<double>(now - p.onset) > kForget * rate_) p.shift = 0;
  if (has(p.shift)) return p.shift;
  int best = 99;
  for (int x = -8; x <= 8; ++x)
    if (has(x) && std::abs(x - p.shift) < std::abs(best - p.shift)) best = x;
  return best == 99 ? 0 : p.shift = best;
}

void Ensemble::key(unsigned who, int offset, int note, int velocity, bool octaves) {
  if (note < 0 || note > 127) return;
  const long long now = clock_ + std::max(0, offset);
  if (velocity > 0) {
    bool again = beat_ < 0 || static_cast<double>(now - beat_) > kBeat * rate_;
    for (std::size_t k = 0; k < people_.size(); ++k) again = again || ((who >> k & 1u) && people_[k]->played);
    if (again) beat(now);
  }
  for (std::size_t k = 0; k < people_.size(); ++k) {
    if (!(who >> k & 1u)) continue;
    Chair& p = *people_[k];
    if (velocity > 0) {
      p.late = p.drawn, p.played = true;
      p.moved[note] = static_cast<signed char>(octaves ? inReach(p, note, now) : 0);
      p.onset = now;
    }
    // Every message has the delay of the last note, and none passes another: what overlapped still does.
    const long long at = std::max(now + static_cast<long long>(p.late * rate_), p.last);
    const int sounding = note + 12 * p.moved[note];
    p.last = at;
    p.musician.send(offset, velocity > 0 ? noteOn(sounding, velocity) : noteOff(sounding), static_cast<double>(at - now) / rate_);
  }
}

void Ensemble::panic() {
  for (auto& p : people_) p->musician.send(0, vibebrass::panic());
}

void Ensemble::render(int samples, int frames) {
  differ();
  samples_ = samples, frames_ = frames;
  const auto one = [](void* self, int k) {
    const NoDenormals guard;
    auto& all = *static_cast<Ensemble*>(self);
    Chair& p = *all.people_[static_cast<std::size_t>(k)];
    const int n = all.samples_;
    p.musician.render(n, all.frames_);
    const double step = (p.wanted - p.level) / std::max(1, n);
    for (int i = 0; i < n; ++i) {
      const double g = p.level + step * (i + 1);
      p.ahead[static_cast<std::size_t>(i)] = g * p.musician.ahead()[i], p.behind[static_cast<std::size_t>(i)] = g * p.musician.behind()[i];
    }
    p.level = p.wanted;
  };
  if (helper_) helper_->run(size(), one, this);
  else for (int k = 0; k < size(); ++k) one(this, k);
  clock_ += frames;
}

int Ensemble::faults() const {
  int sum = 0;
  for (const auto& p : people_) sum += p->musician.faults;
  return sum;
}

}  // namespace vibebrass
