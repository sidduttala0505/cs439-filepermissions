#include "syscall/syscall.h"

#include "arch/machine.h"
#include "boot/kernel_main.h"
#include "fs/trail.h"
#include "lib/errno.h"
#include "mm/vmm.h"
#include "proc/pcb.h"
#include "proc/tcb.h"

static bool is_dot_or_dotdot(const char *name) {
  return name[0] == '.' &&
         (name[1] == 0 || (name[1] == '.' && name[2] == 0));
}

// getcwd(buf, size): the cwd's path, built by walking up through ".."
// Returns its length including the 0.
sync<int64_t> Syscall::getcwd(Thread thread) {
  const Process who = thread->process;
  const VA buf = thread->state.arg<0, VA>();
  const uint64_t size = thread->state.arg<1, uint64_t>();

  const StrongRef<Ext2> fs = mounted_fs();
  StrongRef<Node> cur{};
  {
    auto guard = co_await who->cwd;
    cur = guard.data();
  }
  if (cur == nullptr) {
    cur = fs->root;
  }

  // filled from the end toward the front
  char path[Path::PATH_CAP];
  uint64_t pos = Path::PATH_CAP - 1;
  path[pos] = 0;

  while (cur->number != fs->root->number) {
    const uint32_t parent_number = co_await cur->find("..");
    const StrongRef<Node> parent = co_await fs->get_node(parent_number);

    char name[256];
    bool found = false;
    const uint32_t me = cur->number;
    co_await parent->entries([&](uint32_t number, const char *entry) {
      if (!found && number == me && !is_dot_or_dotdot(entry)) {
        uint64_t n = 0;
        while (entry[n] != 0 && n < sizeof(name) - 1) {
          name[n] = entry[n];
          n++;
        }
        name[n] = 0;
        found = true;
      }
    });
    if (!found) {
      co_return Errno::ENOENT;
    }

    uint64_t len = 0;
    while (name[len] != 0) {
      len++;
    }
    if (len + 1 > pos) {
      co_return Errno::ENAMETOOLONG;
    }
    pos -= len;
    memcpy(path + pos, name, len);
    pos -= 1;
    path[pos] = '/';

    cur = parent;
  }

  if (pos == Path::PATH_CAP - 1) {
    pos -= 1;
    path[pos] = '/'; // the cwd is the root
  }

  const uint64_t total = Path::PATH_CAP - pos;
  if (total > size) {
    co_return Errno::ERANGE;
  }
  if (!co_await VMM::copy_out(who, buf, path + pos, total)) {
    co_return EFAULT;
  }
  co_return int64_t(total);
}
