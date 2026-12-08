#include "syscall/syscall.h"

#include "fs/endpoint.h"
#include "fs/perm.h"
#include "fs/trail.h"
#include "lib/errno.h"
#include "mm/vmm.h"
#include "proc/elf.h"
#include "proc/launch_pad.h"
#include "proc/pcb.h"
#include "proc/tcb.h"

namespace {

constexpr int AT_SYMLINK_NOFOLLOW = 0x100;
constexpr int AT_EMPTY_PATH = 0x1000;

// argv and envp, copied in before the old program goes away
class ArgStrings {
public:
  // small enough for one kernel heap slab, with LaunchPad's copy too
  static constexpr uint64_t ARG_MAX = 16 * 1024;
  static constexpr uint64_t MAX_STRINGS = 512;

  char *const text = new char[ARG_MAX];
  uint64_t used = 0;
  const char **argv = nullptr;
  const char **envp = nullptr;

  ~ArgStrings() {
    delete[] text;
    delete[] argv;
    delete[] envp;
  }

  // Copies the nullptr-terminated list at list into out
  sync<int64_t> copy_strings(Process who, VA list, const char **&out) {
    if (list.va() == 0) {
      out = new const char *[1]{nullptr}; // NULL means empty
      co_return 0;
    }
    uint64_t n = 0;
    while (true) {
      if (n == MAX_STRINGS) {
        co_return Errno::E2BIG;
      }
      uint64_t at = 0;
      if (!co_await VMM::copy_in(who, &at, VA{list.va() + n * 8}, 8)) {
        co_return Errno::EFAULT;
      }
      if (at == 0) {
        break;
      }
      n++;
    }
    out = new const char *[n + 1]{};
    for (uint64_t i = 0; i < n; i++) {
      uint64_t at = 0;
      if (!co_await VMM::copy_in(who, &at, VA{list.va() + i * 8}, 8)) {
        co_return Errno::EFAULT;
      }
      const int64_t len = co_await Path::copy_bounded(
          who, VA{at}, text + used, ARG_MAX - used, Errno::E2BIG);
      if (len < 0) {
        co_return len;
      }
      out[i] = text + used;
      used += uint64_t(len) + 1;
    }
    co_return 0;
  }
};

// The program execve names
sync<std::expected<StrongRef<Node>, int64_t>>
find_program(Process who, int dirfd, const char *path, int flags) {
  if (path[0] == 0) {
    if ((flags & AT_EMPTY_PATH) == 0) {
      co_return std::unexpected(Errno::ENOENT);
    }
    const StrongRef<File> e = co_await who->endpoint_at(uint64_t(dirfd));
    if (e == nullptr) {
      co_return std::unexpected(Errno::EBADF);
    }
    const StrongRef<Node> node = e->get_inode();
    if (node == nullptr) {
      co_return std::unexpected(Errno::EACCES);
    }
    co_return node;
  }
  auto found = co_await Path::lookup_at(who, dirfd, path,
                                        (flags & AT_SYMLINK_NOFOLLOW) == 0);
  if (found && co_await (*found)->is_symlink()) {
    co_return std::unexpected(Errno::ELOOP);
  }
  co_return found;
}

// execve and execveat: the same process and fds, a new program
sync<int64_t> transplant(Thread thread, int dirfd, VA where, VA argv_at,
                         VA envp_at, int flags) {
  const Process who = thread->process;
  if ((flags & ~(AT_EMPTY_PATH | AT_SYMLINK_NOFOLLOW)) != 0) {
    co_return Errno::EINVAL;
  }

  // phase 1: anything can fail and the caller goes on untouched
  char path[Path::PATH_CAP];
  const int64_t len = co_await Path::copy_path(who, where, path);
  if (len < 0) {
    co_return len;
  }
  auto found = co_await find_program(who, dirfd, path, flags);
  if (!found) {
    co_return found.error();
  }
  const StrongRef<Node> program = *found;
  if (!co_await program->is_file()) {
    co_return Errno::EACCES;
  }
  if (!allowed(who, program, 1)) {
    co_return Errno::EACCES;
  }
  ArgStrings args;
  if (const int64_t e = co_await args.copy_strings(who, argv_at, args.argv);
      e < 0) {
    co_return e;
  }
  if (const int64_t e = co_await args.copy_strings(who, envp_at, args.envp);
      e < 0) {
    co_return e;
  }
  if (!co_await ELF::vet(program)) {
    co_return Errno::ENOEXEC;
  }

  // phase 2: no way back, a failure from here kills the process
  // setuid/setgid bits: run as the file's owner
  if (program->data.mode & 04000) {
    who->euid = program->data.uid;
  }
  if (program->data.mode & 02000) {
    who->egid = program->data.gid;
  }
  thread->era = who->era.fetch_add(1) + 1;
  thread->clear_child_tid = nullptr;
  {
    auto guard = co_await who->fd_table;
    FdTable &s = guard.data();
    for (uint64_t fd = 0; fd < FdTable::MAX_FDS; fd++) {
      if (s.close_on_exec[fd]) {
        s.files[fd] = nullptr;
        s.close_on_exec[fd] = false;
      }
    }
  }
  // handlers go back to the default, ignored signals stay ignored
  {
    auto guard = co_await who->sig_actions;
    for (SigAction &action : guard.data().actions) {
      if (action.handler != SIG_IGN) {
        action = SigAction{};
      }
    }
  }
  co_await VMM::munmap(who, (void *)VA_START.va(),
                       VA_END.va() - VA_START.va());

  const uint64_t entry = co_await ELF::load(who, program);
  if (entry == 0 ||
      co_await LaunchPad::liftoff(thread, entry, args.argv, args.envp) != 0) {
    who.exit_group(wait_status::killed(wait_status::SIGSEGV));
  }
  co_return 0;
}

} // namespace

sync<int64_t> Syscall::execve(Thread thread) {
  co_return co_await transplant(thread, Path::AT_FDCWD,
                                thread->state.arg<0, VA>(),
                                thread->state.arg<1, VA>(),
                                thread->state.arg<2, VA>(), 0);
}

sync<int64_t> Syscall::execveat(Thread thread) {
  co_return co_await transplant(
      thread, thread->state.arg<0, int>(), thread->state.arg<1, VA>(),
      thread->state.arg<2, VA>(), thread->state.arg<3, VA>(),
      thread->state.arg<4, int>());
}
