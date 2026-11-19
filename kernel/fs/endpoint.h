#pragma once

#include "fs/ext2.h"
#include "fs/pipe.h"
#include "lib/shared.h"
#include "mm/vmm.h"
#include "sched/mutex.h"
#include "sched/sync.h"
#include <cstdint>
#include <expected>
#include <utility>

class Process;

// What an fd names: the console, the debug port or an ext2 file.
class File {
public:
  virtual ~File() {}

  // Bytes moved, or -errno. Neither works unless a kind overrides it.
  virtual sync<int64_t> read_into(Process who, VA buf, uint64_t len);
  virtual sync<int64_t> write_from(Process who, VA buf, uint64_t len);

  // lseek: the new offset, or -errno (ESPIPE unless overridden)
  virtual sync<int64_t> seek(int64_t delta, unsigned whence);

  // The ext2 node behind it, if any.
  virtual StrongRef<Node> get_inode() { return {}; }

  // What mmap maps for this fd
  virtual sync<std::expected<StrongRef<Node>, int64_t>>
  map_source(bool shared_write);
};

// stdin: the console's keys
class StdinFile : public File {
public:
  sync<int64_t> read_into(Process who, VA buf, uint64_t len) override;
};

// stdout: the console
class StdoutFile : public File {
public:
  sync<int64_t> write_from(Process who, VA buf, uint64_t len) override;
};

// stderr: the debug output
class StderrFile : public File {
public:
  sync<int64_t> write_from(Process who, VA buf, uint64_t len) override;
};

// An open ext2 file
class RegularFile : public File {
public:
  // open's access modes (the O_ACCMODE bits of its flags)
  static constexpr int READ_ONLY = 0;
  static constexpr int WRITE_ONLY = 1;
  static constexpr int READ_WRITE = 2;

  const StrongRef<Node> inode;
  const int access;          // one of the modes above
  Mutex<uint64_t> offset{0}; // shared by every fd that names it

  RegularFile(StrongRef<Node> inode, int access)
      : inode(std::move(inode)), access(access) {}

  // both go through the inode's page cache, never the disk
  sync<int64_t> read_into(Process who, VA buf, uint64_t len) override;
  sync<int64_t> write_from(Process who, VA buf, uint64_t len) override;
  sync<int64_t> seek(int64_t delta, unsigned whence) override;
  StrongRef<Node> get_inode() override { return inode; }
  sync<std::expected<StrongRef<Node>, int64_t>>
  map_source(bool shared_write) override;
};

// A pipe's read end
class PipeReadEnd : public File {
public:
  const StrongRef<Pipe> pipe;

  explicit PipeReadEnd(StrongRef<Pipe> pipe) : pipe(std::move(pipe)) {}
  ~PipeReadEnd() override { pipe->reader_alive.set(false); }

  sync<int64_t> read_into(Process who, VA buf, uint64_t len) override;
};

// A pipe's write end
class PipeWriteEnd : public File {
public:
  const StrongRef<Pipe> pipe;

  explicit PipeWriteEnd(StrongRef<Pipe> pipe) : pipe(std::move(pipe)) {}
  ~PipeWriteEnd() override { pipe->writer_alive.set(false); }

  sync<int64_t> write_from(Process who, VA buf, uint64_t len) override;
};

// A process's fds: files[fd], nullptr when free.
struct FdTable {
  static constexpr uint64_t MAX_FDS = 256;
  StrongRef<File> files[MAX_FDS];
  bool close_on_exec[MAX_FDS] = {}; // O_CLOEXEC
};
