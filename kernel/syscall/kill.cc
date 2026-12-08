#include "syscall/syscall.h"

#include "lib/errno.h"
#include "proc/pcb.h"
#include "proc/signal.h"
#include "proc/tcb.h"

// kill(pid, sig): makes sig pending in process pid
// sig 0 only checks that the process is there
sync<int64_t> Syscall::kill(Thread thread) {
  const int pid = thread->state.arg<0, int>();
  const int sig = thread->state.arg<1, int>();

  if (pid <= 0) {
    co_return EINVAL; // no process groups, no -1
  }

  const Process target = Process::find(uint64_t(pid));
  if (target == nullptr) {
    co_return Errno::ESRCH;
  }
  // same user or root
  const Process me = thread->process;
  if (me->euid != 0 && me->uid != target->uid) {
    co_return EPERM;
  }

  // range first: sig_bit can't take any number
  if (sig < 0 || sig >= 65) {
    co_return EINVAL;
  }
  if (sig == 0) {
    co_return 0;
  }
  if (sig >= NSIG || (SIG_SUPPORTED & sig_bit(sig)) == 0) {
    co_return EINVAL; // a signal this kernel doesn't have
  }

  // the target's threads take it on their way back to user mode
  target->sig_sender[sig].set(thread->process->pid);
  target->sig_pending.fetch_or(sig_bit(sig));
  co_return 0;
}
