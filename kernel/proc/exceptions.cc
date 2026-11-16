// CPU exceptions other than page faults (machine.S's trap stubs)

#include "arch/machine.h"
#include "lib/print.h"
#include "proc/ccb.h"
#include "proc/pcb.h"
#include "proc/signal.h"
#include "proc/tcb.h"
#include <cstdint>
#include <utility>

namespace {

int signal_for(uint64_t vector) {
  switch (vector) {
  case 0:  // divide error
  case 16: // x87 error
  case 19: // SIMD error
    return wait_status::SIGFPE;
  case 6: // invalid opcode
    return wait_status::SIGILL;
  case 1: // debug
  case 3: // breakpoint
    return wait_status::SIGTRAP;
  default:
    return wait_status::SIGSEGV;
  }
}

// Kills the current thread's process.
[[gnu::noinline]] void kill_current(uint64_t vector, uint64_t error_code) {
  Thread thread = Thread::current();
  const Process process = thread->process;
  if (process->stale(thread->era)) {
    thread->clear_child_tid = nullptr;
    std::move(thread).exit(0);
    return;
  }
  if (signal_for(vector) == wait_status::SIGSEGV) {
    // #GP and the like: a SIGSEGV, which may have a handler
    (void)fault_signal(std::move(thread), 0, SI_KERNEL);
    return;
  }
  KPRINT("pid ? tid ?: exception ? (error ?), pc=?\n", Dec(process->pid),
         Dec(thread->tid), Dec(vector), error_code, thread->state.rip);
  process.exit_group(wait_status::killed(signal_for(vector)));
  std::move(thread).exit(0);
}

} // namespace

extern "C" [[noreturn]] void userException(uint64_t vector,
                                           uint64_t error_code) {
  sti();
  kill_current(vector, error_code);
  CCB::restart_event_loop();
}

extern "C" [[noreturn]] void kernelException(uint64_t vector,
                                             uint64_t error_code,
                                             uint64_t rip) {
  KPANIC("kernel exception ? (error ?), pc=?\n", Dec(vector), error_code, rip);
}
