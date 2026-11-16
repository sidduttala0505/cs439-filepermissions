#pragma once

#include "lib/shared.h"
#include "sched/async.h"
#include "sched/atomic.h"
#include <utility>

// Which of the two finished first and the value it had
struct AnyResult {
  bool first;
  int value;
};

namespace impl {

// Shared by the two runners, the first to claim it reports
struct RaceState {
  Atomic<bool> done{false};
  async_setter<AnyResult> setter{};
};

inline async<void> wait_one(StrongRef<RaceState> photo, async<int> leg,
                            bool first) {
  const int value = co_await leg;
  bool expected = false;
  if (photo->done.compare_exchange(expected, true)) {
    std::move(photo->setter).set(AnyResult{first, value});
  }
}

} // namespace impl

// Waits for whichever of a and b is set first
// Both must be set someday so the slower runner ends too
inline async<AnyResult> wait_any(async<int> a, async<int> b) {
  const StrongRef<impl::RaceState> photo =
      StrongRef<impl::RaceState>::make();
  async<AnyResult> result = photo->setter.result();
  (void)impl::wait_one(photo, std::move(a), true);
  (void)impl::wait_one(photo, std::move(b), false);
  return result;
}
