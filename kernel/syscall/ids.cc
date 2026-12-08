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

sync<int64_t> Syscall::geteuid(Thread thread) {
  co_return int64_t(thread->process->euid);
}

sync<int64_t> Syscall::getegid(Thread thread) {
  co_return int64_t(thread->process->egid);
}

// root only, sets both real and effective
sync<int64_t> Syscall::setuid(Thread thread) {
  if (thread->process->euid != 0) {
    co_return EPERM;
  }
  const uint32_t uid = thread->state.arg<0, uint32_t>();
  thread->process->uid = uid;
  thread->process->euid = uid;
  co_return 0;
}

sync<int64_t> Syscall::setgid(Thread thread) {
  if (thread->process->euid != 0) {
    co_return EPERM;
  }
  const uint32_t gid = thread->state.arg<0, uint32_t>();
  thread->process->gid = gid;
  thread->process->egid = gid;
  co_return 0;
}
