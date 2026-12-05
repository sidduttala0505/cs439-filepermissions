#include "fs/trail.h"

#include "arch/machine.h"
#include "boot/kernel_main.h"
#include "fs/perm.h"
#include "lib/errno.h"
#include "proc/pcb.h"

namespace {

// NAME_MAX: the longest single name in a path.
constexpr uint64_t NAME_CAP = 255;
// How many symlinks one lookup may follow before it's ELOOP (like Linux).
constexpr int MAX_SYMLINKS = 40;

using Found = std::expected<StrongRef<Node>, int64_t>;

sync<Found> walk_path(Process who, StrongRef<Node> dir, const char *path,
                      bool chase_last, int &symlinks_followed) {
  const StrongRef<Ext2> fs = mounted_fs();
  if (*path == 0) {
    co_return std::unexpected(Errno::ENOENT);
  }
  StrongRef<Node> cur = (*path == '/') ? fs->root : dir;

  while (true) {
    while (*path == '/') {
      path++;
    }
    if (*path == 0) {
      co_return cur;
    }
    if (!co_await cur->is_dir()) {
      co_return std::unexpected(Errno::ENOTDIR);
    }
    // need x to go through a directory
    if (!allowed(who, cur, 1)) {
      co_return std::unexpected(Errno::EACCES);
    }

    // the next name
    uint64_t len = 0;
    while (path[len] != 0 && path[len] != '/') {
      len++;
    }
    if (len > NAME_CAP) {
      co_return std::unexpected(Errno::ENAMETOOLONG);
    }
    char name[NAME_CAP + 1];
    memcpy(name, path, len);
    name[len] = 0;
    path += len;

    const uint32_t number = co_await cur->find(name);
    if (number == 0) {
      co_return std::unexpected(Errno::ENOENT);
    }
    StrongRef<Node> next = co_await fs->get_node(number);

    const char *after = path;
    while (*after == '/') {
      after++;
    }
    const bool last = *after == 0;
    const bool slashed = *path == '/'; // "name/" must be a directory

    if (co_await next->is_symlink() && (!last || chase_last || slashed)) {
      if (++symlinks_followed > MAX_SYMLINKS) {
        co_return std::unexpected(Errno::ELOOP);
      }
      // the target, walked from the directory that holds the link
      const uint32_t size = co_await next->size_in_bytes();
      char *target = new char[size + 1];
      co_await next->get_symbol(target);
      target[size] = 0;
      Found landed =
          co_await walk_path(who, cur, target, true, symlinks_followed);
      delete[] target;
      if (!landed) {
        co_return landed;
      }
      next = *landed;
    }

    if (last && slashed && !co_await next->is_dir()) {
      co_return std::unexpected(Errno::ENOTDIR);
    }
    cur = next;
  }
}

} // namespace

sync<int64_t> Path::copy_bounded(Process who, VA src, char *into,
                                 uint64_t cap, int64_t too_long) {
  uint64_t got = 0;
  while (got < cap) {
    // up to the end of src's page: the next one may not be mapped
    const uint64_t at = src.va() + got;
    uint64_t piece = FRAME_SIZE - at % FRAME_SIZE;
    piece = piece < cap - got ? piece : cap - got;
    if (!co_await VMM::copy_in(who, into + got, VA{at}, piece)) {
      co_return Errno::EFAULT;
    }
    for (uint64_t i = 0; i < piece; i++) {
      if (into[got + i] == 0) {
        co_return int64_t(got + i);
      }
    }
    got += piece;
  }
  co_return too_long;
}

sync<int64_t> Path::copy_path(Process who, VA src, char *into) {
  co_return co_await copy_bounded(who, src, into, PATH_CAP,
                                  Errno::ENAMETOOLONG);
}

sync<Found> Path::lookup_at(Process who, int dirfd, const char *path,
                            bool chase_last) {
  StrongRef<Node> from = mounted_fs()->root;
  if (path[0] != '/' && dirfd == AT_FDCWD) {
    auto guard = co_await who->cwd;
    if (guard.data() != nullptr) {
      from = guard.data();
    }
  }
  // an absolute path ignores dirfd even a bad one
  if (path[0] != '/' && dirfd != AT_FDCWD) {
    const StrongRef<File> e = co_await who->endpoint_at(uint64_t(dirfd));
    if (e == nullptr) {
      co_return std::unexpected(Errno::EBADF);
    }
    from = e->get_inode();
    if (from == nullptr || !co_await from->is_dir()) {
      co_return std::unexpected(Errno::ENOTDIR);
    }
  }
  co_return co_await lookup(who, from, path, chase_last);
}

sync<Found> Path::lookup(Process who, StrongRef<Node> dir, const char *path,
                         bool chase_last) {
  int symlinks_followed = 0;
  co_return co_await walk_path(who, dir, path, chase_last, symlinks_followed);
}
