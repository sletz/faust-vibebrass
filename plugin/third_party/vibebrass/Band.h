// What a plug-in needs around the ensemble: instruments that change while the host plays, settings moved from any thread, MIDI, the load.
// Knows nothing of iPlug2, so that it is tested without it.
//
// Two kinds of threads. "Main": those that may wait, such as the one of the window; the host can call from several, which take turns here.
// "Audio": the one that calls midi() and process(); there no memory is taken or given back, and nothing waits.
//
// Modified for Faust VibeBrass: the hall is computed at the rate of the engine, and its two outputs are brought to that of the host here.

#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#include "Resampler.h"
#include "Settings.h"

namespace vibebrass {

using Cast = std::array<std::shared_ptr<const Instrument>, static_cast<std::size_t>(kChairs)>;       // none: an empty chair

class Band {
public:
  Band();
  ~Band();
  Band(const Band&) = delete;
  Band& operator=(const Band&) = delete;

  // --- main

  /// These musicians play from the next block on; those before fade out. Throws if the rate cannot be used.
  void use(const Cast& cast);
  Cast cast() const;
  /// Before the first block, and whenever the host changes the rate or its longest block. No block may be running then.
  /// The same values again only stop the sound, and take no memory.
  void prepare(double rate, int longest);
  int latency() const { return latency_.load(); }                    // samples of the host
  /// Brings the room to what the settings ask for, and gives back the memory of what no longer plays. Call it now and then; an offline render does it.
  void refresh();

  // --- any thread

  /// By the number of the setting, in the units of its range.
  void set(int setting, double x);
  double get(int setting) const { return values_[static_cast<std::size_t>(setting)].load(); }
  double get(int chair, Each x) const { return get(number(chair, x)); }
  double get(Whole x) const { return get(number(x)); }
  Scene scene() const;
  Assignments& assignments() { return assignments_; }
  const Assignments& assignments() const { return assignments_; }
  /// Every note stops at the start of the next block.
  void stop() { stop_.store(true); }
  void setOffline(bool yes) { offline_.store(yes); }
  /// Whether MIDI moved this setting since the last call: the window can then show the new value.
  bool moved(int setting) { return moved_[static_cast<std::size_t>(setting)].load() && moved_[static_cast<std::size_t>(setting)].exchange(false); }

  double load() const { return load_.load(); }                       // share of the real time, over the last blocks
  int faults() const { return faults_.load(); }                      // restarts of a musician
  /// Note that a musician plays, -1: none.
  int playing(int chair) const { return playingNote_[static_cast<std::size_t>(chair)].load(); }
  /// Counts the notes that the instruments do not have; the last one, and who refused it.
  int refused() const { return refused_.load(); }
  int refusedNote() const { return refusedNote_.load(); }
  int refusedBy() const { return refusedBy_.load(); }

  // --- audio

  /// A MIDI message for the next block. offset: samples of the host from its start.
  void midi(int offset, int status, int first, int second);
  /// The outputs are replaced.
  void process(double* left, double* right, int frames);

private:
  /// The musicians and what is only read by the audio thread while they play.
  struct Stage {
    Stage(const Cast& cast, double rate, int longest, const Scene& scene);
    std::vector<std::shared_ptr<const Instrument>> instruments;
    std::vector<int> chairs;                                         // of each musician
    std::vector<Switches> switches;
    Ensemble ensemble;
    Placement placement;
    Resampler resamplers[2];                                         // left and right
    std::vector<double> left, right;                                 // to add to what fades out
    std::array<std::array<double, static_cast<std::size_t>(kEach)>, static_cast<std::size_t>(kChairs)> given;      // as the musicians have them; NaN: not yet
    std::array<int, static_cast<std::size_t>(kChairs)> refused{};
    int size() const { return static_cast<int>(chairs.size()); }
  };
  struct Message {
    int offset, status, first, second;
  };

  void replace(std::unique_ptr<Stage> stage);
  static std::unique_ptr<Stage> make(const Cast& cast, double rate, int longest, const Scene& scene);
  void give(Stage& stage, int who, int offset, Each what, double x);
  void feed(Stage& stage);
  void read(Stage& stage, const Message& m);
  unsigned listeners(const Stage& stage, int channel) const;
  void controller(Stage& stage, const Message& m, unsigned who);
  void moveTo(int setting, double x);
  void sound(Stage& stage, double* left, double* right, int frames, double from, double to);
  void render(Stage& stage, double* left, double* right, int frames);

  mutable std::mutex main_;                                          // never taken by the audio thread
  Cast cast_;
  double rate_ = 48000.0;
  int longest_ = 0;
  std::atomic<int> latency_{0};

  Stage* newest_ = nullptr;                                          // the last one that was made: it is `next_` or `playing_`
  std::atomic<Stage*> next_{nullptr}, done_{nullptr};                // to the audio thread, and back from it
  std::atomic<bool> silence_{false};                                 // everyone was sent away
  Stage* playing_ = nullptr;                                         // audio

  std::array<std::atomic<double>, static_cast<std::size_t>(kSettings)> values_;
  std::array<std::atomic<bool>, static_cast<std::size_t>(kSettings)> moved_;
  Assignments assignments_;
  std::atomic<bool> stop_{false}, offline_{false};
  std::atomic<double> load_{0.0};
  std::atomic<int> faults_{0}, refused_{0}, refusedNote_{-1}, refusedBy_{-1};
  std::array<std::atomic<int>, static_cast<std::size_t>(kChairs)> playingNote_;

  std::vector<Message> messages_;                                    // audio
  double reached_ = -1.0, smoothLoad_ = 0.0;                         // audio
  std::array<int, static_cast<std::size_t>(kChairs) + 1> heard_{};   // audio: channel of each chair, and the unison
};

}  // namespace vibebrass
