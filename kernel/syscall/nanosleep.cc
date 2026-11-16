#include "syscall/syscall.h"

#include "arch/pit.h"
#include "mm/vmm.h"
#include "proc/pcb.h"
#include "proc/tcb.h"

// What the user passes
struct TimeSpec {
  int64_t tv_sec;
  int64_t tv_nsec;
};

// nanosleep(req, rem) - waits at least req's time
// signals don't interrupt it so rem is never written
sync<int64_t> Syscall::nanosleep(Thread thread) {
  const Process who = thread->process;
  const VA req = thread->state.arg<0, VA>();

  TimeSpec t;
  if (!co_await VMM::copy_in(who, &t, req, sizeof(t))) {
    co_return EFAULT;
  }

  if (t.tv_sec < 0 || t.tv_nsec < 0 || t.tv_nsec > 999999999) {
    co_return EINVAL;
  }

  // keeps tv_sec * hz from overflowing
  if (t.tv_sec > 1000000000) {
    t.tv_sec = 1000000000;
  }

  const uint64_t hz = Pit::jiffies_per_second;
  const uint64_t seconds = uint64_t(t.tv_sec);
  const uint64_t nanoseconds = uint64_t(t.tv_nsec);

  // the seconds, the nanoseconds rounded up, and 1 for the partly gone tick
  const uint64_t ticks = seconds * hz + (nanoseconds * hz + 999999999) / 1000000000 + 1;

  const uint64_t deadline = Pit::jiffies.get() + ticks;

  while (Pit::jiffies.get() < deadline) {
    if (who->exiting()) {
      break;
    }
    co_await yield();
  }
  co_return 0;
}
