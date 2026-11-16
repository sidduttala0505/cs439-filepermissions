#include "syscall/syscall.h"

#include "fs/endpoint.h"
#include "mm/vmm.h"
#include "proc/pcb.h"
#include "proc/tcb.h"

// pipe2(pipefd, flags): pipefd[0] = read end, pipefd[1] = write end
sync<int64_t> Syscall::pipe2(Thread thread) {
  const Process who = thread->process;
  const VA pipefd = thread->state.arg<0, VA>();
  const int flags = thread->state.arg<1, int>();

  if ((flags & ~O_CLOEXEC) != 0) {
    co_return EINVAL;
  }
  const bool close_on_exec = (flags & O_CLOEXEC) != 0;

  const StrongRef<Pipe> pipe = StrongRef<Pipe>::make();
  const int64_t read_fd = co_await who->install_fd(
      StrongRef<File>{new PipeReadEnd(pipe)}, close_on_exec);
  if (read_fd < 0) {
    co_return read_fd;
  }
  const int64_t write_fd = co_await who->install_fd(
      StrongRef<File>{new PipeWriteEnd(pipe)}, close_on_exec);
  if (write_fd < 0) {
    co_await who->close_fd(uint64_t(read_fd));
    co_return write_fd;
  }

  const int fds[2] = {int(read_fd), int(write_fd)};
  if (!co_await VMM::copy_out(who, pipefd, fds, sizeof(fds))) {
    co_await who->close_fd(uint64_t(read_fd));
    co_await who->close_fd(uint64_t(write_fd));
    co_return EFAULT;
  }
  co_return 0;
}
