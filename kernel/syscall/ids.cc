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
