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

// read(fd, buf, len): from whatever fd names.
sync<int64_t> Syscall::read(Thread thread) {
  const unsigned fd = thread->state.arg<0, unsigned>();
  const VA buf = thread->state.arg<1, VA>();
  const uint64_t len = thread->state.arg<2, uint64_t>();
  const StrongRef<File> source = co_await thread->process->endpoint_at(fd);
  if (source == nullptr) {
    co_return EBADF;
  }
  if (!user_range(buf.va(), len)) {
    co_return EFAULT;
  }
  // Nothing to read: Linux returns 0 without waiting.
  if (len == 0) {
    co_return 0;
  }
  co_return co_await source->read_into(thread->process, buf, len);
}
