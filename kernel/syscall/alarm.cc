#include "syscall/syscall.h"

#include "arch/pit.h"
#include "proc/pcb.h"
#include "proc/tcb.h"

// alarm(seconds): SIGALRM in that many seconds, replacing any earlier alarm
// 0 cancels it. Gives back the seconds the earlier one had left, rounded up
sync<int64_t> Syscall::alarm(Thread thread) {
  const Process who = thread->process;
  const uint64_t seconds = thread->state.arg<0, uint32_t>();
  const uint64_t now = Pit::jiffies.get();
  const uint64_t hz = Pit::jiffies_per_second;

  uint64_t deadline = 0;
  if (seconds != 0) {
    deadline = now + seconds * hz;
  }
  const uint64_t old = who->alarm_at.exchange(deadline);

  if (old > now) {
    co_return int64_t((old - now + hz - 1) / hz);
  }
  co_return 0;
}
