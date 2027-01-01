#include "Placement.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vibebrass {

namespace {
constexpr double kChange = 0.05;                       // s
constexpr double kRing[] = {0.0, 0.46, 1.52, 1.91, 3.10};        // s that a hall is still heard once nobody plays in it: 0.8 of its longest decay
constexpr double kSpread = 0.8;                        // of the way to each side: the players when there is no room
constexpr double kNearest = 1.5, kDepth = 1.15, kWidest = 140.0;       // m to the first row; between rows, share of the spacing; degrees of an arc

/// Where the bell of an instrument is and points, for a player who faces the hall. Degrees, positive to the right of the hall, and up; m.
/// The gains, dB, make the instruments equally loud at the same dynamics, in a room and without one: see `BELLS` in stage.py.
struct Bell {
  double yaw, tilt, height, balance, dry;
};
Bell bellOf(Kind kind) {
  switch (kind) {
    case Kind::Slide: return {0.0, -5.0, 1.4, -1.8, -1.6};
    case Kind::Horn: return {-150.0, -10.0, 0.9, 3.0, 1.0};
    case Kind::Tuba: return {0.0, 75.0, 1.4, 0.7, -0.8};
    default: return {0.0, -10.0, 1.45, 0.0, 0.0};
  }
}
Point inside(Point p, const Point& size) {
  for (std::size_t k = 0; k < 3; ++k) p[k] = within(p[k], kGap, size[k] - kGap);
  return p;
}
}  // namespace

const HallShape& hall(Hall which) {
  static const HallShape shapes[] = {
      {"Off", {12.3, 22.9, 10.2}, {6.15, 6.87}},
      {"Small room", {5.0, 6.0, 2.6}, {2.5, 2.4}},
      {"Chamber hall", {12.3, 22.9, 10.2}, {6.15, 6.87}},
      {"Concert hall", {19.1, 48.9, 17.75}, {9.55, 14.67}},
      {"Church", {14.0, 35.0, 15.0}, {7.0, 10.5}}};
  return shapes[static_cast<std::size_t>(within(static_cast<int>(which), 0, static_cast<int>(Hall::Count) - 1))];
}

Point microphonePlace(const Scene& scene) {
  const HallShape& h = hall(scene.hall);
  Point p = inside({h.conductor[0], h.conductor[1] + scene.back, scene.height}, h.size);
  if (scene.array == Array::DeccaTree) p[1] = std::max(p[1], 1.5 + kGap);           // its third microphone is in front
  return p;
}

std::vector<Seat> seats(Layout layout, double spacing, int players) {
  std::vector<Seat> out;
  /// Rows from the front, each centred, moved one way then the other.
  const auto row = [&](int number, int count, double shift) {
    for (int k = 0; k < count; ++k) out.push_back({(k - 0.5 * (count - 1) + (number % 2 ? shift : -shift)) * spacing, -kNearest - number * kDepth * spacing, 0.0});
  };
  switch (layout) {
    case Layout::Square: {
      const int side = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(players))));
      for (int k = 0; k < players; k += side) row(k / side, std::min(side, players - k), 0.0);
      break;
    }
    case Layout::TwoRows: {
      const int front = (players + 1) / 2;
      const double shift = players % 2 ? 0.0 : 0.25;   // those behind stand between those in front
      row(0, front, shift);
      row(1, players - front, shift);
      break;
    }
    case Layout::Arc: {                                // around the conductor, whom everyone faces
      const double radius = std::max(kNearest, (players - 1) * spacing / (kWidest * kPi / 180));
      for (int k = 0; k < players; ++k) {
        const double a = (k - 0.5 * (players - 1)) * spacing / radius;
        out.push_back({radius * std::sin(a), -radius * std::cos(a), -a * 180 / kPi});
      }
      break;
    }
    default: row(0, players, 0.0);
  }
  return out;
}

std::vector<Source> bells(const Scene& scene, const std::vector<Kind>& players) {
  const HallShape& h = hall(scene.hall);
  const auto all = seats(scene.layout, scene.spacing, static_cast<int>(players.size()));
  std::vector<Source> out;
  for (std::size_t k = 0; k < players.size(); ++k) {
    const Bell bell = bellOf(players[k]);
    const double a = (bell.yaw + all[k].yaw) * kPi / 180, b = bell.tilt * kPi / 180;
    out.push_back({inside({h.conductor[0] + all[k].x, h.conductor[1] + all[k].y, bell.height}, h.size),
                   {std::sin(a) * std::cos(b), std::cos(a) * std::cos(b), std::sin(b)}});
  }
  return out;
}

