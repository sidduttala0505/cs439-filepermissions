#include "syscall/syscall.h"

#include "lib/errno.h"
#include "mm/vmm.h"
#include "proc/pcb.h"
#include "proc/tcb.h"

// fork: a new process that is a copy of this one, with only the caller's thread
sync<int64_t> Syscall::fork(Thread thread) {
  const Process parent = thread->process;
  Thread child_thread = Process::create();
  if (child_thread == nullptr) {
    co_return Errno::EAGAIN;
  }
  const Process child = child_thread->process;

  co_await VMM::mirror(parent, child);

  // same fds pointing at the same endpoints so offsets stay shared
  {
    auto guard = co_await parent->fd_table;
    child->fd_table.unshared() = guard.data();
  }
  {
    auto guard = co_await parent->cwd;
    child->cwd.unshared() = guard.data();
  }
  child->uid = parent->uid;
  child->gid = parent->gid;
  child->euid = parent->euid;
  child->egid = parent->egid;
  // same signal actions and blocked set, nothing pending
  {
    auto guard = co_await parent->sig_actions;
    child->sig_actions.unshared() = guard.data();
  }
  child_thread->sig_blocked = thread->sig_blocked;

  child->elder_pid = parent->pid;
  child->parent_exit_status = parent->exited;

  // the child resumes right after the syscall and sees 0
  child_thread->state.copy_from(thread->state);
  child_thread->state.rax = 0;

  const int64_t pid = int64_t(child->pid);
  {
    auto guard = co_await parent->brood;
    guard.data() = new ChildEntry{child->pid, child->exited, guard.data()};
  }

  std::move(child_thread).schedule();
  co_return pid;
}
