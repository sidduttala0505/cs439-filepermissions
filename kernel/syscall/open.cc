#include "syscall/syscall.h"

#include "fs/endpoint.h"
#include "fs/perm.h"
#include "fs/trail.h"
#include "lib/errno.h"
#include "proc/pcb.h"
#include "proc/tcb.h"

namespace {

// Linux's values
constexpr int O_ACCMODE = 03;
constexpr int O_DIRECTORY = 0200000;
constexpr int O_NOFOLLOW = 0400000;
constexpr int O_CLOEXEC = Syscall::O_CLOEXEC;

// open and openat: a new fd for what path names.
sync<int64_t> admit(Process who, int dirfd, VA where, int flags) {
  char path[Path::PATH_CAP];
  const int64_t len = co_await Path::copy_path(who, where, path);
  if (len < 0) {
    co_return len;
  }
  if (len == 0) {
    co_return Errno::ENOENT;
  }

  auto found =
      co_await Path::lookup_at(who, dirfd, path, (flags & O_NOFOLLOW) == 0);
  if (!found) {
    co_return found.error();
  }
  const StrongRef<Node> node = *found;

  if (co_await node->is_symlink()) {
    co_return Errno::ELOOP; // O_NOFOLLOW on a symlink
  }
  const bool dir = co_await node->is_dir();
  if ((flags & O_DIRECTORY) != 0 && !dir) {
    co_return Errno::ENOTDIR;
  }
  if (dir && (flags & O_ACCMODE) != 0) {
    co_return Errno::EISDIR; // directories open read-only
  }

  // the file remembers how it was opened, so read and write can check
  const int access = flags & O_ACCMODE;

  int want = 4; // read only
  if (access == 1) {
    want = 2; // write only
  } else if (access == 2) {
    want = 6; // both
  }
  if (!allowed(who, node, want)) {
    co_return Errno::EACCES;
  }

  co_return co_await who->install_fd(
      StrongRef<File>{new RegularFile(node, access)}, (flags & O_CLOEXEC) != 0);
}

} // namespace

sync<int64_t> Syscall::open(Thread thread) {
  co_return co_await admit(thread->process, Path::AT_FDCWD,
                           thread->state.arg<0, VA>(),
                           thread->state.arg<1, int>());
}

sync<int64_t> Syscall::openat(Thread thread) {
  co_return co_await admit(thread->process, thread->state.arg<0, int>(),
                           thread->state.arg<1, VA>(),
                           thread->state.arg<2, int>());
}