double balance(Kind kind, bool inRoom) {
  const Bell bell = bellOf(kind);
  return std::pow(10.0, (inRoom ? bell.balance : bell.dry) / 20);
}

Placement::Placement(std::vector<Kind> players, int longest)
    : players_(std::move(players)), sources_(2 * static_cast<int>(players_.size())), fade_(static_cast<int>(kChange * kEngineRate)),
      fed_(sources_, longest), tail_(2, longest) {
  playing_ = make(asked_).release();
}

Placement::~Placement() {
  delete next_.load();
  delete done_.load();
  delete playing_;
  delete leaving_;
}

std::unique_ptr<Placement::Place> Placement::make(const Scene& scene) const {
  auto out = std::make_unique<Place>();
  const bool dry = scene.hall == Hall::None;
  for (int s = 0; s < sources_; ++s) out->balance[s] = balance(players_[static_cast<std::size_t>(s / 2)], !dry);
  if (dry) {
    // Only what goes ahead is heard, from left to right in the order of the seats.
    const auto all = seats(scene.layout, scene.spacing, static_cast<int>(players_.size()));
    double widest = 0.0;
    for (const Seat& s : all) widest = std::max(widest, std::abs(s.x));
    for (std::size_t k = 0; k < all.size(); ++k) {
      const double where = widest > 1e-6 ? kSpread * all[k].x / widest : 0.0, a = (where + 1.0) * kPi / 4;
      out->pan[2 * k][0] = std::sqrt(2.0) * std::cos(a), out->pan[2 * k][1] = std::sqrt(2.0) * std::sin(a);
    }
    return out;
  }
  const HallShape& h = hall(scene.hall);
  // The halls of the programs have the same loudness for a sound 2 m from the conductor, a little lower than without a room.
  out->room = std::make_unique<FaustRoom>(scene.hall, h.size, scene.array, microphonePlace(scene), scene.back, scene.height, bells(scene, players_));
  out->life = static_cast<int>(kRing[static_cast<int>(scene.hall)] * kEngineRate);
  return out;
}

void Placement::set(const Scene& scene, bool now) {
  if (scene == asked_) return;
  auto place = make(scene);
  asked_ = scene;
  if (now) {
    delete std::exchange(playing_, place.release());
    delete std::exchange(leaving_, nullptr);
    delete next_.exchange(nullptr);
  } else delete next_.exchange(place.release());
}

/// Adds the sound of one place. in: how much of the players it gets at the first sample, and how much more at each.
void Placement::play(Place& place, const double* const* sources, double* const* out, int n, double in, double step, double wet) {
  double* fed[kMostSources];
  for (int s = 0; s < sources_; ++s) {
    fed[s] = fed_[s];
    const double gain = place.balance[s];
    for (int i = 0; i < n; ++i) fed[s][i] = gain * std::min(1.0, std::max(0.0, in + step * i)) * sources[s][i];
  }
  if (place.room) {
    place.room->process(fed, out, n, wet);
    return;
  }
  for (int s = 0; s < sources_; ++s)
    for (int side = 0; side < 2; ++side)
      if (const double g = place.pan[s][side]; g != 0.0)
        for (int i = 0; i < n; ++i) out[side][i] += g * fed[s][i];
}

void Placement::process(const double* const* sources, double* left, double* right, int n, double wet) {
  std::fill(left, left + n, 0.0);
  std::fill(right, right + n, 0.0);
  if (next_.load() && !done_.load()) {
    if (!leaving_) {
      leaving_ = playing_;
      playing_ = next_.exchange(nullptr);
      moved_ = 0;
      left_ = fade_ + leaving_->life;
    } else left_ = std::min(left_, std::max(0, fade_ - moved_));      // a third one waits: this one stops sounding first
  }
  double* out[2] = {left, right};
  const double step = 1.0 / fade_;
  if (!leaving_) play(*playing_, sources, out, n, 1.0, 0.0, wet);
  else {
    const double done = moved_ * step;
    play(*playing_, sources, out, n, done, step, wet);
    double* old[2] = {tail_[0], tail_[1]};
    for (double* x : old) std::fill(x, x + n, 0.0);
    play(*leaving_, sources, old, n, 1.0 - done, -step, wet);
    for (int side = 0; side < 2; ++side)
      for (int i = 0; i < n; ++i) out[side][i] += std::min(1.0, std::max(0.0, 1.0 + (left_ - i) * step)) * old[side][i];
    moved_ = std::min(fade_, moved_ + n);
    left_ -= n;
    if (left_ <= -fade_) done_.store(std::exchange(leaving_, nullptr));
  }
}

}  // namespace vibebrass
