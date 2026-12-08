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

#include "arch/gdt.h"
#include "arch/machine.h"
#include "arch/x86_64.h"
#include "proc/ccb.h"
#include "proc/pcb.h"
#include "proc/signal.h"
#include "proc/tcb.h"
#include <utility>

// the entry point, in machine.S
extern "C" void syscallEntry_();

namespace {

// sysret's selector base: SS = base + 8, CS = base + 16.
//   Q: Why must the user data segment come right before user code?
constexpr uint64_t SYSRET_BASE = (GDT::USER_DS & ~3) - 8;
static_assert((SYSRET_BASE + 8) == (GDT::USER_DS & ~3));
static_assert((SYSRET_BASE + 16) == (GDT::USER_CS & ~3));
// syscall loads CS from STAR[47:32] and SS = CS + 8
static_assert(GDT::KERNEL_DS == GDT::KERNEL_CS + 8);

// RFLAGS bits cleared on entry: TF, IF, DF, AC.
//   Q: Why must IF and DF be clear when the kernel starts?
constexpr uint64_t ENTRY_FLAGS_MASK = 0x100 | 0x200 | 0x400 | 0x40000;

// After this many direct returns, the thread takes its turn anyway.
//   Q: Without preemption, why is this needed?
constexpr uint32_t DIRECT_RETURNS = 64;

// A system call this kernel doesn't have.
sync<int64_t> no_such_call() { co_return Syscall::ENOSYS; }

} // namespace

void Syscall::init_core() {
  Msr::IA32_LSTAR().write(uint64_t(syscallEntry_));
  Msr::IA32_STAR().write((SYSRET_BASE << 48) |
                         (uint64_t(GDT::KERNEL_CS) << 32));
  Msr::I32_FMASK().write(ENTRY_FLAGS_MASK);
}

// Runs the thread's system call.
//   Q: Why can't the thread's process go away during the call?
//   Q: Which part of the thread's state changes?
sync<int64_t> Syscall::dispatch(Thread thread, uint32_t number) {
  switch (number) {
  case READ:
    return read(std::move(thread));
  case WRITE:
    return write(std::move(thread));
  case OPEN:
    return open(std::move(thread));
  case OPENAT:
    return openat(std::move(thread));
  case CLOSE:
    return close(std::move(thread));
  case LSEEK:
    return lseek(std::move(thread));
  case GETPID:
    return getpid(std::move(thread));
  case GETTID:
    return gettid(std::move(thread));
  case GETPPID:
    return getppid(std::move(thread));
  case FORK:
    return fork(std::move(thread));
  case WAIT4:
    return wait4(std::move(thread));
  case EXECVE:
    return execve(std::move(thread));
  case EXECVEAT:
    return execveat(std::move(thread));
  case REBOOT:
    return reboot(std::move(thread));
  case MMAP:
    return mmap(std::move(thread));
  case MUNMAP:
    return munmap(std::move(thread));
  case CLONE3:
    return clone3(std::move(thread));
  case DUP3:
    return dup3(std::move(thread));
  case PIPE2:
    return pipe2(std::move(thread));
  case CHDIR:
    return chdir(std::move(thread));
  case GETCWD:
    return getcwd(std::move(thread));
  case RT_SIGACTION:
    return rt_sigaction(std::move(thread));
  case RT_SIGRETURN:
    return rt_sigreturn(std::move(thread));
  case KILL:
    return kill(std::move(thread));
  case ALARM:
    return alarm(std::move(thread));
  case NANOSLEEP:
    return nanosleep(std::move(thread));
  case FUTEX:
    return futex(std::move(thread));
  case CHMOD:
    return chmod(std::move(thread));
  case CHOWN:
    return chown(std::move(thread));
  case GETUID:
    return getuid(std::move(thread));
  case GETEUID:
    return geteuid(std::move(thread));
  case GETGID:
    return getgid(std::move(thread));
  case GETEGID:
    return getegid(std::move(thread));
  case SETUID:
    return setuid(std::move(thread));
  case SETGID:
    return setgid(std::move(thread));
  default:
    return no_such_call();
  }
}

sync<void> Syscall::finish(Thread thread, sync<int64_t> call) {
  thread->state.rax = uint64_t(co_await call);
  thread->direct_returns = 0;
  std::move(thread).schedule();
}

// Starts the system call; true if the thread can go straight back.
//   Q: What are the three ways it can go on when it returns false?
//   Q: Why must this be its own noinline function?
//   Q: How does sync's peek decide between the two paths?
[[gnu::noinline]] bool Syscall::start() {
  const Thread thread = Thread::current();
  const Process process = thread->process;
  SavedState &state = thread->state;
  // Like Linux: the number is EAX, RAX's high half doesn't count.
  //   Q: Why is -1 still not a system call?
  const uint32_t number = uint32_t(state.rax);
  if (process->exiting()) {
    // exit_group from another thread: this one ends instead
    thread.exit(0);
    return false;
  }
  if (process->stale(thread->era)) {
    // another thread's execve replaced the program
    thread->clear_child_tid = nullptr;
    thread.exit(0);
    return false;
  }
  if (number == EXIT) {
    thread.exit(int64_t(state.rdi));
    return false;
  }
  if (number == EXIT_GROUP) {
    process.exit_group(wait_status::exited(int64_t(state.rdi)));
    thread.exit(int64_t(state.rdi));
    return false;
  }

  if (number == SCHED_YIELD) {
    // its whole point: the others in the ready queue go first
    state.rax = 0;
    thread->direct_returns = 0;
    thread.demote();
    return false;
  }

  sync<int64_t> call = dispatch(thread, number);
  const auto result = call.peek();
  if (!result) {
    // it waits: it goes on by itself, and makes the thread runnable
    (void)finish(thread, std::move(call));
    return false;
  }
  state.rax = uint64_t(*result);

  if (signal_deliverable(thread)) {
    thread->direct_returns = 0;
    thread.schedule();
    return false;
  }

  if (++thread->direct_returns >= DIRECT_RETURNS || process->exiting()) {
    // Its turn in the ready queue (it ends instead if exiting).
    thread->direct_returns = 0;
    thread.demote();
    return false;
  }
  return true;
}

// The system call's C++ entry, from syscallEntry_.
//   Q: Which stack does it run on, and what's on it?
//   Q: When does it not return, and how does the thread go on then?
extern "C" const SavedState *syscallEntry() {
  sti();
  if (!Syscall::start()) {
    CCB::restart_event_loop();
  }
  return Thread::prepare_return();
}
