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

#pragma once

#include "arch/machine.h"
#include "fs/endpoint.h"
#include "lib/debug.h"
#include "lib/shared.h"
#include "mm/vmm.h"
#include "proc/ccb.h"
#include "proc/process.h"
#include "proc/signal.h"
#include "proc/thread.h"
#include "sched/async.h"
#include "sched/atomic.h"
#include "sched/event_loop.h"
#include "sched/mutex.h"
#include "sched/spin_lock.h"
#include "sched/sync.h"
#include <coroutine>
#include <cstddef>
#include <cstdint>
#include <type_traits>

// Linux wait statuses: how to make one, and what a shell shows.
//   Q: How do the W* macros in user code decode them?
namespace wait_status {

// The status for exit(code): code's low 8 bits.
constexpr int exited(int64_t code) { return int((code & 0xff) << 8); }

// The status for death by signal (no core dump).
constexpr int killed(int signal) { return signal & 0x7f; }
constexpr int SIGILL = 4;
constexpr int SIGTRAP = 5;
constexpr int SIGFPE = 8;
constexpr int SIGSEGV = 11;

// $?: the exit code, or 128 + the signal that killed it.
constexpr int shell_code(int status) {
  return (status & 0x7f) == 0 ? (status >> 8) & 0xff : 128 + (status & 0x7f);
}

} // namespace wait_status

// A child as its parent sees it
struct ChildEntry {
  uint64_t pid;
  async<int> ticket; // the child's exited
  ChildEntry *next;
};

// A thread waiting in futex, it lives in that call's coroutine
struct FutexWaiter {
  uint64_t addr;              // the user address it waits on
  Atomic<bool> woken{false};  // set by the waker, after taking it off the queue
  FutexWaiter *next = nullptr;
};

// Processes and threads: what runs, what owns memory, when it ends.
//   Q: When does a process end, and whose code is its status?
//   Q: How do other threads stop after exit_group?
//   Q: Which address space is loaded on a core, and when does it change?
//   Q: Why doesn't kernel code depend on the loaded address space?
// The process control block, reached only through a Process.
//   Q: Why can't code hold a PCB * of its own?
struct PCB {
  const uint64_t pid; // its first thread's tid, 0 for kernel()

  // The value for CR3: its PML4's physical address.
  const uint64_t cr3;
  // Its VMEs: sorted, non-overlapping, starting with a page-0 dummy.
  Mutex<impl::VME *> vmes;
  // Its open files, by fd.
  Mutex<FdTable> fd_table;
  // Its current directory, nullptr means the root.
  Mutex<StrongRef<Node>> cwd{};

  // 0 is root
  uint32_t uid = 0;
  uint32_t gid = 0;
  // effective ids, used for permission checks
  uint32_t euid = 0;
  uint32_t egid = 0;

  // Its signals, shared by its threads
  Mutex<SigTable> sig_actions{};
  // Signals sent to the process (kill, alarm), one bit each
  Atomic<uint64_t> sig_pending{0};
  // Who last sent each signal (for siginfo), 0 means the kernel
  Atomic<uint64_t> sig_sender[NSIG];
  // The jiffy SIGALRM is due, 0 if no alarm is set (fork doesn't copy it)
  Atomic<uint64_t> alarm_at{0};

  // Its threads waiting in futex, oldest first
  // no memory is shared between processes, so each has its own
  Mutex<FutexWaiter *> futex_queue{nullptr};
  // Wakes up to n of its threads waiting on addr, oldest first: how many
  sync<int64_t> futex_wake(uint64_t addr, int64_t n);

  // What fd names, or nullptr.
  sync<StrongRef<File>> endpoint_at(uint64_t fd);
  // Puts e in the lowest free fd: that fd, or EMFILE.
  sync<int64_t> install_fd(StrongRef<File> e, bool close_on_exec = false);
  // Empties fd's entry: 0, or EBADF.
  sync<int64_t> close_fd(uint64_t fd);
  // Makes newfd name what oldfd names, closing newfd's old file in the same
  sync<int64_t> dup_fd(uint64_t oldfd, uint64_t newfd, bool close_on_exec);

  // Its parent's pid and exit ticket, init has neither
  uint64_t elder_pid = 0;
  async<int> parent_exit_status{};
  // The parent's pid for getppid, 1 once the parent is gone
  uint64_t elder() const;
  // Children nobody has waited for yet
  Mutex<ChildEntry *> brood{nullptr};

  // Bumped by every execve, threads from an older era just end
  Atomic<uint64_t> era{0};
  bool stale(uint64_t thread_era) { return thread_era != era.get(); }

private:
  // Sets exited, once; only ~PCB uses it.
  //   Q: Why must it be declared before exited?
  async_setter<int> exit_setter{};
  // Sets doomed once, from exit_group or ~PCB
  async_setter<int> doom_setter{};
  bool doom_sent = false;

public:
  // The process's end: its status, once its memory is gone.
  //   Q: Why must you not wait for it while holding the process?
  const async<int> exited = exit_setter.result();
  // Set as soon as the process starts dying
  const async<int> doomed = doom_setter.result();

  PCB(const PCB &) = delete;
  PCB &operator=(const PCB &) = delete;

  // Has exit_group been called?
  bool exiting() const { return exiting_; }

private:
  // Protects its life: exiting_ and the statuses.
  SpinLock lock{};
  Atomic<bool> exiting_{false}; // written under lock, read anywhere
  // Exit statuses (see wait_status)
  int group_status = 0;  // exit_group's, if exiting_
  int leader_status = 0; // its first thread's exit, once it ended

  // Sets doomed if it isn't set yet, called under lock or from ~PCB
  void announce_doom();

  // Process does the work; only StrongRef::make builds a PCB.
  friend class Process;
  friend class StrongRef<PCB>;
  friend class impl::Middle<PCB>;
  PCB(uint64_t cr3, uint64_t pid, impl::VME *vmes);

  // The process is over: frees its memory, then sets exited.
  //   Q: Who holds the last reference, usually?
  //   Q: Why is no lock or TLB shootdown needed here?
  ~PCB();
};
