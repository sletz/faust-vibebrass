#include "Performer.h"

#include <cmath>

namespace vibebrass {

namespace {

// See python/vibebrass/live/player.py and performance/player.py, which say why.
constexpr double kAttack = 0.5, kTongue = 0.015, kTongueBend = 0.040, kClosing = 0.012, kTogether = 0.010, kQuiet = 0.060, kAsleep = 1.5;
constexpr double kDeepest = 40.0, kAutomatic = 12.0;               // cents
constexpr double kPushTime = 0.05, kEaseTime = 0.005, kEaseBack = 0.040, kBuzzTime = 0.05, kSlurBuzzTime = 0.04, kPeriods = 6;
constexpr double kBloomTime = 0.05, kSlowest = 0.25, kSlowestSlide = 0.18, kSlowestTuba = 0.15, kTubaBloom = 0.5, kStoppedBloom = 0.5;
constexpr double kHelped = 0.1, kFast = 2.0, kGusts = 0.006;
constexpr double kVibratoHz = 5.2;
constexpr double kFlutterHz = 25.0, kFlutterDepth = 0.85, kFlutterPush = 0.35, kFlutterTime = 0.08;
constexpr double kSlur = 0.020, kSlurEase = 0.2, kValve = 0.020, kGlide = 0.030, kThumbTime = 0.060, kThumbPace = 0.090;
// A slide under a slur.
constexpr double kSlideOut = 0.035, kSlideIn = 0.055, kFarSlide = 0.4, kFarPace = 1.2, kSteep = 2.8;
constexpr double kTouchShare = 0.45, kTouchIn = 0.016, kTouchOut = 0.026, kTouchAhead = 0.018;
// Valves under a slur.
struct Bends {
  double up, down, most, flat, flatWide, valve, leap, into, out, early;
  bool careful;
};
constexpr Bends kValvedBends = {0.20, 0.30, 100.0, 12.0, 3.0, 0.60, 0.12, 0.009, 0.012, 0.015, false}, kHornBends = {0.25, 0.12, 45.0, 10.0, 2.0, 0.50, 0.12, 0.011, 0.015, 0.015, true},
                kTubaBends = {0.20, 0.20, 40.0, 8.0, 1.0, 0.65, 0.04, 0.020, 0.028, 0.020, true};
const Bends& bendsOf(Kind kind) { return kind == Kind::Horn ? kHornBends : kind == Kind::Tuba ? kTubaBends : kValvedBends; }
// The share of the breath that a slur takes, by kind (YIELD in performance/player.py).
double yieldOf(Kind kind) { return kind == Kind::Valved ? 1.4 : kind == Kind::Horn ? 1.3 : kind == Kind::Slide ? 0.85 : 1.0; }
constexpr double kMostEase = 0.85;
constexpr double kSteadyBend = 0.6, kFlatTime = 0.028, kTouchLasts = 0.040;
constexpr double kMutedTouch = 0.8, kMostTouch = 0.75, kMostEased = 1.3;
constexpr double kBendSpread = 0.45, kTouchSpread = 0.16, kPaceSpread = 0.25, kCarefulSpread = 0.08, kEaseSpread = 0.35;
constexpr double kLeanShare = 0.22, kLeanMost = 0.15, kLeanTime = 0.018, kLateShare = 0.08, kSlideWaver = 2.2;
// Pitch wheel, see OFF_DOWN and the others in live/player.py.
constexpr double kOffDown = 1.0, kOffUp = 0.5, kMostDown = 0.3, kMostUp = 0.2, kPull = 0.16, kPullLow = 0.6;
constexpr double kSoftDown = 0.65, kSoftUp = 0.5, kSoftLeast = 0.4, kSoftMost = 0.7;
// Round robin, standard deviations of a full one: loudness (dynamics), pitch (cents); shares of the push and of the buzz of the lips, of the time of
// the tongue, of the length of a staccato. Assumed.
constexpr double kLoudSpread = 0.07, kPitchSpread = 2.5, kUrgeSpread = 0.15, kTongueSpread = 0.25, kLengthSpread = 0.08;
constexpr double kReference = 2e-5;                    // Pa
constexpr int kStep = 3, kFar = 9;                     // semitones

struct Way {
  double attack, push, buzz, bloom, release, layers, weight;
};
constexpr Way kNormal = {0.015, 0.0, 1.6, 0.4, 0.035, 0.0, 0.0};
constexpr Way kWays[kArticulations] = {kNormal, {0.018, 0.0, 1.2, 0.4, 0.035, 0.0, 0.0}, {0.008, 0.0, 1.8, 0.2, 0.035, 0.3, 0.12},
                                       {0.005, 0.1, 2.0, 0.0, 0.020, 0.0, 0.12}, {0.005, 0.1, 2.4, 0.0, 0.014, 0.0, 0.14}, kNormal, kNormal, kNormal, kNormal, kNormal};
const Way& wayOf(Articulation x) { return kWays[static_cast<int>(x)]; }
/// s, of the notes whose length is fixed; 0 for the others.
double fixedLength(Articulation x) { return x == Articulation::Staccato ? 0.13 : x == Articulation::Staccatissimo ? 0.07 : 0.0; }
/// The others always have the tongue.
bool slurs(Articulation x) {
  return x == Articulation::Normal || x == Articulation::Tenuto || x == Articulation::Flutter || x == Articulation::Fall || x == Articulation::Doit;
}
double smoothing(Control x) { return x == Control::Breath ? 0.012 : x == Control::Hand || x == Control::Bend ? 0.03 : 0.02; }
double layerOf(double breath) { return kLayers * breath - 1; }

/// Share of its way that the slide has made, t s after the middle. It leaves `out` s before, and is there `in` s after.
double slidePath(double t, double out, double in) {
  static const double edge = 1 / (1 + std::exp(kSteep));
  const auto rise = [](double x) { return (1 / (1 + std::exp(-x)) - edge) / (0.5 - edge); };
  return t < 0 ? 0.5 * rise(kSteep * std::max(t / out, -1.0)) : 1 - 0.5 * rise(-kSteep * std::min(t / in, 1.0));
}
/// What a light tongue lets through of the breath, or a valve that moves, t s after the middle.
double lightTongue(double t, double share = kTouchShare, double in = kTouchIn, double out = kTouchOut) {
  const double x = t / (t < 0 ? in : out);
  return 1 - share * std::exp(-x * x);
}

/// What a slur lets through of the breath, `since` s after the change, from `ahead` s before.
double easing(double since, double ease, double back, double ahead) {
  return 1 - ease * smooth((since + ahead) / (kEaseTime + ahead)) * std::exp(-std::max(since - kEaseTime, 0.0) / back);
}

/// Slow noise of variance 1.
std::vector<double> wander(Dice& dice, double hz, bool plain) {
  std::vector<double> out(static_cast<std::size_t>(Life::kSize), 0.0);
  if (plain) return out;
  std::vector<double> knots(static_cast<std::size_t>(Life::kSize / kHopRate * hz) + 4);
  for (double& x : knots) x = dice.bell();
  for (std::size_t i = 0; i < out.size(); ++i) {
    const double t = static_cast<double>(i) / kHopRate * hz;
    const auto k = static_cast<std::size_t>(t);
    out[i] = knots[k] + smooth(t - static_cast<double>(k)) * (knots[k + 1] - knots[k]);
  }
  // The end leads to the beginning.
  const auto n = static_cast<std::size_t>(kHopRate);
  for (std::size_t i = 0; i < n; ++i) {
    const double w = smooth(static_cast<double>(i) / kHopRate);
    double& x = out[out.size() - n + i];
    x = x * (1 - w) + out[0] * w;
  }
  return out;
}

}  // namespace

Life::Life(bool none) : plain(none) {
  Dice dice(1);
  const auto size = static_cast<std::size_t>(kSize);
  const auto a = wander(dice, 1.7, plain), b = wander(dice, 9.0, plain), c = wander(dice, 3.0, plain), d = wander(dice, 1.0, plain);
  const auto e = wander(dice, 6.0, plain), f = wander(dice, 12.0, plain);
  for (auto* x : {&waver, &gusts, &pace, &strength, &beat}) x->resize(size);
  double turns = 0.0;
  for (std::size_t i = 0; i < size; ++i) turns += kFlutterHz * (1 + 0.08 * e[i]) / kHopRate;
  const double whole = std::round(turns) / turns;      // so that the last beat leads to the first one
  turns = 0.0;
  for (std::size_t i = 0; i < size; ++i) {
    waver[i] = static_cast<float>(2.0 * a[i] + b[i]);
    gusts[i] = static_cast<float>(std::pow(10.0, kGusts * c[i]));
    pace[i] = static_cast<float>(1 + 0.04 * d[i]);
    turns += whole * kFlutterHz * (1 + 0.08 * e[i]) / kHopRate;
    strength[i] = static_cast<float>(within(kFlutterDepth * (1 + 0.15 * f[i]), 0, 0.95));
    beat[i] = static_cast<float>(std::pow(std::max(0.0, 0.5 - 0.5 * std::cos(2 * kPi * turns)), 1.5));
  }
}
const Life& Life::usual() {
  static const Life life(false);
  return life;
}
const Life& Life::none() {
  static const Life life(true);
  return life;
}

Performer::Performer(std::shared_ptr<const Instrument> instrument, int seed, const Life& life)
    : instrument_(std::move(instrument)), life_(life), brass_(instrument_->id, seed), dice_(static_cast<std::uint64_t>(seed) + 77),
      offset_(static_cast<int>(static_cast<long long>(seed - 1) * 7919 * 6 % Life::kSize)) {
  std::copy(std::begin(kUsual), std::end(kUsual), want_);
  reset();
}

void Performer::reset() {
  std::copy(std::begin(want_), std::end(want_), at_);
  brass_.reset();
  c_ = Controls();
  phase_ = ungated_ = 0.0;
  quiet_ = static_cast<long long>(kAsleep * kHopRate) + 1;
  sounds_ = asked_ = shift_.on = leans_ = yields_ = drawn_ = touches_ = false;
  held_ = -1, down_ = slot_ = 0;
  rides_ = false, speed_[0] = speed_[1] = 0.0;
  route_[0] = route_[1] = 0;
  noisy_ = 0;
  const auto s = instrument_->lips.at(233.08, 200.0, 0);
  double (&x)[kRows][kLargest + 1] = c_.x;
  x[kLipFrequency][0] = s.frequency, x[kLipOpening][0] = s.opening, x[kLipMass][0] = s.mass;
  x[kDelayA][0] = x[kDelayB][0] = instrument_->restDelay();
  x[kLipQuality][0] = instrument_->lips.quality;
}

bool Performer::asleep() const { return !sounding() && static_cast<double>(quiet_) > kAsleep * kHopRate && !noisy_; }

// --- messages

void Performer::panic() {
  down_ = 0;
  asked_ = false;
  if (sounds_) close(t_, kClosing);
}

Performer::Note Performer::noteOf(int pitch, double layer) const { return {pitch, std::min(layer + wayOf(articulation_).layers, 4.0), articulation_, mute_}; }

bool Performer::noteOn(int pitch, int velocity) {
  const Note note = noteOf(pitch, std::max(layerOf(want_[static_cast<int>(Control::Breath)]), 0.0));
  const int row = instrument_->row(pitch, mute_);
  if (row < 0) return false;
  down_ = static_cast<int>(std::remove(keys_.begin(), keys_.begin() + down_, pitch) - keys_.begin());
  keys_[static_cast<std::size_t>(down_++)] = pitch;
  strength_ = 1 + kAttack * (2 * velocity / 127.0 - 1);
  ask(note, row, sounds_ && !sound_.stopping && down_ > 1 && maySlur(note));
  return true;
}

bool Performer::maySlur(const Note& next) const { return slurs(articulation_) && fixedLength(sound_.note.articulation) == 0.0 && sound_.note.mute == next.mute; }

void Performer::ask(const Note& note, int row, bool slurred) {
  long long at = t_;
  if (sounds_ && !slurred) {
    if (!sound_.slurred && static_cast<double>(at - sound_.start) < kTogether * kHopRate && !sound_.approach) sounds_ = false;      // nothing is heard of it yet
    else {
      close(at, kClosing);
      at += static_cast<long long>((note.approaches() ? kTongueBend : kTongue) * kHopRate);
    }
  } else if (sounds_) at = lead(note, row);
  wanted_ = {note, row, slurred, false, at};
  asked_ = true;
}

/// The note before is bent towards the one that comes. Returns the hop of the change.
long long Performer::lead(const Note& note, int row) {
  const long long at = t_ + static_cast<long long>(kLeanTime * kHopRate);
  Change x = change(row, note);
  if (crosses(row)) {
    if (!leans_) leans_ = true, leanStart_ = t_, lean_ = leaning(row, kLeanShare);
  } else if (instrument_->kind != Kind::Slide && row != sound_.row) {
    if (!leans_) {
      draw();
      const Bent b = bent(row, note, x.same);
      leans_ = true, leanStart_ = t_, lean_ = b.lean;
      // Faust VibeBrass: 1e-9 more, since 1.5 * 0.009 - 0.018 s is 27 hops, cut to 26 or 27 as the compiler multiplies and adds in one step or in two. It is 26 on every machine
      if (!touches_ || static_cast<double>(t_) > static_cast<double>(touchAt_) + kTouchLasts * kHopRate)
        touches_ = true, touch_ = b.touch, touchAt_ = at + static_cast<long long>(std::max(0.5 * x.glide * b.pace - kTouchAhead - bendsOf(instrument_->kind).early,
                                                                                           1.5 * bendsOf(instrument_->kind).into - kLeanTime) * kHopRate + 1e-9);
    }
    x.leap.ease = std::min(x.leap.ease * bent(row, note, x.same).ease, 0.8);
  } else return t_;
  if (!yields_) yields_ = true, yieldStart_ = t_;
  yield_ = easeOf(x);
  return at;
}
/// How much of the breath gives way under a slur. When the slide alone moves, a light tongue does it.
Performer::Ease Performer::easeOf(const Change& x) const {
  const bool own = x.same && !x.eased;
  return {std::min((own ? (x.alone ? 0.0 : kSlurEase) : x.leap.ease) * yieldOf(instrument_->kind), kMostEase), own ? kEaseBack : x.leap.back};
}
/// How the slur that comes differs from the usual one.
void Performer::draw() {
  for (double& x : chance_) x = life_.plain ? 0.0 : within(dice_.bell(), -2, 2);
  drawn_ = true;
}
Performer::Bent Performer::bent(int row, const Note& note, bool same) const {
  const Instrument& i = *instrument_;
  const Bends& b = bendsOf(i.kind);
  const int way = note.pitch - sound_.note.pitch;
  const auto samples = [&i](int of, double cents) { return i.harmonic(of) * kEngineRate / i.frequency(of, 0.0) * (std::exp2(cents / 1200) - 1); };
  const double lean = within(100 * way * (way < 0 ? b.down : same ? b.up * kSteadyBend : b.up) * std::exp(kBendSpread * chance_[0]), -b.most, b.most);
  const double flat = (b.flat + b.flatWide * std::min(std::abs(way), 7)) * std::max(1 + kBendSpread * chance_[1], 0.0);
  const double firm = b.careful ? within(std::min((std::min(note.pitch, sound_.note.pitch) - i.lowest) / 12.0, (10 - std::abs(way)) / 7.0), 0.2, 1.0) : 1.0;
  return {samples(sound_.row, -lean), samples(row, flat), within((same ? b.valve : b.leap) + kTouchSpread * chance_[2], 0.0, kMostTouch) * (note.mute == Mute::Open || note.mute == Mute::Stopped ? 1.0 : kMutedTouch) * firm,
          std::exp((b.careful ? kCarefulSpread : kPaceSpread) * chance_[3]), std::min(std::exp(kEaseSpread * chance_[2]), b.careful ? 1.0 : kMostEased)};
}
/// Whether the slide moves, and to another harmonic.
bool Performer::crosses(int row) const {
  const Instrument& i = *instrument_;
  return i.kind == Kind::Slide && i.harmonic(row) != i.harmonic(sound_.row) && i.slide(row) != i.slide(sound_.row);
}
/// Samples, of a share of the way of the slide to another note.
double Performer::leaning(int row, double share) const {
  const double samples = 2 * kEngineRate / kSoundSpeed;
  return within(share * (instrument_->slide(row) - instrument_->slide(sound_.row)) * samples, -kLeanMost * samples, kLeanMost * samples);
}
/// Samples that the tube has gained at this hop because the slide leaves, or the lips.
double Performer::leant(long long t) const {
  return leans_ ? lean_ * std::pow(within(static_cast<double>(t - leanStart_) / kHopRate / kLeanTime, 0, 1), 1.5) : 0.0;
}

void Performer::noteOff(int pitch) {
  down_ = static_cast<int>(std::remove(keys_.begin(), keys_.begin() + down_, pitch) - keys_.begin());
  if (asked_) {
    if (wanted_.note.pitch != pitch) return;
    if (!down_) {
      wanted_.released = true;
      return;
    }
  }
  if (!asked_ && (!sounds_ || sound_.note.pitch != pitch || sound_.stopping)) return;
  if (down_ && slurs(articulation_) && sounds_) {      // the note before comes back
    const Note note = noteOf(keys_[static_cast<std::size_t>(down_ - 1)], sound_.note.layer);
    const int row = instrument_->row(note.pitch, mute_);
    if (row >= 0 && !sound_.stopping && maySlur(note)) {
      wanted_ = {note, row, true, false, lead(note, row)};
      asked_ = true;
      return;
    }
  }
  if (asked_) wanted_.released = true;
  else release();
}

// --- notes

/// First hop where the note may stop.
long long Performer::least() const { return sound_.start + static_cast<long long>((0.05 + instrument_->unaided * instrument_->rise(sound_.row)) * kHopRate); }

void Performer::release() {
  long long at = std::max(t_, least());
  if (sound_.note.leaves()) {
    const Curve& curve = instrument_->curve(sound_.row, sound_.note.articulation == Articulation::Fall ? Bending::Fall : Bending::Doit);
    if (shift_.on) at = std::max(at, shift_.start + static_cast<long long>(std::max(shift_.fade, shift_.glide) * kHopRate) + 1);
    sound_.leave = &curve, sound_.left = at;
    at += curve.size();
  }
  close(at, wayOf(sound_.note.articulation).release);
}

void Performer::close(long long at, double release) {
  if (sound_.stopping && static_cast<double>(sound_.stop) + sound_.release * kHopRate <= static_cast<double>(at) + release * kHopRate) return;
  sound_.stopping = true;
  sound_.stop = at, sound_.release = release;
}

/// How the lips and the tube go to a note under a slur.
Performer::Change Performer::change(int row, const Note& note) const {
  // Set by measurement: see performance/player.py.
  enum { StepUp, StepDown, Up, Down, LowUp, LowDown, LowFarUp, LowFarDown, Valve, Glide, GlideDown, StoppedUp, StoppedDown, Opened };
  static constexpr Leap valved[] = {{2.4, 0.25, 0.024, 0.020, 0.008, 0.038, 0.19, -0.15}, {1.59, 0.25, 0.023, 0.025, 0.006, 0.030, 0.15, -0.26},
                                    {1.95, 0.16, 0.035, 0.013, 0.006, 0.051, 0.17, 0.35}, {3.22, 0.25, 0.017, 0.035, 0.013, 0.046, 0.18, -0.34},
                                    {2.7, 0.21, 0.020, 0.020, 0.010, 0.045, 0.27, 0.09}, {1.95, 0.16, 0.015, 0.014, 0.005, 0.028, 0.21, -0.22},
                                    {2.44, 0.34, 0.015, 0.007, 0.004, 0.039, 0.07, -0.39}, {4.84, 0.41, 0.020, 0.019, 0.006, 0.022, 0.06, -0.48}};
  static constexpr Leap slide[] = {{1.26, 0.3, 0.023, 0.011, 0.015, 0.046, 0.07, -0.06}, {4.41, 0.5, 0.020, 0.040, 0.011, 0.047, 0.37, 0.29},
                                   {1.81, 0.39, 0.032, 0.009, 0.012, 0.063, 0.2, -0.01}, {3.37, 0.53, 0.017, 0.009, 0.011, 0.033, 0.23, 0.41},
                                   {1.67, 0.5, 0.034, 0.010, 0.029, 0.063, 0.11, -0.1}, {1.55, 0.85, 0.009, 0.006, 0.020, 0.029, 0.14, 0.25},
                                   {0.8, 0.28, 0.080, 0.010, 0.007, 0.023, 0.15, 0.24}, {1.23, 0.3, 0.011, 0.013, 0.021, 0.040, 0.29, -0.5}, {0.0, 0.6, 0.060, 0.030}};
  static constexpr Leap horn[] = {{1.5, 0.17, 0.039, 0.020, 0.008, 0.080, 0.2, -0.09}, {2.92, 0.58, 0.025, 0.013, 0.007, 0.080, 0.11, 0.32},
                                  {2.9, 0.59, 0.026, 0.011, 0.015, 0.054, 0.19, -0.46}, {4.72, 0.52, 0.013, 0.015, 0.004, 0.047, 0.25, 0.08},
                                  {1.85, 0.24, 0.033, 0.010, 0.008, 0.068, 0.23, 0.13}, {2.35, 0.45, 0.020, 0.007, 0.005, 0.057, 0.27, -0.49},
                                  {0.98, 0.24, 0.021, 0.011, 0.010, 0.061, 0.28, -0.09}, {3.01, 0.28, 0.008, 0.018, 0.011, 0.065, 0.2, -0.36},
                                  {1.15, 0.38, 0.042, 0.017, 0.005, 0.080, 0.13, -0.33}, {0.0, 0.31, 0.053, 0.019, 0.010, 0.071},
                                  {1.5, 0.52, 0.024, 0.012, 0.005, 0.026, 0.27, 0.34}, {1.7, 0.8, 0.030, 0.010}, {3.0, 0.8, 0.030, 0.010}, {1.0, 0.9, 0.050, 0.010}};
  static constexpr Leap muted[] = {{1.5, 0.6, 0.045, 0.020, 0.020, 0.080, 0.2, -0.09}, {2.92, 0.6, 0.045, 0.020, 0.020, 0.080, 0.11, 0.32},
                                   {2.9, 0.6, 0.045, 0.020, 0.020, 0.054, 0.19, -0.46}, {4.72, 0.6, 0.045, 0.020, 0.020, 0.047, 0.25, 0.08},
                                   {1.85, 0.6, 0.045, 0.020, 0.020, 0.068, 0.23, 0.13}, {2.35, 0.6, 0.045, 0.020, 0.020, 0.057, 0.27, -0.49},
                                   {0.98, 0.6, 0.045, 0.020, 0.020, 0.061, 0.28, -0.09}, {3.01, 0.6, 0.045, 0.020, 0.020, 0.065, 0.2, -0.36},
                                   {1.15, 0.38, 0.042, 0.017, 0.005, 0.080, 0.13, -0.33}, {0.0, 0.65, 0.075, 0.030, 0.010, 0.060},
                                   {2.2, 0.6, 0.030, 0.012, 0.020, 0.026, 0.27, 0.34}};
  static constexpr Leap tuba[] = {{5.0, 0.6, 0.069, 0.030, 0.015, 0.080, 0.12, -0.06}, {2.92, 0.61, 0.019, 0.025, 0.005, 0.044, 0.1, 0.17},
                                  {3.0, 0.5, 0.036, 0.050, 0.009, 0.044, 0.07, 0.27}, {3.0, 0.46, 0.010, 0.017, 0.004, 0.067, 0.14, -0.38},
                                  {2.91, 0.51, 0.062, 0.041, 0.027, 0.080, 0.09, -0.28}, {3.0, 0.52, 0.019, 0.010, 0.007, 0.080, 0.27, 0.3},
                                  {0.67, 0.17, 0.030, 0.010, 0.009, 0.040, 0.16}, {2.36, 0.1, 0.010, 0.006, 0.009, 0.054, 0.11, 0.3},
                                  {1.2, 0.6, 0.060, 0.020, 0.005, 0.040, 0.25, -0.25}, {0.0, 0.34, 0.073, 0.041, 0.004, 0.054}};
  const Instrument& i = *instrument_;
  const bool slides = i.kind == Kind::Slide, isHorn = i.kind == Kind::Horn;
  Change out{false, false, false, {0.0, kSlurEase, kValve, kSlur}, 0.0, kGlide};
  if (held_ < 0) return out;
  const int harmonic = i.harmonic(row), drop = i.route(row), before = i.harmonic(held_), was = i.route(held_);
  const bool rises = note.pitch > heldNote_.pitch, closed = i.stopped(drop), wasClosed = i.stopped(was);
  // A tube that gets longer by a valve glides too, since the two lengths heard at once cancel. One that gets shorter would swell: it fades.
  out.same = harmonic == before && closed == wasClosed && (i.kind == Kind::Valved || i.pressed(drop) == i.pressed(was) || !rises || (isHorn && harmonic > 2));
  if (i.kind != Kind::Valved || harmonic != before) {
    const Leap* leaps = i.kind == Kind::Valved ? valved : slides ? slide : i.kind == Kind::Tuba ? tuba : note.mute != Mute::Open && note.mute != Mute::Stopped ? muted : horn;
    const int size = std::abs(note.pitch - heldNote_.pitch);
    const bool low = std::min(harmonic, before) == 2;
    int which = low && size > kFar ? LowFarUp : low ? LowUp : size <= kStep ? StepUp : Up;
    if (harmonic < before) ++which;                    // the same, downwards
    if (harmonic == before) which = Valve;
    if (isHorn && which == StepDown && harmonic > 3) which = GlideDown, out.gliding = true;
    out.eased = out.same && rises && isHorn;
    if (out.eased) which = Glide;
    if (i.kind == Kind::Tuba && out.same) out.eased = true, which = Glide;
    if (isHorn && wasClosed && !out.same) {
      out.gliding = false;
      leaps = horn;
      which = !closed ? Opened : rises ? StoppedUp : StoppedDown;
    }
    out.leap = leaps[which];
  }
  if (slides) out.travel = std::abs(i.slide(row) - i.slide(held_));
  out.alone = slides && harmonic == before && i.pressed(drop) == i.pressed(was) && out.travel > 0.0;
  const double scale = 1 + kFarPace * std::max(out.travel - kFarSlide, 0.0);
  out.out = kSlideOut * scale, out.in = kSlideIn * scale;
  out.glide = out.eased ? out.leap.tube : out.alone ? out.out + out.in : slides ? kThumbTime + kThumbPace * out.travel : kGlide;
  return out;
}

/// The note that is asked for takes its place.
void Performer::begin() {
  const Instrument& i = *instrument_;
  const Wanted w = wanted_;
  asked_ = false;
  const Way& a = wayOf(w.note.articulation);
  const bool slurred = w.slurred && sounds_, closed = w.note.mute == Mute::Stopped, slides = i.kind == Kind::Slide;
  Change x = change(w.row, w.note);
  const double help = within(i.rise(w.row) / kHelped, 0.2, 1.0);
  const double gained = leant(t_);
  Sound s;
  if (slurred && crosses(w.row)) s.late = -leaning(w.row, kLateShare);
  if (slurred && !slides && w.row != sound_.row) {
    if (!drawn_) draw();
    const Bent b = bent(w.row, w.note, x.same);
    x.glide *= b.pace, x.leap.ease = std::min(x.leap.ease * b.ease, 0.8);
    s.late = b.flat, s.lateTime = kFlatTime;
  }
  drawn_ = false;
  if (!slurred) touches_ = false;
  if (slurred && x.alone) s.out = x.out, s.in = x.in;
  leans_ = false;
  s.note = w.note, s.row = w.row, s.start = t_, s.slurred = slurred;
  if (w.note.approaches()) s.approach = &i.curve(w.row, w.note.articulation == Articulation::Scoop ? Bending::Scoop : Bending::Rip);
  s.lips = x.same && slides ? x.glide : x.same && !x.eased ? kSlur : x.leap.lips;
  if (slurred) {
    s.buzz = x.same ? 0.0 : help * x.leap.buzz * (1 + x.leap.louder * (w.note.layer - 2));
    const int usual = i.row(w.note.pitch, Mute::Open);
    s.buzzTime = std::max(kSlurBuzzTime, kPeriods / i.frequency(usual >= 0 ? usual : w.row));
    const Ease given = easeOf(x);
    s.ease = given.share, s.easeBack = given.back, s.ahead = yields_ ? static_cast<double>(t_ - yieldStart_) / kHopRate : 0.0;
  } else s.buzz = help * a.buzz * strength_, s.buzzTime = kBuzzTime, s.ease = 0.0, s.easeBack = kEaseBack;
  s.frequency = i.frequency(w.row, equal_), s.buzzRise = x.leap.rise, s.buzzLead = x.leap.lead;
  s.push = closed ? 0.0 : help * a.push * strength_, s.weight = closed ? 0.0 : a.weight;
  const double slowest = slides ? kSlowestSlide : i.kind == Kind::Tuba ? kSlowestTuba : kSlowest;
  s.bloom = a.bloom * (i.kind == Kind::Tuba ? kTubaBloom : closed ? kStoppedBloom : 1.0) * within((slowest - i.rise(w.row)) / (slowest - kHelped), 0.0, 1.0) * (2 - strength_);
  yields_ = false;
  double longer = 1.0;
  if (variation_ > 0.0) {                              // no player does the same thing twice
    const auto about = [&](double spread) { return variation_ * spread * within(dice_.bell(), -2, 2); };
    s.louder = about(kLoudSpread), s.sharp = about(kPitchSpread), s.attack = std::exp(about(kTongueSpread)), longer = std::exp(about(kLengthSpread));
    const double urge = std::exp(about(kUrgeSpread));
    s.buzz *= urge, s.push *= urge, s.bloom /= urge;
  }
  double (&c)[kRows][kLargest + 1] = c_.x;
  s.before[0] = ungated_, s.before[1] = c[kLipFrequency][0], s.before[2] = c[kLipOpening][0], s.before[3] = c[kLipMass][0];
  sound_ = s;
  sounds_ = true;
  const int drop = i.route(w.row), was = held_ < 0 ? -1 : i.route(held_);
  if (static_cast<double>(quiet_) > kQuiet * kHopRate || s.approach || held_ < 0) {
    route_[0] = route_[1] = drop;
    shift_.on = false;
  } else if (drop != was || w.note.pitch != heldNote_.pitch) {
    const double old = c[kDelayA + slot_][0];
    slot_ = 1 - slot_;
    route_[slot_] = drop;
    const double lasts = slurred && x.same ? x.glide : slurred ? x.leap.tube : kValve;
    shift_ = {true, t_, std::min(lasts, 0.06), slurred && (x.same || x.gliding) ? lasts : 0.0, old, s.out, s.in};
  } else sound_.late = gained;                         // the same note again
  moveNoises(was, drop, x.travel, slurred ? x.glide : kValve);
  held_ = w.row, heldNote_ = w.note;
  rides_ = false;                                      // the wheel now starts from another place
  if (const double lasts = fixedLength(w.note.articulation); lasts > 0.0) close(std::max(t_ + static_cast<long long>(lasts * longer * kHopRate), least()), a.release);
  else if (w.released) release();
}

// --- noises of the valves and of the slide

void Performer::moveNoises(int was, int now, double travel, double lasts) {
  const Instrument& i = *instrument_;
  int moved = 0;
  if (was >= 0)
    for (unsigned x = i.pressed(was) ^ i.pressed(now); x; x &= x - 1) ++moved;
  if (moved && moveNoise_ > 0.0) {                     // a knock: three modes that die away
    constexpr double modes[3][3] = {{430, 0.007, 1.0}, {1150, 0.005, 0.6}, {2700, 0.002, 0.5}};      // Hz, s, level
    double sum = 0.0, y[3][2] = {}, coef[3][2] = {}, detuned[3] = {}, gained[3] = {};
    for (int m = 0; m < 3; ++m) {
      detuned[m] = 1 + 0.05 * dice_.flat();
      const double w = 2 * kPi * modes[m][0] * detuned[m] / kEngineRate, r = std::exp(-1 / (modes[m][1] * kEngineRate));
      gained[m] = modes[m][2] * (1 + 0.3 * dice_.flat());
      coef[m][0] = 2 * r * std::cos(w), coef[m][1] = -r * r;
      y[m][1] = -std::sin(w) / r;                      // values at 0 and one sample before
    }
    // The level is that of the first 10 ms.
    const int first = static_cast<int>(0.01 * kEngineRate);
    for (int t = 0; t < first; ++t) {
      double x = 0.0;
      for (int m = 0; m < 3; ++m) {
        x += gained[m] * y[m][0];
        const double next = coef[m][0] * y[m][0] + coef[m][1] * y[m][1];
        y[m][1] = y[m][0], y[m][0] = next;
      }
      x *= std::min(1.0, t / (0.0005 * kEngineRate));
      sum += x * x;
    }
    brass_.knock(moveNoise_ * kReference * std::pow(10.0, i.valveNoise / 20) * std::sqrt(moved * first / sum), detuned, gained);
    noisy_ = std::max(noisy_, static_cast<int>((0.04 + kValve) * kEngineRate));
  }
  if (travel > 0.0 && moveNoise_ > 0.0) {              // metal on metal: a soft noise that follows the speed of the slide
    lasts = std::max(lasts, 0.08);
    brass_.slide(moveNoise_ * kReference * std::pow(10.0, i.slideNoise / 20) * std::min(travel / 2 / lasts / kFast, 1.5), lasts);
    noisy_ = std::max(noisy_, static_cast<int>(lasts * kEngineRate));
  }
}

Performer::Wheel Performer::wheel(int row, double layer, double cents) const {
  const Instrument& i = *instrument_;
  const bool slides = i.kind == Kind::Slide;
  const double harmonic = i.harmonic(row), whole = harmonic * kSoundSpeed / (2 * i.frequency(row, 0.0));
  const double slid = slides ? within(cents, 1200 * std::log2(whole / (whole + i.slideLength() - i.slide(row))), 1200 * std::log2(whole / (whole - i.slide(row)))) : 0.0;
  const double lips = cents - slid, step = 1200 * std::log2((harmonic + 1) / harmonic);
  const bool down = lips < 0;
  const double off = within(lips * (down ? kOffDown : kOffUp) * std::pow(std::min(harmonic / 4, 1.0), 1.5), -kMostDown * step, i.kind == Kind::Horn ? 0.0 : kMostUp * step);
  const double lost = (down ? kSoftDown : kSoftUp) * std::abs(lips) / 100 * within(layer / 2, kSoftLeast, 1);
  return {cents - (kPull + kPullLow / harmonic) * off, off, std::min(lost, kSoftMost * std::max(layer, 0.0)), whole * (std::exp2(-slid / 1200) - 1)};
}

/// The noise of a slide that the wheel moves, for the block.
void Performer::breeze(double travel, int n) {
  speed_[1] = rides_ ? std::min(std::abs(travel - travel_) / 2 / (n / kHopRate) / kFast, 1.5) : 0.0;
  rides_ = true, travel_ = travel;
}

// --- sound

void Performer::run(double* ahead, int hops, double* behind) {
  const auto after = [](double x) { return static_cast<long long>(std::ceil(x)); };
  for (int done = 0; done < hops;) {
    if (sounds_ && sound_.stopping && static_cast<double>(t_) >= static_cast<double>(sound_.stop) + sound_.release * kHopRate) sounds_ = false;
    if (shift_.on && static_cast<double>(t_ - shift_.start) >= std::max(shift_.fade, shift_.glide) * kHopRate) shift_.on = false;
    // A tube that fades from one length to another cannot start for a third one. One that glides can.
    if (asked_ && t_ >= wanted_.at && (!shift_.on || static_cast<double>(t_ - shift_.start) >= shift_.fade * kHopRate)) begin();
    long long n = std::min(hops - done, kLargest);
    const auto end = [&n](long long x) { if (x > 0) n = std::min(n, x); };
    if (asked_) end(wanted_.at > t_ ? wanted_.at - t_ : 4);
    if (sounds_ && sound_.stopping) end(after(static_cast<double>(sound_.stop) + sound_.release * kHopRate) - t_);
    if (shift_.on) {
      end(after(shift_.fade * kHopRate) - t_ + shift_.start);
      end(after(shift_.glide * kHopRate) - t_ + shift_.start);
    }
    block(ahead + done * kHop, behind ? behind + done * kHop : nullptr, static_cast<int>(n));
    t_ += n;
    done += static_cast<int>(n);
  }
}

/// A control along the block.
void Performer::ramp(Control what, int n, double* along) {
  const auto k = static_cast<std::size_t>(what);
  const double a = at_[k], want = want_[k];
  if (a == want) {
    if (along) std::fill(along, along + n, a);
    return;
  }
  const double b = a + (want - a) * (1 - std::exp(-n / kHopRate / smoothing(what)));
  at_[k] = std::abs(b - want) > 1e-4 ? b : want;
  if (along)
    for (int j = 0; j < n; ++j) along[j] = a + (b - a) * (j + 1) / n;
}

void Performer::block(double* ahead, double* behind, int n) {
  double (&c)[kRows][kLargest + 1] = c_.x;
  for (auto& row : c) std::fill(row + 1, row + n + 1, row[0]);
  bool rest = false;
  if (!sounds_) {
    std::fill(c[kMouth] + 1, c[kMouth] + n + 1, 0.0);
    std::fill(c[kBuzz] + 1, c[kBuzz] + n + 1, 0.0);
    quiet_ += n;
    for (int k = 0; k < kControls; ++k) ramp(static_cast<Control>(k), n, nullptr);
    rest = static_cast<double>(quiet_) > kAsleep * kHopRate;
    if (rest && static_cast<double>(quiet_ - n) <= kAsleep * kHopRate) {
      brass_.reset();
    }
  } else {
    quiet_ = 0;
    controls(n);
  }
  std::fill(c[kBreathNoise] + 1, c[kBreathNoise] + n + 1, instrument_->breathNoise * breathNoise_);
  const double metal = moveNoise_ * kReference * std::pow(10.0, instrument_->slideNoise / 20);
  brass_.breeze(metal * speed_[0], metal * speed_[1]);
  speed_[0] = speed_[1], speed_[1] = 0.0;
  if (rest && !noisy_) {
    std::fill(ahead, ahead + n * kHop, 0.0);
    if (behind) std::fill(behind, behind + n * kHop, 0.0);
  } else {
    brass_.brightness(within(2 * at_[static_cast<int>(Control::Brightness)] - 1 + person_.brightness, -1, 1));
    brass_.radius(instrument_->radius(heardMute()));
    brass_.process(ahead, behind, c_, route_, n);
  }
  noisy_ = std::max(0, noisy_ - n * kHop);
  for (auto& row : c) row[0] = row[n];
}

/// Fills the columns after the first one.
void Performer::controls(int n) {
  Sound& s = sound_;
  const Instrument& i = *instrument_;
  const Way& a = wayOf(s.note.articulation);
  double (&c)[kRows][kLargest + 1] = c_.x;
  double breath[kLargest], vibrato[kLargest], automatic[kLargest], rate[kLargest], bend[kLargest], hand[kLargest] = {};
  ramp(Control::Breath, n, breath);
  ramp(Control::Vibrato, n, vibrato);
  ramp(Control::AutoVibrato, n, automatic);
  ramp(Control::VibratoRate, n, rate);
  ramp(Control::Brightness, n, nullptr);
  ramp(Control::Bend, n, bend);
  if (s.note.mute == Mute::Plunger) ramp(Control::Hand, n, hand);
  // A curve of pitch, at the start or at the end.
  double leaves[kLargest] = {}, tubes[2][kLargest] = {}, other[kLargest] = {}, lost[kLargest] = {}, helped[kLargest] = {};
  bool turning = false, bends = false;
  for (const bool end : {false, true}) {
    const Curve* curve = end ? s.leave : s.approach;
    if (!curve) continue;
    const long long first = t_ + 1 - (end ? s.left : s.start), size = curve->size();
    if (first + n - 1 < 0 || (!end && first >= size)) continue;
    turning = curve->turns;
    bends = false;
    for (int j = 0; j < n; ++j) {
      const bool here = first + j >= 0 && (end || first + j < size);
      const auto k = static_cast<std::size_t>(std::min(std::max(first + j, 0ll), size - 1));
      leaves[j] = here ? curve->bend[k] : 0.0, other[j] = here ? curve->other[k] : 0.0, lost[j] = here ? curve->lost[k] : 0.0, helped[j] = here ? curve->buzz[k] : 0.0;
      for (int m = 0; m < 2; ++m) tubes[m][j] = here ? curve->tubes[m][k] : 0.0;
      bends = bends || leaves[j] != 0.0;
    }
  }
  const bool sliding = s.slurred && static_cast<double>(t_ + 1 - s.start) / kHopRate <= s.lips;
  const int mine = kDelayA + slot_, theirs = kDelayA + 1 - slot_, places = i.places() - 1;
  if (!shift_.on) route_[1 - slot_] = route_[slot_];
  if (t_ == s.start) c[kBuzz][0] = 0.0, c[kBuzzFrequency][0] = s.frequency, c[kBuzzLead][0] = s.buzzLead;       // the kernel then looks where the lips are
  const double waver = i.kind == Kind::Slide ? kSlideWaver : 1.0, whole = i.harmonic(s.row) * kEngineRate / i.frequency(s.row, 0.0);
  for (int j = 0; j < n; ++j) {
    const long long t = t_ + j + 1;
    const double since = static_cast<double>(t - s.start) / kHopRate;
    const auto look = static_cast<std::size_t>((t + offset_) % Life::kSize);
    double layer = layerOf(breath[j]);
    // An accent is louder, but never makes a sound of no breath.
    layer += (a.layers + person_.loudness + s.louder) * within(1 + layer, 0, 1);
    // Vibrato.
    double depth = kDeepest * vibrato[j];
    if (automatic[j] != 0.0) depth = std::max(depth, kAutomatic * automatic[j] * smooth((since - 0.3) / 0.35));
    phase_ += kVibratoHz * person_.vibratoRate * std::exp2(rate[j] - 0.5) * life_.pace[look] / kHopRate;
    const double wave = depth * person_.vibratoDepth * std::sin(2 * kPi * (phase_ + person_.phase));
    const double cents = person_.tuning + s.sharp + waver * life_.waver[look] + wave;
    const Wheel turned = bend[j] == 0.0 ? Wheel{} : wheel(s.row, layer, 100 * bend[j]);
    const double place = s.note.mute == Mute::Plunger ? hand[j] * places : 0.0;
    auto x = i.target(s.row, layer - turned.lost - lost[j], cents + turned.cents, place, bends, leaves[j], tubes[0][j], equal_, turned.off);
    if (j == n - 1 && i.kind == Kind::Slide && (bend[0] != 0.0 || bend[j] != 0.0)) breeze(turned.travel, n);
    if (s.late != 0.0 || leans_) {
      const double off = s.late * std::exp(-since / s.lateTime) + leant(t);
      x.delay += off, x.frequency /= 1 + off / whole;
    }
    if (sliding) {
      const double y = s.out > 0.0 ? slidePath(since - s.out, s.out, s.in) : smooth(since / s.lips);
      const auto go = [y](double from, double to) { return std::exp((1 - y) * std::log(std::max(from, 1e-9)) + y * std::log(to)); };
      x.frequency = go(s.before[1], x.frequency), x.opening = go(s.before[2], x.opening), x.mass = go(s.before[3], x.mass);
      x.pressure = s.before[0] + y * (x.pressure - s.before[0]);
    }
    ungated_ = x.pressure;
    // Tongue, and buzz of the lips.
    const double frequency = s.frequency * (leaves[j] == 0.0 ? 1.0 : std::exp2(leaves[j] / 12));
    s.turns += frequency / kHopRate;
    double buzz = s.buzz * std::exp(-since / s.buzzTime), gate;
    if (s.slurred) {
      c[kBuzz][j + 1] = buzz * smooth(since / s.buzzRise), c[kBuzzFrequency][j + 1] = frequency, c[kBuzzLead][j + 1] = s.buzzLead;
      buzz = 0.0;
      gate = easing(since, s.ease, s.easeBack, s.ahead);
      if (s.out > 0.0) gate *= lightTongue(since - s.out + kTouchAhead);
    } else c[kBuzz][j + 1] = 0.0, gate = smooth(since / (a.attack * s.attack)) * (1 + s.weight * (1 - 0.1 * s.note.layer) + s.push * (1 - 0.15 * s.note.layer) * std::exp(-since / kPushTime) -
                                                                                              s.bloom * std::exp(-since / kBloomTime));
    if (yields_) gate *= easing(static_cast<double>(t - yieldStart_) / kHopRate - kLeanTime, yield_.share, yield_.back, kLeanTime);
    if (touches_) gate *= lightTongue(static_cast<double>(t - touchAt_) / kHopRate, touch_, bendsOf(i.kind).into, bendsOf(i.kind).out);
    if (s.stopping) gate *= 1 - smooth(static_cast<double>(t - s.stop) / kHopRate / s.release);
    if (s.note.articulation == Articulation::Flutter) {
      const auto k = static_cast<std::size_t>((t - s.start + offset_) % Life::kSize);
      const double strength = life_.strength[k] * smooth(since / kFlutterTime);
      gate *= (1 + kFlutterPush * strength) * (1 - strength * life_.beat[k]);
    }
    const int k = j + 1;
    c[kMouth][k] = x.pressure * gate * life_.gusts[look] * (wave == 0.0 ? 1.0 : std::pow(10.0, wave / 1000));
    c[kLipFrequency][k] = x.frequency, c[kLipMass][k] = x.mass;
    c[kLipOpening][k] = x.opening * (1 + std::max(buzz, helped[j]) * std::sin(2 * kPi * s.turns));
    // Lengths of the two slots, and which one is heard.
    c[mine][k] = x.delay, c[kPlaceA + slot_][k] = place;
    double share = 1.0;
    if (shift_.on) {
      const double went = static_cast<double>(t - shift_.start) / kHopRate;
      if (shift_.glide > 0.0) {                        // the lips hold the harmonic: two lengths at once would stop it
        const double y = shift_.out > 0.0 ? slidePath(went - shift_.out, shift_.out, shift_.in) : smooth(went / shift_.glide);
        c[mine][k] = c[theirs][k] = std::exp((1 - y) * std::log(shift_.old) + y * std::log(x.delay));
      }
      share = smooth(went / shift_.fade);
    } else {
      c[kPlaceA + 1 - slot_][k] = place;
      if (turning) {
        c[theirs][k] = within(x.delay - tubes[0][j] + tubes[1][j], kShortest, kLongest);
        share = 1 - other[j];
      }
    }
    c[kFade][k] = slot_ ? share : 1 - share;
  }
  phase_ -= std::floor(phase_);
  s.turns -= std::floor(s.turns);
}

}  // namespace vibebrass
