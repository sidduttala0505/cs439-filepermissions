#include "proc/launch_pad.h"

#include "arch/machine.h"
#include "lib/errno.h"
#include "proc/pcb.h"
#include "proc/tcb.h"

namespace {

uint64_t count(const char *const *list) {
  uint64_t n = 0;
  while (list[n] != nullptr) {
    n++;
  }
  return n;
}

uint64_t string_bytes(const char *const *list) {
  uint64_t bytes = 0;
  for (uint64_t i = 0; list[i] != nullptr; i++) {
    bytes += strlen(list[i]) + 1;
  }
  return bytes;
}

// Copies the strings into buf and their user addresses into slots
// Returns where the next string goes
uint64_t lay_out(const char *const *list, char *buf, uint64_t at, uint64_t base,
                 uint64_t *slots) {
  uint64_t i = 0;
  for (; list[i] != nullptr; i++) {
    const uint64_t len = strlen(list[i]) + 1;
    memcpy(buf + at, list[i], len);
    slots[i] = base + at;
    at += len;
  }
  slots[i] = 0;
  return at;
}

} // namespace

sync<std::expected<uint64_t, int64_t>>
LaunchPad::pack(Process who, uint64_t top, uint64_t room,
                const char *const *argv, const char *const *envp) {
  const uint64_t argc = count(argv);
  const uint64_t envc = count(envp);
  // argc, argv, envp and an empty auxv
  const uint64_t words = 1 + (argc + 1) + (envc + 1) + 2;
  const uint64_t text = string_bytes(argv) + string_bytes(envp);
  if (words * 8 + text + 16 > room) {
    co_return std::unexpected(Errno::E2BIG);
  }

  // rsp is 16-byte aligned and the strings sit above the words
  const uint64_t rsp = (top - text - words * 8) & ~uint64_t(15);
  const uint64_t total = top - rsp;
  char *const buf = new char[total];
  memset(buf, 0, total);

  uint64_t *const slots = (uint64_t *)buf;
  slots[0] = argc;
  uint64_t at = words * 8;
  at = lay_out(argv, buf, at, rsp, slots + 1);
  lay_out(envp, buf, at, rsp, slots + 1 + argc + 1);
  // auxv stays zero which is AT_NULL

  const bool copied = co_await VMM::copy_out(who, VA{rsp}, buf, total);
  delete[] buf;
  if (!copied) {
    co_return std::unexpected(Errno::EFAULT);
  }
  co_return rsp;
}

sync<int64_t> LaunchPad::liftoff(Thread thread, uint64_t entry,
                                 const char *const *argv,
                                 const char *const *envp) {
  const Process who = thread->process;
  const std::expected<void *, int64_t> stack =
      co_await VMM::mmap(who, nullptr, STACK_BYTES,
                         VMM::PROT_READ | VMM::PROT_WRITE,
                         VMM::MAP_PRIVATE | VMM::MAP_ANONYMOUS, {}, 0);
  if (!stack) {
    co_return stack.error();
  }
  const auto rsp = co_await pack(who, uint64_t(*stack) + STACK_BYTES,
                                 STACK_BYTES, argv, envp);
  if (!rsp) {
    co_return rsp.error();
  }
  thread->state.copy_from(SavedState{});
  thread->state.rip = entry;
  thread->state.rsp = *rsp;
  co_return 0;
}
