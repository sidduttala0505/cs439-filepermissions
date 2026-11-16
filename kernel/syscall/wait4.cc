#include "syscall/syscall.h"

#include "lib/errno.h"
#include "mm/vmm.h"
#include "proc/pcb.h"
#include "proc/tcb.h"
#include "sched/first_of.h"

namespace {

constexpr int WNOHANG = 1;
constexpr uint64_t RUSAGE_BYTES = 144;

// The ticket of child pid, or none if it isn't one of ours
sync<async<int>> find_child(Process who, int64_t pid) {
  auto guard = co_await who->brood;
  for (const ChildEntry *h = guard.data(); h != nullptr; h = h->next) {
    if (int64_t(h->pid) == pid) {
      co_return h->ticket;
    }
  }
  co_return async<int>{};
}

// Takes child pid out of the brood, false if someone else already did
sync<bool> reap(Process who, int64_t pid) {
  auto guard = co_await who->brood;
  ChildEntry **link = &guard.data();
  while (*link != nullptr) {
    ChildEntry *const h = *link;
    if (int64_t(h->pid) == pid) {
      *link = h->next;
      delete h;
      co_return true;
    }
    link = &h->next;
  }
  co_return false;
}

} // namespace

// wait4 for one child's exit, rusage comes back as zeros
sync<int64_t> Syscall::wait4(Thread thread) {
  const int64_t pid = thread->state.arg<0, int>();
  const VA status_at = thread->state.arg<1, VA>();
  const int options = thread->state.arg<2, int>();
  const VA usage_at = thread->state.arg<3, VA>();
  const Process who = thread->process;

  if (pid <= 0 || (options & ~WNOHANG) != 0) {
    co_return EINVAL;
  }
  const async<int> ticket = co_await find_child(who, pid);
  if (ticket == nullptr) {
    co_return Errno::ECHILD;
  }

  int status = 0;
  if ((options & WNOHANG) != 0) {
    const std::optional<int> now = ticket.peek();
    if (!now) {
      co_return 0; // still running
    }
    status = *now;
  } else {
    // stop waiting if this process starts dying
    const AnyResult v = co_await wait_any(ticket, who->doomed);
    if (!v.first) {
      co_return Errno::EINTR;
    }
    status = v.value;
  }

  // reaped before the copies so a bad pointer still uses it up
  if (!co_await reap(who, pid)) {
    co_return Errno::ECHILD;
  }
  if (status_at.va() != 0 &&
      !co_await VMM::copy_out(who, status_at, &status, sizeof(status))) {
    co_return EFAULT;
  }
  if (usage_at.va() != 0) {
    static const char zeros[RUSAGE_BYTES] = {};
    if (!co_await VMM::copy_out(who, usage_at, zeros, RUSAGE_BYTES)) {
      co_return EFAULT;
    }
  }
  co_return pid;
}
