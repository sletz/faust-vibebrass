#include "Instrument.h"

#include <cmath>
#include <stdexcept>

namespace vibebrass {

namespace {

constexpr double kReference = 233.08;                  // Hz, of the mass of the lips
// See python/vibebrass/performance/player.py.
constexpr double kChange = 0.012, kHold = 0.03, kApproach = 0.07, kApproachPace = 0.015, kLeave = 0.16, kLeavePace = 0.030;      // s
constexpr double kFading = 0.25, kMostFading = 2.5, kSofter = 0.12, kMostSofter = 1.5;           // dynamics
constexpr double kHalfValve = 2.0, kRipping = 3.0, kSpare = 5.0;       // semitones
constexpr double kNearest = 40.0;                      // samples
constexpr double kLeaveBuzz = 0.4, kApproachBuzz = 1.0, kHornApproachBuzz = 1.8;
constexpr double kNoteLasts = 10.0;                    // s: the curves are those of a long note

/// The dynamics are 0 to 4, one apart.
double between(const double (&y)[kLayers], double layer) {
  if (layer <= 0) return y[0];
  if (layer >= kLayers - 1) return y[kLayers - 1];
  const int k = static_cast<int>(layer);
  return y[k] + (y[k + 1] - y[k]) * (layer - k);
}

[[noreturn]] void wrong(const char* what) { throw std::runtime_error(std::string("this file is not complete (") + what + "): export the instrument again"); }

}  // namespace

const char* nameOf(Articulation x) {
  constexpr const char* names[] = {"normal", "tenuto", "accent", "staccato", "staccatissimo", "flutter", "scoop", "rip", "fall", "doit"};
  return names[static_cast<int>(x)];
}
const char* nameOf(Mute x) {
  constexpr const char* names[] = {"open", "straight", "cup", "harmon", "plunger", "stopped"};
  return names[static_cast<int>(x)];
}

Lips::Setting Lips::at(double f, double pressure, double layer, double lift) const {
  const double own = f * (lift + soft + (loud - soft) * layer / (kLayers - 1)), heavy = mass * std::pow(kReference / f, slope), w = 2 * kPi * own;
  return {own, tension * pressure / (heavy * w * w), heavy};
}

Instrument::Instrument(std::shared_ptr<const InstrumentFile> file) {
  if (!file || !file->loaded()) throw std::runtime_error(file ? file->error() : "no file");
  const InstrumentFile& f = *file;
  const auto numbers = [&](const char* what, std::size_t size = 0) {
    const auto x = f.numbers(what);
    if (!x || !x.size() || (size && x.size() != size)) wrong(what);
    return x;
  };
  const auto integers = [&](const char* what, std::size_t size = 0) {
    const auto x = f.integers(what);
    if (!x || !x.size() || (size && x.size() != size)) wrong(what);
    return x;
  };
  if (f.number("fs") != kEngineRate || f.number("hop") != kHop || f.number("segments") != kSegments)
    throw std::runtime_error("this file was made for another engine: export the instrument again");
  if (!f.has("play/lips")) throw std::runtime_error("this file was made before the plug-in existed: export the instrument again");
  id = std::string(f.text("id"));
  name = std::string(f.text("name"));
  const std::string_view kinds[] = {"valved", "slide", "horn", "tuba"};
  const auto found = std::find(std::begin(kinds), std::end(kinds), f.text("kind"));
  if (found == std::end(kinds)) wrong("kind");
  kind = static_cast<Kind>(found - std::begin(kinds));
  lowest = static_cast<int>(f.number("lowest")), highest = static_cast<int>(f.number("highest"));
  if (lowest < 0 || highest > 127 || lowest > highest) wrong("lowest");
  loudest = f.number("play/loudest_db", 104.0);
  breathNoise = f.number("play/breath_noise");
  valveNoise = f.number("play/valve_noise_db");
  slideNoise = f.number("play/slide_noise_db");
  unaided = f.number("play/unaided", 0.7);
  const auto l = numbers("play/lips");
  if (l.size() != 7 && l.size() != 8) wrong("play/lips");
  lips = {l[0], l[1], l[2], l[3], l[4], l[5], l[6], l.size() == 8 ? l[7] : 0.0};         // files of before the round lips have 7

  // The way back in the tube.
  const auto delays = numbers("air/delays");
  const std::size_t routes = delays.size();
  delay_.assign(delays.begin(), delays.end());

  // Tube without a mute.
  const auto added = numbers("play/routes");
  routes_.assign(added.begin(), added.end());
  for (const auto x : integers("play/pressed", routes_.size())) pressed_.push_back(static_cast<unsigned>(x));
  side_ = static_cast<int>(f.number("play/side"));
  slideLength_ = f.number("play/slide_length");
  const auto radii = numbers("play/radius", radius_.size());
  std::copy(radii.begin(), radii.end(), radius_.begin());
  if (side_ < 1 || routes % routes_.size() || (kind != Kind::Slide && routes_.size() % static_cast<std::size_t>(side_))) wrong("play/side");

  // Ways to play.
  const auto notes = integers("notes/note"), mute = integers("notes/mute", notes.size()), fingering = integers("notes/fingering", 2 * notes.size());
  const auto opening = numbers("notes/opening", notes.size()), frequencies = numbers("notes/frequency", 2 * notes.size()), lift = numbers("notes/lift", notes.size());
  const auto pressure = numbers("notes/pressure", kLayers * notes.size()), trim = numbers("notes/trim", kLayers * notes.size()), rise = numbers("notes/rise", kLayers * notes.size());
  const auto stopped = f.integers("notes/stopped");
  const auto slides = f.numbers("notes/slide"), beyond = f.numbers("notes/beyond");
  if (kind == Kind::Slide && (slides.size() != notes.size() || beyond.size() != notes.size())) wrong("notes/slide");
  if (kind == Kind::Horn && stopped.size() != notes.size()) wrong("notes/stopped");
  for (auto& rows : rows_) rows.fill(-1);
  std::vector<int> open;                               // rows that a mute can be added to
  for (std::size_t r = 0; r < notes.size(); ++r) {
    Way w{};
    w.note = static_cast<int>(notes[r]), w.harmonic = static_cast<int>(fingering(r, 0)), w.route = static_cast<int>(fingering(r, 1));
    if (w.note < 0 || w.note > 127 || w.harmonic < 1 || w.route < 0 || static_cast<std::size_t>(w.route) >= routes || mute[r] < 0 || mute[r] > 4) wrong("notes/fingering");
    w.natural = frequencies(r, 0), w.equal = frequencies(r, 1), w.lift = lift[r], w.rise = rise(r, 2);
    w.slide = slides ? slides[r] : 0.0, w.beyond = beyond ? beyond[r] : 0.0;
    w.speaks = true;
    for (std::size_t k = 0; k < kLayers; ++k) {
      w.speaks = w.speaks && pressure(r, k) > 0.0;
      w.trim[k] = trim(r, k);
    }
    for (std::size_t k = 0; k < kLayers; ++k) w.logPressure[k] = w.speaks ? std::log(pressure(r, k)) : 0.0;
    const bool closed = kind == Kind::Horn && stopped[r];
    if (mute[r] == 0) {
      if (bare_ != static_cast<int>(r)) wrong("notes/mute");
      w.bare = bare_++;
      if (!closed) open.push_back(w.bare);
    } else {
      if (open.empty()) wrong("notes/mute");
      w.bare = open[(r - static_cast<std::size_t>(bare_)) % open.size()];
      if (mute[r] == 4 && (r - static_cast<std::size_t>(bare_)) % open.size() == 0) ++openings_;
    }
    if (mute[r] != 4 || opening[r] == 0.0) {           // the first row of a note is its usual one
      int& usual = rows_[closed ? static_cast<std::size_t>(Mute::Stopped) : static_cast<std::size_t>(mute[r])][static_cast<std::size_t>(w.note)];
      if (usual < 0) usual = static_cast<int>(r);
    }
    ways_.push_back(w);
  }
  mutable_ = static_cast<int>(open.size());
  if (!bare_ || (ways_.size() - static_cast<std::size_t>(bare_)) % open.size()) wrong("notes/mute");
  for (int k = 0; k < kMutes; ++k)
    if (std::any_of(rows_[static_cast<std::size_t>(k)].begin(), rows_[static_cast<std::size_t>(k)].end(), [](int r) { return r >= 0; })) mutes.push_back(static_cast<Mute>(k));
  prepareCurves();
}

bool Instrument::has(Mute x) const { return std::find(mutes.begin(), mutes.end(), x) != mutes.end(); }

int Instrument::row(int note, Mute mute) const {
  if (note < lowest || note > highest) return -1;
  const int r = rows_[static_cast<std::size_t>(mute)][static_cast<std::size_t>(note)];
  return r >= 0 && ways_[static_cast<std::size_t>(r)].speaks ? r : -1;
}

double Instrument::frequency(int row, double equal) const {
  const Way& w = ways_[static_cast<std::size_t>(row)];
  return equal == 0.0 ? w.natural : w.natural * std::pow(w.equal / w.natural, equal);
}

Instrument::Target Instrument::plain(const Way& w, double layer, double cents, bool bends, double bend, double tube, double equal, double beyond) const {
  const double loud = within(layer, 0, kLayers - 1), pressure = std::exp(between(w.logPressure, loud)) * within(1 + layer, 0, 1);      // below pp, down to nothing
  const double natural = w.natural, f = (equal == 0.0 ? natural : natural * std::pow(w.equal / natural, equal)) * std::exp2(cents / 1200);
  // The way of the sound is that of the calibrated note, shorter by the change of pitch.
  const double shorter = between(w.trim, loud) + 1200 * std::log2(f / natural);
  const double tubeDelay = delay_[static_cast<std::size_t>(w.route)] + 2 * w.beyond * kEngineRate / kSoundSpeed + w.harmonic * kEngineRate / natural * (std::exp2(-shorter / 1200) - 1);
  const auto s = lips.at(f * std::exp2((bends ? bend / 12 : 0.0) + beyond / 1200), std::max(pressure, 200.0), loud, w.lift);
  return {pressure, s.frequency, s.opening, s.mass, bends ? within(tubeDelay + tube, kShortest, kLongest) : tubeDelay};
}

Instrument::Target Instrument::target(int row, double layer, double cents, double place, bool bends, double bend, double tube, double equal, double beyond) const {
  const Way& w = ways_[static_cast<std::size_t>(row)];
  if (place <= 0.0 || openings_ < 2) return plain(w, layer, cents, bends, bend, tube, equal, beyond);
  const int k = std::min(static_cast<int>(place), static_cast<int>(openings_) - 2);
  const double x = place - k;
  const Target a = plain(ways_[static_cast<std::size_t>(row + k * mutable_)], layer, cents, bends, bend, tube, equal, beyond);
  const Target b = plain(ways_[static_cast<std::size_t>(row + (k + 1) * mutable_)], layer, cents, bends, bend, tube, equal, beyond);
  const auto mix = [x](double p, double q) { return (1 - x) * p + x * q; };
  return {mix(a.pressure, b.pressure), mix(a.frequency, b.frequency), mix(a.opening, b.opening), mix(a.mass, b.mass), mix(a.delay, b.delay)};
}

// --- curves

struct Instrument::Out {
  std::vector<double> bend, tubes[2], heard;
  std::vector<int> changes;
};

/// What the lips and the tube do along a curve that leaves a way, from the note outward.
Instrument::Out Instrument::wayOut(int row, const std::vector<double>& asked) const {
  const Way& w = ways_[static_cast<std::size_t>(row)];
  const int count = static_cast<int>(asked.size()), first = w.harmonic;
  const double perMetre = kEngineRate / kSoundSpeed, whole = first * kEngineRate / w.natural;      // samples, of the harmonics of this tube
  double most = 0.0;
  for (const double b : asked) most = std::max(most, std::abs(b));
  const bool ripped = kind == Kind::Horn && most > kRipping;
  const auto route = static_cast<std::size_t>(w.route) % routes_.size();
  double shortest, longest;
  if (kind == Kind::Slide) {
    shortest = whole - 2 * w.slide * perMetre;
    longest = std::max(whole + 2 * (slideLength_ - w.slide) * perMetre, 1.51 * shortest);        // the lips fill what the slide lacks
  } else {
    const std::size_t side = static_cast<std::size_t>(side_) * (route / static_cast<std::size_t>(side_));
    double least = 1e9, more = -1e9;
    for (std::size_t k = side; k < side + static_cast<std::size_t>(side_); ++k) least = std::min(least, routes_[k] - routes_[route]), more = std::max(more, routes_[k] - routes_[route]);
    shortest = (whole + 2 * least * perMetre) * std::exp2(-kHalfValve / 12), longest = whole + 2 * more * perMetre;
  }
  if (most <= kSpare) {
    shortest = std::max(whole - delay_[route] + kNearest, whole * std::exp2(-kSpare / 12));
    longest = whole * std::exp2(kSpare / 12);
  }
  Out out;
  out.bend = asked;
  if (!ripped)                                         // not below the second harmonic of the whole tube
    for (double& b : out.bend) b = std::max(b, -12 * std::log2(longest / whole * first / 2));
  std::vector<int> harmonics(static_cast<std::size_t>(count));
  std::vector<double> each(harmonics.size());
  int n = first;
  for (std::size_t k = 0; k < harmonics.size(); ++k) {
    const double one = each[k] = whole / first * std::exp2(-out.bend[k] / 12);
    if (ripped) n = std::max(static_cast<int>(std::nearbyint(first * std::exp2(out.bend[k] / 12))), 2);
    else {
      while (n * one > longest && n > 2 && (n - 1) * one >= shortest) --n;
      while (n * one < shortest && (n + 1) * one <= longest) ++n;
    }
    harmonics[k] = n;
    if (k && harmonics[k] != harmonics[k - 1]) out.changes.push_back(static_cast<int>(k));
  }
  for (auto& t : out.tubes) t.assign(harmonics.size(), 0.0);
  out.heard.assign(harmonics.size(), 0.0);
  if (ripped) {
    for (std::size_t k = 0; k < harmonics.size(); ++k) out.bend[k] = 12 * std::log2(static_cast<double>(harmonics[k]) / first);
    return out;
  }
  // Each harmonic has its curve of lengths. They take turns: while one is heard, the other goes from the harmonic before to the next.
  std::vector<int> edges = {0};
  edges.insert(edges.end(), out.changes.begin(), out.changes.end());
  edges.push_back(count);
  const auto length = [&](int harmonic, int k) { return within(harmonic * each[static_cast<std::size_t>(k)], shortest, longest) - whole; };
  for (std::size_t m = 0; m + 1 < edges.size(); ++m) {
    const int a = edges[m], b = edges[m + 1], middle = m && b < count ? (a + b) / 2 : m ? b : a;
    for (int k = a; k < b; ++k) {
      const auto at = static_cast<std::size_t>(k);
      out.tubes[m % 2][at] = length(harmonics[static_cast<std::size_t>(a)], k);
      out.tubes[1 - m % 2][at] = length(k < middle ? harmonics[static_cast<std::size_t>(a - 1)] : harmonics[static_cast<std::size_t>(std::min(b, count - 1))], k);
      out.heard[at] = static_cast<double>(m % 2);
    }
  }
  return out;
}

Curve Instrument::bendingOf(int row, Bending x) const {
  const double semitones = kBendings[static_cast<int>(x)], amount = std::abs(semitones);
  const bool comes = x == Bending::Scoop || x == Bending::Rip;
  const int count = comes ? static_cast<int>((kHold + kApproach + kApproachPace * amount + kChange) * kHopRate) : static_cast<int>((kLeave + kLeavePace * amount + kChange) * kHopRate);
  const auto size = static_cast<std::size_t>(count);
  Curve out;
  for (auto* v : {&out.bend, &out.tubes[0], &out.tubes[1], &out.other, &out.lost, &out.buzz}) v->assign(size, 0.f);
  // Not further than the notes of the instrument.
  const int own = note(row);
  const double far = within(semitones, lowest - own, highest - own);
  if (far == 0.0) return out;
  const double lasts = comes ? std::min(kApproach + kApproachPace * std::abs(far), 0.5 * kNoteLasts) : std::min(kLeave + kLeavePace * std::abs(far), 0.7 * kNoteLasts);
  std::vector<double> curve;
  std::vector<std::size_t> where;                      // from the note outward
  for (int j = 0; j < count; ++j) {
    const int k = comes ? count - 1 - j : j;
    if (comes) {
      const double t = k / kHopRate, left = 1 - smooth((t - kHold) / lasts);
      out.lost[static_cast<std::size_t>(k)] = static_cast<float>(std::min(kSofter * std::abs(far), kMostSofter) * left);
      if (!(t < kHold + lasts + kChange)) continue;
      curve.push_back(far * left);
    } else {
      const double t = kNoteLasts - (count - 1 - k) / kHopRate, done = within((t - kNoteLasts + lasts) / lasts, 0, 1);
      out.lost[static_cast<std::size_t>(k)] = static_cast<float>(std::min(kFading * std::abs(far), kMostFading) * done);
      if (!(t > kNoteLasts - lasts - kChange)) continue;
      curve.push_back(far * std::pow(done, 1.5));
    }
    where.push_back(static_cast<std::size_t>(k));
  }
  Out way = wayOut(row, curve);
  if (!way.changes.empty()) {                          // softened over the time of a change
    const int n = static_cast<int>(kChange * kHopRate), half = n / 2, last = static_cast<int>(curve.size()) - 1;
    std::vector<double> window;
    double sum = 0.0;
    for (int k = 1; k <= n; ++k) window.push_back(0.5 - 0.5 * std::cos(2 * kPi * k / (n + 1))), sum += window.back();
    for (auto* v : {&way.bend, &way.heard}) {
      const auto before = *v;
      for (int k = 0; k <= last; ++k) {
        double y = 0.0;
        for (int j = 0; j < n; ++j) y += window[static_cast<std::size_t>(j)] * before[static_cast<std::size_t>(std::min(last, std::max(0, k - half + j)))];
        (*v)[static_cast<std::size_t>(k)] = y / sum;
      }
    }
  }
  const double buzz = way.changes.empty() ? 0.0 : !comes ? kLeaveBuzz : kind == Kind::Horn ? kHornApproachBuzz : kApproachBuzz;
  for (std::size_t j = 0; j < where.size(); ++j) {
    const std::size_t k = where[j];
    out.bend[k] = static_cast<float>(way.bend[j]);
    for (int m = 0; m < 2; ++m) out.tubes[m][k] = static_cast<float>(way.tubes[m][j]);
    out.other[k] = static_cast<float>(way.heard[j]);
    out.buzz[k] = static_cast<float>(buzz);
    out.turns = out.turns || out.other[k] != 0.f;
  }
  return out;
}

void Instrument::prepareCurves() {
  curves_.resize(static_cast<std::size_t>(bare_));
  for (const Mute m : {Mute::Open, Mute::Stopped})
    for (const int r : rows_[static_cast<std::size_t>(m)])
      if (r >= 0)
        for (int x = 0; x < static_cast<int>(Bending::Count); ++x) curves_[static_cast<std::size_t>(r)][static_cast<std::size_t>(x)] = bendingOf(r, static_cast<Bending>(x));
}

}  // namespace vibebrass
