#include "syscall/syscall.h"

#include "fs/ext2.h"
#include "fs/trail.h"
#include "proc/pcb.h"
#include "proc/tcb.h"

//sets the owner and group, root only
sync<int64_t> Syscall::chown(Thread thread) {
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
  node->data.uid = uint16_t(thread->state.arg<1, uint32_t>());
  node->data.gid = uint16_t(thread->state.arg<2, uint32_t>());
  co_return 0;
}
