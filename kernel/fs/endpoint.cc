#include "fs/endpoint.h"

#include "io/console.h"
#include "lib/debug.h"
#include "lib/errno.h"
#include "lib/print.h"
#include "proc/pcb.h"
#include "sched/async.h"

namespace {

// The most one write sends: the rest is a short write.
//   Q: Why copy the bytes in instead of sending them from the user's page?
//   Q: Why does a bigger MAX_WRITE make the coroutine's frame bigger?
constexpr uint64_t MAX_WRITE = 256;

// stderr: the debug output (COM1), with the kernel's own prints, under
// KPRINT's lock.
//   Q: Why hold the lock for the whole write?
//   Q: Why is busy-waiting (putch) acceptable here but not for stdout?
void debug_write(const char *bytes, uint64_t n) {
  impl::print_lock();
  for (uint64_t i = 0; i < n; i++) {
    putch(bytes[i]);
  }
  impl::print_unlock();
}

// Copies up to MAX_WRITE bytes of buf into bytes: how many, or EFAULT.
sync<int64_t> copy_from_user(Process who, VA buf, uint64_t len, char *bytes) {
  const uint64_t n = len < MAX_WRITE ? len : MAX_WRITE;
  if (!co_await VMM::copy_in(who, bytes, buf, n)) {
    co_return Errno::EFAULT;
  }
  co_return int64_t(n);
}

} // namespace

sync<int64_t> File::read_into(Process, VA, uint64_t) {
  co_return Errno::EBADF;
}

sync<int64_t> File::write_from(Process, VA, uint64_t) {
  co_return Errno::EBADF;
}

sync<int64_t> File::seek(int64_t, unsigned) {
  co_return Errno::ESPIPE;
}

sync<std::expected<StrongRef<Node>, int64_t>> File::map_source() {
  co_return std::unexpected(Errno::ENODEV);
}

// only regular files can be mapped
sync<std::expected<StrongRef<Node>, int64_t>> RegularFile::map_source() {
  if (!co_await inode->is_file()) {
    co_return std::unexpected(Errno::ENODEV);
  }
  co_return inode;
}

// One character, raw: no echo, no line editing.
//   Q: Why does it return after one character instead of filling buf?
//   Q: What does the thread do while it waits for a key, and its core?
//   Q: Why read the key before touching buf?
sync<int64_t> StdinFile::read_into(Process who, VA buf, uint64_t) {
  const char ch = co_await Console::getch();
  if (ch == Console::EOF_CHAR) {
    co_return 0; // end of file
  }
  const bool copied = co_await VMM::copy_out(who, buf, &ch, 1);
  co_return copied ? 1 : Errno::EFAULT;
}

sync<int64_t> StdoutFile::write_from(Process who, VA buf, uint64_t len) {
  char bytes[MAX_WRITE];
  const int64_t n = co_await copy_from_user(who, buf, len, bytes);
  if (n > 0) {
    co_await Console::write(bytes, uint64_t(n));
  }
  co_return n;
}

sync<int64_t> StderrFile::write_from(Process who, VA buf, uint64_t len) {
  char bytes[MAX_WRITE];
  const int64_t n = co_await copy_from_user(who, buf, len, bytes);
  if (n > 0) {
    debug_write(bytes, uint64_t(n));
  }
  co_return n;
}

sync<int64_t> RegularFile::read_into(Process who, VA buf, uint64_t len) {
  if (access == WRITE_ONLY) {
    co_return Errno::EBADF;
  }
  if (co_await inode->is_dir()) {
    co_return Errno::EISDIR;
  }
  auto guard = co_await offset;
  uint64_t &at = guard.data();
  const uint64_t size = co_await inode->size_in_bytes();
  if (at >= size) {
    co_return 0; // end of file
  }
  // never read past the end of the file
  uint64_t n = size - at;
  if (n > len) {
    n = len;
  }

  // one cached page at a time, straight from its frame into buf
  uint64_t copied = 0;
  while (copied < n) {
    const uint64_t pos = at + copied;
    const uint32_t index = uint32_t(pos / FRAME_SIZE);
    const uint64_t in_page = pos % FRAME_SIZE;
    uint64_t piece = FRAME_SIZE - in_page; // what's left of this page
    if (piece > n - copied) {
      piece = n - copied;
    }
    CachedPage *page = co_await inode->get_page(index);
    const char *from = (const char *)VA{page->frame}.va() + in_page;
    if (!co_await VMM::copy_out(who, VA{buf.va() + copied}, from, piece)) {
      break; // a bad address in buf: keep what was copied before it
    }
    copied += piece;
  }
  if (copied == 0) {
    co_return Errno::EFAULT;
  }
  at += copied;
  co_return int64_t(copied);
}

