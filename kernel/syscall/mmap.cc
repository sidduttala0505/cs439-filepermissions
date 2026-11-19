/* Copyright (C) 2026 Ahmed Gheith and contributors.
 *
 * Use restricted to classroom projects.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY
 * SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN ACTION
 * OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF OR IN
 * CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

#include "syscall/syscall.h"

#include "mm/vmm.h"
#include "proc/pcb.h"
#include "proc/process.h"
#include "proc/tcb.h"

// mmap in the process's address space, anonymous or a private file mapping
//   Q: Why is the offset checked before anything else?
//   Q: When does it wait?
sync<int64_t> Syscall::mmap(Thread thread) {
  const uint64_t addr = thread->state.arg<0, uint64_t>();
  const uint64_t length = thread->state.arg<1, uint64_t>();
  const uint64_t prot = thread->state.arg<2, uint64_t>();
  const uint64_t flags = thread->state.arg<3, uint64_t>();
  const unsigned fd = thread->state.arg<4, unsigned>();
  const uint64_t offset = thread->state.arg<5, uint64_t>();
  if ((offset & (FRAME_SIZE - 1)) != 0) {
    co_return EINVAL;
  }

  // anonymous memory ignores fd even a bad one
  StrongRef<Node> source{};
  if ((flags & VMM::MAP_ANONYMOUS) == 0) {
    const StrongRef<File> e = co_await thread->process->endpoint_at(fd);
    if (e == nullptr) {
      co_return EBADF;
    }
    // the file checks its own open mode
    bool is_shared = (flags & VMM::MAP_TYPE) == VMM::MAP_SHARED;
    bool wants_write = (prot & VMM::PROT_WRITE) != 0;
    const auto node = co_await e->map_source(is_shared && wants_write);
    if (!node) {
      co_return node.error();
    }
    source = *node;
  }

  // the VME keeps source alive so closing fd later is fine
  const std::expected<void *, int64_t> p =
      co_await VMM::mmap(thread->process, (void *)addr, length, int(prot),
                         int(flags), source, offset);
  co_return p ? int64_t(*p) : p.error();
}
