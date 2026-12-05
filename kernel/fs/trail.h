#pragma once

#include "fs/ext2.h"
#include "lib/shared.h"
#include "mm/vmm.h"
#include "sched/sync.h"
#include <cstdint>
#include <expected>

class Process;

// Paths: copying them in from user memory and walking them in ext2.
namespace Path {

// PATH_MAX: the longest path, its 0 included.
constexpr uint64_t PATH_CAP = 4096;

// The cwd for relative paths
constexpr int AT_FDCWD = -100;

// Copies the 0-terminated path at src into into: its length, or -errno.
sync<int64_t> copy_path(Process who, VA src, char *into);

// Copies a 0-terminated string of up to cap bytes, too_long past that
sync<int64_t> copy_bounded(Process who, VA src, char *into, uint64_t cap,
                           int64_t too_long);

// The node path names, starting at dir unless it's absolute. Symlinks on the
// way are followed; one at the end only if chase_last.
sync<std::expected<StrongRef<Node>, int64_t>>
lookup(Process who, StrongRef<Node> dir, const char *path, bool chase_last);

// Like lookup but relative paths start at dirfd like openat
sync<std::expected<StrongRef<Node>, int64_t>>
lookup_at(Process who, int dirfd, const char *path, bool chase_last);

} // namespace Path