sync<int64_t> RegularFile::write_from(Process who, VA buf, uint64_t len) {
  if (access == READ_ONLY) {
    co_return Errno::EBADF;
  }
  if (co_await inode->is_dir()) {
    co_return Errno::EISDIR;
  }
  auto guard = co_await offset;
  uint64_t &at = guard.data();

  // one cached page at a time, straight from buf into its frame
  // pages past the end of the file come from the cache as zeros, so a
  // write past the end just fills them in
  uint64_t copied = 0;
  while (copied < len) {
    const uint64_t pos = at + copied;
    const uint32_t index = uint32_t(pos / FRAME_SIZE);
    const uint64_t in_page = pos % FRAME_SIZE;
    uint64_t piece = FRAME_SIZE - in_page; // what's left of this page
    if (piece > len - copied) {
      piece = len - copied;
    }
    CachedPage *page = co_await inode->get_page(index);
    char *to = (char *)VA{page->frame}.va() + in_page;
    if (!co_await VMM::copy_in(who, to, VA{buf.va() + copied}, piece)) {
      break; // a bad address in buf: keep what was copied before it
    }
    copied += piece;
  }
  if (copied == 0) {
    co_return Errno::EFAULT;
  }
  at += copied;

  // the file grew: the new size lives only in memory
  if (at > inode->data.size_low) {
    inode->data.size_low = uint32_t(at);
  }
  co_return int64_t(copied);
}

sync<int64_t> RegularFile::seek(int64_t delta, unsigned whence) {
  auto guard = co_await offset;
  uint64_t &at = guard.data();
  int64_t base = 0;
  switch (whence) {
  case 0: // SEEK_SET
    break;
  case 1: // SEEK_CUR
    base = int64_t(at);
    break;
  case 2: // SEEK_END
    base = int64_t(co_await inode->size_in_bytes());
    break;
  default:
    co_return Errno::EINVAL;
  }
  int64_t new_offset = 0;
  if (__builtin_add_overflow(base, delta, &new_offset)) {
    co_return Errno::EOVERFLOW;
  }
  if (new_offset < 0) {
    co_return Errno::EINVAL;
  }
  at = uint64_t(new_offset);
  co_return new_offset;
}

sync<int64_t> PipeReadEnd::read_into(Process who, VA buf, uint64_t len) {
  while (true) {
    // read before looking at the buffer, so no data is missed
    const bool writer_gone = !pipe->writer_alive.get();
    {
      auto guard = co_await pipe->buffer;
      Buffer &b = guard.data();
      if (b.count > 0) {
        const uint64_t n = len < b.count ? len : b.count;
        if (!co_await VMM::copy_out(who, buf, b.data, n)) {
          co_return Errno::EFAULT;
        }
        b.drop(n);
        co_return int64_t(n);
      }
      if (writer_gone) {
        co_return 0; // end of file
      }
    }
    co_await yield();
  }
}

sync<int64_t> PipeWriteEnd::write_from(Process who, VA buf, uint64_t len) {
  uint64_t done = 0;
  while (done < len) {
    char bytes[MAX_WRITE];
    const int64_t n =
        co_await copy_from_user(who, VA{buf.va() + done}, len - done, bytes);
    if (n < 0) {
      co_return done > 0 ? int64_t(done) : n;
    }
    // wait until the whole piece fits, so it goes in at once
    while (true) {
      if (!pipe->reader_alive.get()) {
        co_return done > 0 ? int64_t(done) : Errno::EPIPE;
      }
      {
        auto guard = co_await pipe->buffer;
        Buffer &b = guard.data();
        if (b.space() >= uint64_t(n)) {
          b.put(bytes, uint64_t(n));
          break;
        }
      }
      co_await yield();
    }
    done += uint64_t(n);
  }
  co_return int64_t(done);
}
