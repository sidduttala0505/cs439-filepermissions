#pragma once

#include "arch/saved_state.h"
#include "sched/sync.h"
#include <cstddef>
#include <cstdint>

class Thread;

// Signals

constexpr int SIGINT = 2;
constexpr int SIGUSR1 = 10;
constexpr int SIGSEGV = 11;
constexpr int SIGALRM = 14;
constexpr int SIGTERM = 15;

// Big enough to index by signal number
constexpr int NSIG = 16;

// A signal's bit in a mask
constexpr uint64_t sig_bit(int sig) { return uint64_t(1) << (sig - 1); }

// The only signals this kernel has
constexpr uint64_t SIG_SUPPORTED = sig_bit(SIGINT) | sig_bit(SIGUSR1) |
                                   sig_bit(SIGSEGV) | sig_bit(SIGALRM) |
                                   sig_bit(SIGTERM);

constexpr uint64_t SA_SIGINFO = 0x4;
constexpr uint64_t SA_RESTORER = 0x04000000;
constexpr uint64_t SA_RESTART = 0x10000000;

constexpr uint64_t SIG_DFL = 0;
constexpr uint64_t SIG_IGN = 1;

// What rt_sigaction passes
struct SigAction {
  uint64_t handler = SIG_DFL;
  uint64_t flags = 0;
  uint64_t restorer = 0;
  uint64_t mask = 0;
};
static_assert(sizeof(SigAction) == 32);

struct SigTable {
  SigAction actions[NSIG];
};

// What a SA_SIGINFO handler gets as its second argument (Linux's size)
struct SigInfo {
  int32_t si_signo;
  int32_t si_errno;
  int32_t si_code;
  int32_t pad;
  uint64_t si_from; // the sender's pid (kill), or the faulting address
  int32_t unused[26];
};
static_assert(sizeof(SigInfo) == 128);
static_assert(offsetof(SigInfo, si_from) == 16);

// si_code values (Linux's)
constexpr int SI_USER = 0;       // sent by kill
constexpr int SI_KERNEL = 0x80;  // sent by the kernel (alarm, #GP)
constexpr int SEGV_MAPERR = 1;   // nothing mapped there
constexpr int SEGV_ACCERR = 2;   // mapped, but not allowed

// What delivery puts on the user's stack, right above the return address
struct SigFrame {
  SigInfo info;
  SavedState saved; // the interrupted user state, floating point included
  uint64_t blocked; // the blocked set before the handler
};

// Checks if a signal waiting that thread can take now
bool signal_deliverable(const Thread &thread);

// Takes one such signal and acts on it, then schedules the thread
sync<void> deliver_signal(Thread thread);

// A user fault the kernel can't fix - runs the SIGSEGV handler
// addr and code go in the handler's siginfo
sync<void> fault_signal(Thread thread, uint64_t addr, int code);
