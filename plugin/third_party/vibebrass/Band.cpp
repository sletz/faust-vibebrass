#include "Band.h"

#include <algorithm>
#include <chrono>
#include <limits>
#include <utility>

#include "Denormals.h"

namespace vibebrass {

namespace {

constexpr double kFull = 0.2;                          // rms of a note of 104 dB at 1 m, of full scale: its peaks are four to five times higher, and bend a little
constexpr double kLoudest = 104.0;                     // the same for all the instruments: their balance is that of the real ones
constexpr double kKnee = 0.7;                          // of full scale: above it the output bends instead of being cut

void bendPeaks(double* x, int frames) {
  for (int i = 0; i < frames; ++i)
    if (const double size = std::abs(x[i]); size > kKnee) x[i] = std::copysign(kKnee + (1.0 - kKnee) * std::tanh((size - kKnee) / (1.0 - kKnee)), x[i]);
}

bool controlOf(Each x, Control& what) {
  switch (x) {
    case Each::Breath: what = Control::Breath; return true;
    case Each::Vibrato: what = Control::Vibrato; return true;
    case Each::AutoVibrato: what = Control::AutoVibrato; return true;
    case Each::VibratoRate: what = Control::VibratoRate; return true;
    case Each::Brightness: what = Control::Brightness; return true;
    case Each::Hand: what = Control::Hand; return true;
    default: return false;
  }
}

std::vector<std::shared_ptr<const Instrument>> present(const Cast& cast) {
  std::vector<std::shared_ptr<const Instrument>> out;
  for (const auto& x : cast)
    if (x) out.push_back(x);
  return out;
}
/// Samples of the engine for a block of the host, at the most.
int atOnce(double rate, int longest) { return static_cast<int>(std::ceil(longest * kEngineRate / rate)) + 256; }
std::vector<Kind> kinds(const std::vector<std::shared_ptr<const Instrument>>& all) {
  std::vector<Kind> out;
  for (const auto& x : all) out.push_back(x->kind);
  return out;
}

}  // namespace

Band::Stage::Stage(const Cast& cast, double rate, int longest, const Scene& scene)
    : instruments(present(cast)), ensemble(instruments, rate, atOnce(rate, longest)), placement(kinds(instruments), atOnce(rate, longest)),
      resamplers{Resampler(kEngineRate, rate, longest), Resampler(kEngineRate, rate, longest)}, left(static_cast<std::size_t>(longest)),
      right(static_cast<std::size_t>(longest)) {
  for (int k = 0; k < kChairs; ++k)
    if (cast[static_cast<std::size_t>(k)]) chairs.push_back(k);
  for (const auto& i : instruments) switches.emplace_back(*i);
  for (auto& row : given) row.fill(std::numeric_limits<double>::quiet_NaN());
  placement.set(scene, true);
}

Band::Band() {
  for (int k = 0; k < kSettings; ++k) values_[static_cast<std::size_t>(k)].store(rangeOf(k).usual);
  for (auto& x : moved_) x.store(false);
  for (auto& x : playingNote_) x.store(-1);
  messages_.reserve(4096);
}

Band::~Band() {
  delete next_.load();
  delete done_.load();
  delete playing_;
}

// --- main

std::unique_ptr<Band::Stage> Band::make(const Cast& cast, double rate, int longest, const Scene& scene) {
  if (std::none_of(cast.begin(), cast.end(), [](const auto& x) { return x != nullptr; })) return nullptr;
  return std::make_unique<Stage>(cast, rate, longest, scene);
}

void Band::replace(std::unique_ptr<Stage> stage) {
  latency_.store(stage ? static_cast<int>(std::lround(stage->resamplers[0].delay() * rate_)) : 0);
  newest_ = stage.get();
  silence_.store(!stage);
  delete next_.exchange(stage.release());              // one that the audio thread has not taken yet never plays
}

void Band::use(const Cast& cast) {
  const std::lock_guard<std::mutex> turn(main_);
  std::unique_ptr<Stage> stage;
  if (longest_ > 0) stage = make(cast, rate_, longest_, scene());
  cast_ = cast;
  replace(std::move(stage));
}

Cast Band::cast() const {
  const std::lock_guard<std::mutex> turn(main_);
  return cast_;
}

void Band::prepare(double rate, int longest) {
  const std::lock_guard<std::mutex> turn(main_);
  longest = std::max(longest, 16);
  if (rate == rate_ && longest == longest_) {
    stop();
    return;
  }
  auto stage = make(cast_, rate, longest, scene());
  rate_ = rate;
  longest_ = longest;
  delete std::exchange(playing_, nullptr);             // made for other blocks; no block is running
  delete done_.exchange(nullptr);
  messages_.clear();
  replace(std::move(stage));
}

void Band::refresh() {
  delete done_.exchange(nullptr);
  const std::lock_guard<std::mutex> turn(main_);
  if (!newest_) return;
  newest_->placement.set(scene());
  newest_->placement.tidy();
}

// --- any thread

void Band::set(int setting, double x) {
  const Range r = rangeOf(setting);
  x = within(x, r.low, r.high);
  values_[static_cast<std::size_t>(setting)].store(r.whole ? std::round(x) : x);
}

Scene Band::scene() const {
  Scene s;
  s.hall = static_cast<Hall>(static_cast<int>(get(Whole::Hall)));
  s.array = static_cast<Array>(static_cast<int>(get(Whole::Array)));
  s.back = get(Whole::ArrayBack);
  s.height = get(Whole::ArrayHeight);
  s.layout = static_cast<Layout>(static_cast<int>(get(Whole::Layout)));
  s.spacing = get(Whole::Spacing);
  return s;
}

// --- audio

void Band::midi(int offset, int status, int first, int second) {
  assignments_.hear(status, first);
  if (messages_.size() < messages_.capacity()) messages_.push_back({offset, status, first, second});
}

void Band::moveTo(int setting, double x) {
  set(setting, x);
  moved_[static_cast<std::size_t>(setting)].store(true);
}

/// Hands a setting to its musician.
void Band::give(Stage& stage, int who, int offset, Each what, double x) {
  stage.given[static_cast<std::size_t>(who)][static_cast<std::size_t>(what)] = x;
  Control control;
  if (controlOf(what, control)) stage.ensemble.send(who, offset, vibebrass::control(control, x));
  else if (what == Each::Level) stage.ensemble.setLevel(who, decibels(x));
  else if (what == Each::Articulation) stage.ensemble.send(who, offset, articulation(static_cast<Articulation>(static_cast<int>(x))));
  else if (what == Each::Mute) {
    const auto chosen = static_cast<Mute>(static_cast<int>(x));
    stage.ensemble.send(who, offset, mute(stage.instruments[static_cast<std::size_t>(who)]->has(chosen) ? chosen : Mute::Open));
  }
}

/// Who listens to a channel, one bit each. In unison, everyone listens to that of the first musician.
unsigned Band::listeners(const Stage& stage, int channel) const {
  const auto hears = [&](int who) {
    const int own = static_cast<int>(get(stage.chairs[static_cast<std::size_t>(who)], Each::Channel));
    return own == 0 || own == channel;
  };
  if (get(Whole::Unison) > 0.5) return hears(0) ? (1u << stage.size()) - 1 : 0u;
  unsigned out = 0;
  for (int k = 0; k < stage.size(); ++k) out |= hears(k) ? 1u << k : 0u;
  return out;
}

void Band::controller(Stage& stage, const Message& m, unsigned who) {
  const auto each = [&](Each what, double x) {
    for (int k = 0; k < stage.size(); ++k)
      if (who >> k & 1u) {
        const int setting = number(stage.chairs[static_cast<std::size_t>(k)], what);
        moveTo(setting, x);
        give(stage, k, m.offset, what, get(setting));
      }
  };
  if (m.first == Assignments::kReset) {
    for (int k = 0; k < stage.size(); ++k)
      if (who >> k & 1u) stage.ensemble.send(k, m.offset, vibebrass::control(Control::Bend, 0.0));
    each(Each::Breath, kMediumBreath);
    each(Each::Vibrato, 0.0);
    return;
  }
  bool chosen = false;                                 // a controller that was given to a setting has lost its usual meaning
  for (int k = 0; k < kMovable; ++k) chosen = chosen || assignments_.of(k) == m.first;
  const double x = m.second / 127.0;
  for (int k = 0; k < kMovable; ++k) {
    if (chosen ? assignments_.of(k) != m.first : assignments_.of(k) != Assignments::kUsual || usualController(k) != m.first) continue;
    const Range r = k < kEach ? kEachRange[k] : kWholeRange[k - kEach];
    const double value = r.whole ? r.low + std::min(std::floor(x * (r.high - r.low + 1)), r.high - r.low) : r.low + x * (r.high - r.low);
    if (k >= kEach) moveTo(number(static_cast<Whole>(k - kEach)), value);
    else if (static_cast<Each>(k) == Each::Level) each(Each::Level, m.second ? std::max(40.0 * std::log10(m.second / 100.0), kSilence) : kSilence);
    else if (static_cast<Each>(k) != Each::Channel) each(static_cast<Each>(k), value);
  }
}

void Band::read(Stage& stage, const Message& m) {
  const int kind = m.status & 0xF0;
  const unsigned who = listeners(stage, (m.status & 0x0F) + 1);
  if (kind == 0xB0 && m.first < Assignments::kSoundOff) return controller(stage, m, who);       // a setting of all can be moved from any channel
  if (!who) return;
  if (kind == 0xE0) {
    const int value = (m.first | m.second << 7) - 8192;
    for (int k = 0; k < stage.size(); ++k)
      if (who >> k & 1u) stage.ensemble.send(k, m.offset, vibebrass::control(Control::Bend, get(Whole::BendRange) * value / (value > 0 ? 8191.0 : 8192.0)));
    return;
  }
  if (kind == 0xB0) {
    if (m.first == Assignments::kReset) controller(stage, m, who);
    else if (m.first == Assignments::kSoundOff || m.first >= Assignments::kNotesOff)
      for (int k = 0; k < stage.size(); ++k)
        if (who >> k & 1u) stage.ensemble.send(k, m.offset, panic());
    return;
  }
  if (kind != 0x90 && kind != 0x80) return;
  const bool on = kind == 0x90 && m.second > 0, unison = get(Whole::Unison) > 0.5;
  unsigned players = who;
  for (int k = 0; k < stage.size(); ++k) {
    if (!(who >> k & 1u)) continue;
    const Switches& s = stage.switches[unison ? 0 : static_cast<std::size_t>(k)];               // in unison, those of the first musician
    if (!s.has(m.first)) continue;
    players &= ~(1u << k);
    Articulation way;
    Mute mute;
    const bool isWay = s.chooses(m.first, way), isMute = s.chooses(m.first, mute);
    if (!on || (isMute && !stage.instruments[static_cast<std::size_t>(k)]->has(mute))) continue;
    const Each what = isWay ? Each::Articulation : Each::Mute;
    const int setting = number(stage.chairs[static_cast<std::size_t>(k)], what);
    moveTo(setting, isWay ? static_cast<int>(way) : static_cast<int>(mute));
    give(stage, k, m.offset, what, get(setting));
  }
  if (players) stage.ensemble.key(players, m.offset, m.first, on ? m.second : 0, unison);
}

/// What changed since the last block, then the MIDI messages of this one.
void Band::feed(Stage& stage) {
  std::array<int, static_cast<std::size_t>(kChairs) + 1> heard{};
  int groups[kChairs] = {};
  for (int k = 0; k < stage.size(); ++k) heard[static_cast<std::size_t>(k)] = static_cast<int>(get(stage.chairs[static_cast<std::size_t>(k)], Each::Channel));
  heard[kChairs] = get(Whole::Unison) > 0.5;
  if (heard != heard_) stage.ensemble.panic();         // the keys that are down would go up on another channel
  heard_ = heard;
  for (int k = 0; k < stage.size(); ++k) groups[k] = heard[kChairs] ? 0 : heard[static_cast<std::size_t>(k)];
  stage.ensemble.setGroups(groups);
  stage.ensemble.setHuman(get(Whole::Human));
  stage.ensemble.setVariation(get(Whole::Variation));
  stage.ensemble.setEqual(get(Whole::Equal));
  stage.ensemble.setNoise(decibels(get(Whole::Noise)));
  for (int k = 0; k < stage.size(); ++k)
    for (int x = 1; x < kEach; ++x)
      if (const double value = get(stage.chairs[static_cast<std::size_t>(k)], static_cast<Each>(x)); value != stage.given[static_cast<std::size_t>(k)][static_cast<std::size_t>(x)])
        give(stage, k, 0, static_cast<Each>(x), value);
  for (const Message& m : messages_) read(stage, m);
  messages_.clear();
}

/// The musicians, then the room, then the volume.
void Band::sound(Stage& stage, double* left, double* right, int frames, double from, double to) {
  const int samples = stage.resamplers[0].need(frames);
  stage.ensemble.render(samples, frames);
  stage.placement.process(stage.ensemble.out(), stage.resamplers[0].room(), stage.resamplers[1].room(), samples, decibels(get(Whole::RoomLevel)));
  stage.resamplers[0].give(samples, frames, left);
  stage.resamplers[1].give(samples, frames, right);
  const double gain = kFull / (2e-5 * std::pow(10.0, kLoudest / 20)) / std::sqrt(static_cast<double>(stage.size())), step = (to - from) / std::max(1, frames - 1);
  for (double* x : {left, right}) {
    for (int i = 0; i < frames; ++i) x[i] *= gain * (from + step * i);
    bendPeaks(x, frames);
  }
}

void Band::render(Stage& stage, double* left, double* right, int frames) {
  using Clock = std::chrono::steady_clock;
  const auto begin = Clock::now();
  const NoDenormals guard;
  const double level = get(Whole::Volume), gain = level <= kWholeRange[0].low ? 0.0 : std::pow(10.0, level / 20.0);
  sound(stage, left, right, frames, reached_ < 0.0 ? gain : reached_, gain);
  reached_ = gain;
  const double took = std::chrono::duration<double>(Clock::now() - begin).count() * rate_ / frames;
  smoothLoad_ += std::min(1.0, frames / (0.2 * rate_)) * (took - smoothLoad_);
  load_.store(smoothLoad_);
  faults_.store(stage.ensemble.faults());
  for (int k = 0; k < stage.size(); ++k) {
    const Musician& who = stage.ensemble.musician(k);
    const int chair = stage.chairs[static_cast<std::size_t>(k)];
    playingNote_[static_cast<std::size_t>(chair)].store(who.performer().playing());
    if (int& known = stage.refused[static_cast<std::size_t>(k)]; who.refused != known) {
      refusedNote_.store(who.lastRefused);
      refusedBy_.store(chair);
      refused_.fetch_add(who.refused - known);
      known = who.refused;
    }
  }
}

void Band::process(double* left, double* right, int frames) {
  if (frames <= 0) return;
  std::fill(left, left + frames, 0.0);
  std::fill(right, right + frames, 0.0);
  if (longest_ <= 0) return;
  if (frames > longest_) {                             // more than the host said: in pieces
    for (Message& m : messages_) m.offset = std::min(m.offset, longest_ - 1);
    for (int at = 0; at < frames; at += longest_) process(left + at, right + at, std::min(longest_, frames - at));
    return;
  }
  if (offline_.load()) refresh();                      // there is time, and what is written must follow the automation
  Stage* leaving = nullptr;
  if (!done_.load() && (next_.load() || (silence_.load() && playing_))) {      // else the one before is still to be cleared away
    leaving = playing_;
    playing_ = next_.exchange(nullptr);
    for (auto& x : playingNote_) x.store(-1);
  }
  if (stop_.exchange(false) && playing_) playing_->ensemble.panic();
  if (playing_) {
    feed(*playing_);
    render(*playing_, left, right, frames);
  } else messages_.clear();
  if (leaving) {                                       // fades out while the new one starts
    const NoDenormals guard;
    const double level = std::max(0.0, reached_);
    sound(*leaving, leaving->left.data(), leaving->right.data(), frames, level, level);
    for (int i = 0; i < frames; ++i) {
      const double x = 1.0 - (i + 1.0) / frames;
      left[i] += x * leaving->left[static_cast<std::size_t>(i)];
      right[i] += x * leaving->right[static_cast<std::size_t>(i)];
    }
    done_.store(leaving);
  }
  if (!playing_) load_.store(smoothLoad_ = 0.0);
}

}  // namespace vibebrass
