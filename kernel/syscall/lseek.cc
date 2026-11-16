#include "syscall/syscall.h"

#include "proc/pcb.h"
#include "proc/tcb.h"

// lseek(fd, offset, whence): the endpoint decides (ESPIPE for the console).
sync<int64_t> Syscall::lseek(Thread thread) {
  const StrongRef<File> e =
      co_await thread->process->endpoint_at(thread->state.arg<0, unsigned>());
  if (e == nullptr) {
    co_return EBADF;
  }
  co_return co_await e->seek(thread->state.arg<1, int64_t>(),
                             thread->state.arg<2, unsigned>());
}
