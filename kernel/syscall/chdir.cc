#include "syscall/syscall.h"

#include "fs/perm.h"
#include "fs/trail.h"
#include "lib/errno.h"
#include "proc/pcb.h"
#include "proc/tcb.h"

// chdir(path): relative paths start at path's directory from now on
sync<int64_t> Syscall::chdir(Thread thread) {
  const Process who = thread->process;

  char path[Path::PATH_CAP];
  const int64_t len =
      co_await Path::copy_path(who, thread->state.arg<0, VA>(), path);
  if (len < 0) {
    co_return len;
  }
  if (len == 0) {
    co_return Errno::ENOENT;
  }

  auto found = co_await Path::lookup_at(who, Path::AT_FDCWD, path, true);
  if (!found) {
    co_return found.error();
  }
  if (!co_await (*found)->is_dir()) {
    co_return Errno::ENOTDIR;
  }
  if (!allowed(who, *found, 1)) {
    co_return Errno::EACCES;
  }

  StrongRef<Node> old{};
  {
    auto guard = co_await who->cwd;
    old = std::move(guard.data());
    guard.data() = *found;
  }
  co_return 0;
}
