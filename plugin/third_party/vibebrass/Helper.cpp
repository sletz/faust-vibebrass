#include "Helper.h"

#include <chrono>

#include "Denormals.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <avrt.h>
#endif

namespace vibebrass {

namespace {

constexpr auto kPatience = std::chrono::microseconds(50);      // the pieces of a block follow each other at once: not worth sleeping between them
constexpr int kSpins = 2000;                                   // looks at a task of the helper before the core is offered to others

void pause() {
#if defined(_M_X64) || defined(__SSE2__)
  _mm_pause();
#endif
}

/// The helper has the same deadline as the thread of the sound. Where the system refuses, it stays an ordinary thread.
class Urgent {
public:
#if defined(_WIN32)
  Urgent() {
    DWORD index = 0;
    handle_ = AvSetMmThreadCharacteristicsW(L"Pro Audio", &index);
    if (!handle_) SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
  }
  ~Urgent() {
    if (handle_) AvRevertMmThreadCharacteristics(handle_);
  }

private:
  HANDLE handle_ = nullptr;
#else
  Urgent() {}
#endif
};

}  // namespace

Helper::Helper(int threads) {
  for (int k = 0; k < threads; ++k) threads_.emplace_back([this] { live(); });
}

Helper::~Helper() {
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    quit_.store(true);
  }
  wake_.notify_all();
  for (std::thread& t : threads_) t.join();
}

/// Takes tasks until none is left. True if there was one.
bool Helper::work() {
  bool any = false;
  std::uint64_t seen = list_.load(std::memory_order_acquire);
  while (left(seen)) {
    if (!list_.compare_exchange_weak(seen, seen + 1, std::memory_order_acq_rel, std::memory_order_acquire)) continue;
    any = true;
    task_(what_, static_cast<int>(seen & 0xFF));
    done_.fetch_add(1, std::memory_order_release);
    seen = list_.load(std::memory_order_acquire);
  }
  return any;
}

void Helper::run(int count, Task task, void* what) {
  if (count <= 0) return;
  task_ = task;                                        // every task of the list before is done: nobody reads these now
  what_ = what;
  done_.store(0, std::memory_order_relaxed);
  const std::uint64_t number = (list_.load(std::memory_order_relaxed) >> 16) + 1;
  list_.store(number << 16 | static_cast<std::uint64_t>(count) << 8);
  // Without the mutex, the call can come just before a helper falls asleep, and be lost: the others then do all of this list.
  if (count > 1 && asleep_.load()) wake_.notify_all();
  work();
  for (int k = 0; done_.load(std::memory_order_acquire) < count; ++k) {
    if (k < kSpins) pause();
    else std::this_thread::yield();
  }
}

void Helper::live() {
  using Clock = std::chrono::steady_clock;
  const NoDenormals guard;
  const Urgent urgent;
  auto last = Clock::now();
  while (!quit_.load()) {
    if (work()) {
      last = Clock::now();
      continue;
    }
    if (Clock::now() - last < kPatience) {
      pause();
      continue;
    }
    std::unique_lock<std::mutex> lock(mutex_);
    asleep_.fetch_add(1);
    if (!quit_.load() && !left(list_.load())) wake_.wait(lock);
    asleep_.fetch_sub(1);
    last = Clock::now();
  }
}

}  // namespace vibebrass
