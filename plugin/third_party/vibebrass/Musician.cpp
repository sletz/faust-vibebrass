#include "Musician.h"

#include <cmath>

namespace vibebrass {

namespace {

constexpr std::size_t kMostEvents = 2048;

Event make(Event::Kind kind, int a = 0, int b = 0, double x = 0.0) { return {kind, a, b, x}; }

}  // namespace

Event noteOn(int note, int velocity) { return make(Event::NoteOn, note, std::min(127, std::max(1, velocity))); }
Event noteOff(int note) { return make(Event::NoteOff, note); }
Event control(Control what, double value) { return make(Event::Control, static_cast<int>(what), 0, what == Control::Bend ? within(value, -12, 12) : within(value, 0, 1)); }
Event articulation(Articulation what) { return make(Event::Articulation, static_cast<int>(what)); }
Event mute(Mute what) { return make(Event::Mute, static_cast<int>(what)); }
Event panic() { return make(Event::Panic); }

Musician::Musician(std::shared_ptr<const Instrument> instrument, double rate, int longest, int seed)
    : performer_(std::move(instrument), seed), rate_(rate), ahead_(static_cast<std::size_t>(longest)), behind_(static_cast<std::size_t>(longest)) {
  queue_.reserve(kMostEvents);
  inbox_.reserve(kMostEvents);
  inboxLater_.reserve(kMostEvents);
}

void Musician::reset() {
  performer_.reset();
  queue_.clear();
  have_ = 0;
}

void Musician::send(int offset, const Event& event, double later) {
  if (inbox_.size() == kMostEvents) return;            // far more than any keyboard sends in a block
  inbox_.push_back({std::max(0, offset), event});
  inboxLater_.push_back(std::max(0.0, later));
}

void Musician::put(long long hop, const Event& event) {
  if (event.kind == Event::Panic)                      // the notes that were still to come do not
    for (Timed& x : queue_)
      if (x.event.kind == Event::NoteOn) x.event.kind = Event::NoteOff;
  if (queue_.size() == kMostEvents) {                  // the first one is played before its time rather than lost
    handle(queue_.back().event);
    queue_.pop_back();
  }
  const auto at = std::lower_bound(queue_.begin(), queue_.end(), hop, [](const Timed& x, long long t) { return x.hop > t; });
  queue_.insert(at, {hop, event});
}

void Musician::handle(const Event& e) {
  switch (e.kind) {
    case Event::NoteOn:
      if (!performer_.noteOn(e.a, e.b)) ++refused, lastRefused = e.a;
      break;
    case Event::NoteOff: performer_.noteOff(e.a); break;
    case Event::Control: performer_.control(static_cast<vibebrass::Control>(e.a), e.x); break;
    case Event::Articulation: performer_.articulate(static_cast<vibebrass::Articulation>(e.a)); break;
    case Event::Mute:
      if (instrument().has(static_cast<vibebrass::Mute>(e.a))) performer_.mute(static_cast<vibebrass::Mute>(e.a));
      break;
    case Event::Panic: performer_.panic(); break;
  }
}

void Musician::render(int need, int frames) {
  // A message falls on the first hop that is not computed yet when its sample is asked for alone: the same whatever the blocks.
  for (std::size_t k = 0; k < inbox_.size(); ++k)
    put(static_cast<long long>((static_cast<double>(clock_ + inbox_[k].hop) / rate_ + inboxLater_[k]) * kHopRate) + 1, inbox_[k].event);
  clock_ += frames;
  inbox_.clear();
  inboxLater_.clear();
  double* const out[2] = {ahead_.data(), behind_.data()};
  int done = std::min(have_, need);
  for (int side = 0; side < 2; ++side) {
    std::copy(kept_[side], kept_[side] + done, out[side]);
    std::copy(kept_[side] + done, kept_[side] + have_, kept_[side]);
  }
  have_ -= done;
  while (done < need) {
    while (!queue_.empty() && queue_.back().hop <= now_) {
      const Event e = queue_.back().event;
      queue_.pop_back();
      handle(e);
    }
    int hops = std::min((need - done + kHop - 1) / kHop, kLargest);
    if (!queue_.empty()) hops = static_cast<int>(std::min<long long>(hops, queue_.back().hop - now_));
    now_ += hops;
    if (const int size = hops * kHop; size <= need - done) {
      performer_.run(out[0] + done, hops, out[1] + done);
      done += size;
    } else {
      double last[2][kLargest * kHop];
      performer_.run(last[0], hops, last[1]);
      const int here = need - done;
      for (int side = 0; side < 2; ++side) {
        std::copy(last[side], last[side] + here, out[side] + done);
        std::copy(last[side] + here, last[side] + size, kept_[side]);
      }
      have_ = size - here;
      done = need;
    }
  }
  double sum = 0.0;
  for (int i = 0; i < need; ++i) sum += std::abs(out[0][i]) + std::abs(out[1][i]);
  if (!std::isfinite(sum) || sum > 1e7 * (need + 1)) {      // the air column is not stable: a new player, at rest
    ++faults;
    reset();
    for (double* x : out) std::fill(x, x + need, 0.0);
  }
}

}  // namespace vibebrass
