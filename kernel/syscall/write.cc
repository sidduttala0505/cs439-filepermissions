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

// write(fd, buf, len): to whatever fd names.
//   Q: How much of buf does it send?
//   Q: What does it return for any other fd?
sync<int64_t> Syscall::write(Thread thread) {
  const unsigned fd = thread->state.arg<0, unsigned>();
  const VA buf = thread->state.arg<1, VA>();
  const uint64_t len = thread->state.arg<2, uint64_t>();
  const StrongRef<File> sink = co_await thread->process->endpoint_at(fd);
  if (sink == nullptr) {
    co_return EBADF;
  }
  if (!user_range(buf.va(), len)) {
    co_return EFAULT;
  }
  if (len == 0) {
    co_return 0;
  }
  co_return co_await sink->write_from(thread->process, buf, len);
}
