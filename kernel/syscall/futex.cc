#include "syscall/syscall.h"

#include "mm/vmm.h"
#include "proc/pcb.h"
#include "proc/tcb.h"

static constexpr int FUTEX_WAIT = 0;
static constexpr int FUTEX_WAKE = 1;
static constexpr int FUTEX_PRIVATE_FLAG = 128;

// Takes me off the queue if it's still there
static void futex_unlink(FutexWaiter *&head, FutexWaiter *me) {
  FutexWaiter *prev = nullptr;
  FutexWaiter *w = head;
  while (w != nullptr) {
    if (w == me) {
      if (prev == nullptr) {
        head = w->next;
      } else {
        prev->next = w->next;
      }
      return;
    }
    prev = w;
    w = w->next;
  }
}

// futex(uaddr, op, val, timeout): FUTEX_WAIT and FUTEX_WAKE only
// every futex is private here, no memory is shared between processes
sync<int64_t> Syscall::futex(Thread thread) {
  const Process who = thread->process;
  const uint64_t uaddr = thread->state.arg<0, uint64_t>();
  const int op = thread->state.arg<1, int>();
  const uint32_t val = thread->state.arg<2, uint32_t>();
  const uint64_t timeout = thread->state.arg<3, uint64_t>();

  const int cmd = op & ~FUTEX_PRIVATE_FLAG;

  if (uaddr % 4 != 0) {
    co_return EINVAL;
  }

  if (cmd == FUTEX_WAKE) {
    // val is how many to wake
    co_return co_await who->futex_wake(uaddr, int64_t(int32_t(val)));
  }

  if (cmd != FUTEX_WAIT) {
    co_return EINVAL; // other commands, FUTEX_CLOCK_REALTIME
  }
  if (timeout != 0) {
    co_return EINVAL;
  }

  FutexWaiter me;
  me.addr = uaddr;

  {
    // checking the value and joining the queue under the lock futex_wake
    // takes, so a wake can't slip in between
    auto guard = co_await who->futex_queue;

    uint32_t now;
    if (!co_await VMM::copy_in(who, &now, VA{uaddr}, sizeof(now))) {
      co_return EFAULT;
    }
    if (now != val) {
      co_return EAGAIN; // it changed already, don't sleep
    }

    // at the tail, so the oldest waiter wakes first
    FutexWaiter *&head = guard.data();
    if (head == nullptr) {
      head = &me;
    } else {
      FutexWaiter *last = head;
      while (last->next != nullptr) {
        last = last->next;
      }
      last->next = &me;
    }
  }

  while (!me.woken.get()) {
    if (who->exiting()) {
      // me lives in this frame, it can't stay on the queue
      auto guard = co_await who->futex_queue;
      if (!me.woken.get()) {
        futex_unlink(guard.data(), &me);
      }
      break;
    }
    co_await yield();
  }
  co_return 0;
}
