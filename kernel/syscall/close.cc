#include "syscall/syscall.h"

#include "proc/pcb.h"
#include "proc/tcb.h"

// close(fd): the fd is free again; the file goes once nothing else has it.
sync<int64_t> Syscall::close(Thread thread) {
  co_return co_await thread->process->close_fd(
      thread->state.arg<0, unsigned>());
}
