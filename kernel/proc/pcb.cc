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

#include "proc/pcb.h"

#include "lib/errno.h"
#include "mm/vmm.h"
#include "sched/spin_lock.h"
#include <utility>

PCB::PCB(uint64_t cr3, uint64_t pid, impl::VME *vmes)
    : pid(pid), cr3(cr3), vmes(vmes) {}

sync<StrongRef<File>> PCB::endpoint_at(uint64_t fd) {
  if (fd >= FdTable::MAX_FDS) {
    co_return {};
  }
  auto guard = co_await fd_table;
  co_return guard.data().files[fd]; // a copy: it outlives a close
}

sync<int64_t> PCB::install_fd(StrongRef<File> e, bool close_on_exec) {
  auto guard = co_await fd_table;
  FdTable &s = guard.data();
  for (uint64_t fd = 0; fd < FdTable::MAX_FDS; fd++) {
    if (s.files[fd] == nullptr) {
      s.files[fd] = std::move(e);
      s.close_on_exec[fd] = close_on_exec;
      co_return int64_t(fd);
    }
  }
  co_return Errno::EMFILE;
}

sync<int64_t> PCB::close_fd(uint64_t fd) {
  if (fd >= FdTable::MAX_FDS) {
    co_return Errno::EBADF;
  }
  StrongRef<File> gone{};
  {
    auto guard = co_await fd_table;
    FdTable &s = guard.data();
    if (s.files[fd] == nullptr) {
      co_return Errno::EBADF;
    }
    gone = std::move(s.files[fd]);
    s.close_on_exec[fd] = false;
  }
  co_return 0; // gone lets go of it here outside the lock
}

sync<int64_t> PCB::dup_fd(uint64_t oldfd, uint64_t newfd, bool close_on_exec) {
  if (oldfd >= FdTable::MAX_FDS || newfd >= FdTable::MAX_FDS) {
    co_return Errno::EBADF;
  }
  StrongRef<File> gone{};
  {
    auto guard = co_await fd_table;
    FdTable &s = guard.data();
    if (s.files[oldfd] == nullptr) {
      co_return Errno::EBADF;
    }
    gone = std::move(s.files[newfd]); // newfd's old file, if any
    s.files[newfd] = s.files[oldfd];  // a copy
    s.close_on_exec[newfd] = close_on_exec;
  }
  co_return int64_t(newfd); // gone lets go of newfd's old file here
}

sync<int64_t> PCB::futex_wake(uint64_t addr, int64_t n) {
  int64_t count = 0;
  auto guard = co_await futex_queue;
  FutexWaiter *&head = guard.data();

  FutexWaiter *prev = nullptr;
  FutexWaiter *w = head;
  while (w != nullptr && count < n) {
    FutexWaiter *const next = w->next;
    if (w->addr == addr) {
      // off the queue first: once woken, its coroutine may end
      if (prev == nullptr) {
        head = next;
      } else {
        prev->next = next;
      }
      w->next = nullptr;
      w->woken.set(true);
      count++;
    } else {
      prev = w;
    }
    w = next;
  }
  co_return count;
}

uint64_t PCB::elder() const {
  if (parent_exit_status == nullptr || parent_exit_status.peek()) {
    return elder_pid == 0 ? 0 : 1; // orphans belong to init
  }
  return elder_pid;
}

void PCB::announce_doom() {
  if (!doom_sent) {
    doom_sent = true;
    std::move(doom_setter).set(0);
  }
}

PCB::~PCB() {
  Process::forget(pid);
  announce_doom();
  // drop the tickets of children it never waited for
  ChildEntry *h = brood.unshared();
  while (h != nullptr) {
    ChildEntry *const next = h->next;
    delete h;
    h = next;
  }
  // close its files before its parent hears it exited, so a pipe's other end
  FdTable &table = fd_table.unshared();
  for (uint64_t fd = 0; fd < FdTable::MAX_FDS; fd++) {
    table.files[fd] = nullptr;
  }
  cwd.unshared() = nullptr;
  // nobody can use its memory any more, no TLB has it (see VMM::free_memory)
  VMM::free_memory(cr3, vmes);
  // exit_group's if there was one, its leader's otherwise (like Linux)
  std::move(exit_setter).set(exiting_ ? group_status : leader_status);
  // the process is done (see Process::create)
  impl::finished.fetch_add(1);
}
