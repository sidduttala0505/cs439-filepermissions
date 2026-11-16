#include "proc/signal.h"

#include "arch/pit.h"
#include "lib/print.h"
#include "mm/vmm.h"
#include "proc/pcb.h"
#include "proc/tcb.h"
#include "proc/thread.h"
#include <cstddef>

// The lowest signal in mask, 0 if there's none
static int lowest_signal(uint64_t mask) {
  for (int sig = 1; sig < NSIG; sig++) {
    if ((mask & sig_bit(sig)) != 0) {
      return sig;
    }
  }
  return 0;
}

// Claims one signal the thread can take, 0 if there's none
// another thread of the process may try to claim it at the same time
static int take_signal(const Thread &thread) {
  const uint64_t blocked = thread->sig_blocked;
  Atomic<uint64_t> &shared = thread->process->sig_pending;
  while (true) {
    const int sig = lowest_signal(shared.get() & ~blocked);
    if (sig == 0) {
      return 0;
    }
    // whoever clears the bit owns the signal
    const uint64_t before = shared.fetch_and(~sig_bit(sig));
    if ((before & sig_bit(sig)) != 0) {
      return sig;
    }
    // another thread cleared it first, look again
  }
}

static bool is_user_address(uint64_t va) {
  return va < (uint64_t(1) << 47);
}

// Makes the thread run action's handler for sig when it returns to user mode
// false if it can't 
// code and from go in its siginfo
static sync<bool> start_handler(Thread thread, int sig, const SigAction &action,
                                int code, uint64_t from) {
  if (!is_user_address(action.handler) ||
      (action.flags & SA_RESTORER) == 0 || action.restorer == 0 ||
      !is_user_address(action.restorer)) {
    co_return false;
  }

  // below the red zone, 16-byte aligned, with the return address under it
  uint64_t base = thread->state.rsp - 128;
  base -= sizeof(SigFrame);
  base &= ~uint64_t(15);
  const uint64_t sp = base - 8;

  SigFrame frame{};
  frame.info.si_signo = sig;
  frame.info.si_code = code;
  frame.info.si_from = from;
  frame.saved.copy_from(thread->state);
  frame.blocked = thread->sig_blocked;

  const Process who = thread->process;
  if (!co_await VMM::copy_out(who, VA{base}, &frame, sizeof(frame))) {
    co_return false;
  }
  if (!co_await VMM::copy_out(who, VA{sp}, &action.restorer, 8)) {
    co_return false;
  }

  // the thread returns into the handler
  SavedState &state = thread->state;
  state.rip = action.handler;
  state.rsp = sp;
  state.rdi = uint64_t(sig);
  state.rsi = base;
  state.rdx = base + offsetof(SigFrame, saved);
  state.rax = 0;
  state.rflags &= ~uint64_t(0x400); 

  // its own signal and sa_mask stay blocked until rt_sigreturn
  thread->sig_blocked |= sig_bit(sig) | action.mask;
  co_return true;
}

bool signal_deliverable(const Thread &thread) {
  const Process process = thread->process;

  // an alarm becomes a pending SIGALRM, exactly once
  uint64_t at = process->alarm_at.get();
  if (at != 0 && Pit::jiffies.get() >= at &&
      process->alarm_at.compare_exchange(at, 0)) {
    process->sig_sender[SIGALRM].set(0); // the kernel sent it
    process->sig_pending.fetch_or(sig_bit(SIGALRM));
  }

  return (process->sig_pending.get() & ~thread->sig_blocked) != 0;
}

sync<void> deliver_signal(Thread thread) {
  const int sig = take_signal(thread);
  if (sig != 0) {
    SigAction action;
    {
      auto guard = co_await thread->process->sig_actions;
      action = guard.data().actions[sig];
    }
    if (action.handler == SIG_IGN) {
      // ignored: nothing happens
    } else if (action.handler == SIG_DFL) {
      thread->process.exit_group(wait_status::killed(sig));
    } else {
      const uint64_t sender = thread->process->sig_sender[sig].get();
      int code = SI_USER;
      if (sender == 0) {
        code = SI_KERNEL;
      }
      if (!co_await start_handler(thread, sig, action, code, sender)) {
        // nowhere to run the handler
        thread->process.exit_group(wait_status::killed(SIGSEGV));
      }
    }
  }
  std::move(thread).schedule();
}

// Ends the process because of a fault nothing handles
static void die_of_fault(Thread thread) {
  const Process process = thread->process;
  KPRINT("pid ? tid ?: segmentation violation, pc=?\n", Dec(process->pid), Dec(thread->tid), thread->state.rip);
  process.exit_group(wait_status::killed(SIGSEGV));
  std::move(thread).exit(0);
}

sync<void> fault_signal(Thread thread, uint64_t addr, int code) {
  // a fault inside its own SIGSEGV handler
  if ((thread->sig_blocked & sig_bit(SIGSEGV)) != 0) {
    die_of_fault(std::move(thread));
    co_return;
  }

  SigAction action;
  {
    auto guard = co_await thread->process->sig_actions;
    action = guard.data().actions[SIGSEGV];
  }

  // ignoring it would only fault again on the same instruction
  if (action.handler == SIG_DFL || action.handler == SIG_IGN) {
    die_of_fault(std::move(thread));
    co_return;
  }
  if (!co_await start_handler(thread, SIGSEGV, action, code, addr)) {
    die_of_fault(std::move(thread));
    co_return;
  }
  std::move(thread).schedule();
}
