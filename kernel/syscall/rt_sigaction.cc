#include "syscall/syscall.h"

#include "mm/vmm.h"
#include "proc/pcb.h"
#include "proc/signal.h"
#include "proc/tcb.h"

// rt_sigaction(signum, act, oldact, sigsetsize) sets signum's action
// oldact is ignored, the old action isn't given back
sync<int64_t> Syscall::rt_sigaction(Thread thread) {
  const Process who = thread->process;
  const int signum = thread->state.arg<0, int>();
  const VA act = thread->state.arg<1, VA>();
  const uint64_t sigsetsize = thread->state.arg<3, uint64_t>();

  if (sigsetsize != 8) {
    co_return EINVAL;
  }

  SigAction action;
  if (act.va() != 0) {
    if (!co_await VMM::copy_in(who, &action, act, sizeof(action))) {
      co_return EFAULT;
    }
  }

  // one of the 5 signals 
  if (signum < 1 || signum >= NSIG || (SIG_SUPPORTED & sig_bit(signum)) == 0) {
    co_return EINVAL;
  }

  if (act.va() == 0) {
    co_return 0; // nothing to change
  }

  if ((action.flags & ~(SA_SIGINFO | SA_RESTORER | SA_RESTART)) != 0) {
    co_return EINVAL;
  }
  action.mask &= SIG_SUPPORTED; // only the 5 signals matter

  {
    auto guard = co_await who->sig_actions;
    guard.data().actions[signum] = action;
  }
  co_return 0;
}
