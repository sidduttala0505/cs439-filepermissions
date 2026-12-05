#include "syscall/syscall.h"

#include "proc/pcb.h"
#include "proc/tcb.h"

sync<int64_t> Syscall::getpid(Thread thread) {
  co_return int64_t(thread->process->pid);
}

sync<int64_t> Syscall::gettid(Thread thread) { co_return thread->tid; }

sync<int64_t> Syscall::getppid(Thread thread) {
  co_return int64_t(thread->process->elder());
}

sync<int64_t> Syscall::getuid(Thread thread) {
  co_return int64_t(thread->process->uid);
}

sync<int64_t> Syscall::getgid(Thread thread) {
  co_return int64_t(thread->process->gid);
}

// root only
sync<int64_t> Syscall::setuid(Thread thread) {
  if (thread->process->uid != 0) {
    co_return EPERM;
  }
  thread->process->uid = thread->state.arg<0, uint32_t>();
  co_return 0;
}

sync<int64_t> Syscall::setgid(Thread thread) {
  if (thread->process->uid != 0) {
    co_return EPERM;
  }
  thread->process->gid = thread->state.arg<0, uint32_t>();
  co_return 0;
}
