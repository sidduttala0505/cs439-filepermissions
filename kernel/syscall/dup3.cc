#include "syscall/syscall.h"

#include "proc/pcb.h"
#include "proc/tcb.h"

// dup3(oldfd, newfd, flags): newfd names the same File as oldfd

sync<int64_t> Syscall::dup3(Thread thread) {
  const unsigned oldfd = thread->state.arg<0, unsigned>();
  const unsigned newfd = thread->state.arg<1, unsigned>();
  const int flags = thread->state.arg<2, int>();

  if ((flags & ~O_CLOEXEC) != 0) {
    co_return EINVAL;
  }
  if (oldfd == newfd) {
    co_return EINVAL; // dup3 refuses this
  }
  co_return co_await thread->process->dup_fd(oldfd, newfd,
                                             (flags & O_CLOEXEC) != 0);
}
