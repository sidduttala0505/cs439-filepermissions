#include "syscall/syscall.h"

#include "fs/ext2.h"
#include "fs/trail.h"
#include "proc/pcb.h"
#include "proc/tcb.h"

// sets the rwx bits, root only
// only changes the inode in memory
sync<int64_t> Syscall::chmod(Thread thread) {
  const Process who = thread->process;
  if (who->euid != 0) {
    co_return EPERM;
  }

  char path[Path::PATH_CAP];
  const int64_t len =
      co_await Path::copy_path(who, thread->state.arg<0, VA>(), path);
  if (len < 0) {
    co_return len;
  }
  auto found = co_await Path::lookup_at(who, Path::AT_FDCWD, path, true);
  if (!found) {
    co_return found.error();
  }

  StrongRef<Node> node = *found;
  const uint32_t mode = thread->state.arg<1, uint32_t>();
  // keep the type bits, 07777 lets setuid through
  node->data.mode = uint16_t((node->data.mode & ~07777) | (mode & 07777));
  co_return 0;
}
