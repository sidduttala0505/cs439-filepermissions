#include "syscall/syscall.h"

#include "mm/vmm.h"
#include "proc/pcb.h"
#include "proc/signal.h"
#include "proc/tcb.h"

// CF, PF, AF, ZF, SF, TF, DF, OF, AC
static constexpr uint64_t USER_FLAGS = 0x1 | 0x4 | 0x10 | 0x40 | 0x80 | 0x100 | 0x400 | 0x800 | 0x40000;

// puts back the state and blocked set that delivery saved in the frame
sync<int64_t> Syscall::rt_sigreturn(Thread thread) {
  const Process who = thread->process;
  SavedState &state = thread->state;

  // the handler's ret popped the restorer, so rsp is at the frame
  SigFrame frame;
  if (!co_await VMM::copy_in(who, &frame, VA{state.rsp}, sizeof(frame))) {
    who.exit_group(wait_status::killed(SIGSEGV));
    co_return 0;
  }

  // don't let a bad frame crash the kernel's return to user mode
  if (!user_range(frame.saved.rip, 1) || !user_range(frame.saved.rsp, 1)) {
    who.exit_group(wait_status::killed(SIGSEGV));
    co_return 0;
  }
  frame.saved.rflags = (frame.saved.rflags & USER_FLAGS) | 0x202;

  // MXCSR's top 16 bits are reserved, fxrstor faults if any is set
  uint32_t mxcsr;
  __builtin_memcpy(&mxcsr, &frame.saved.fpu[24], 4);
  mxcsr &= 0xFFFF;
  __builtin_memcpy(&frame.saved.fpu[24], &mxcsr, 4);

  // the user can't pick its own fs_base and gs_base
  const uint64_t fs_base = state.fs_base;
  const uint64_t gs_base = state.gs_base;
  state.copy_from(frame.saved);
  state.fs_base = fs_base;
  state.gs_base = gs_base;

  thread->sig_blocked = frame.blocked & SIG_SUPPORTED;

  // waiting once makes it go back through iretq
  co_await yield();
  co_return int64_t(state.rax);
}
