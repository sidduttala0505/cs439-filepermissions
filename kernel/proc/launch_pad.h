#pragma once

#include "mm/vmm.h"
#include "proc/thread.h"
#include "sched/sync.h"
#include <cstdint>
#include <expected>

class Process;

// A new program's first stack, laid out the way _start expects
namespace LaunchPad {

// A new program's stack size, pages fault in as needed
constexpr uint64_t STACK_BYTES = 256 * 1024;

// Clean registers, a new stack holding argv and envp, rip at entry
// 0 or -errno
sync<int64_t> liftoff(Thread thread, uint64_t entry, const char *const *argv,
                      const char *const *envp);

// Packs argv and envp into the room below top and returns the starting rsp
sync<std::expected<uint64_t, int64_t>> pack(Process who, uint64_t top,
                                            uint64_t room,
                                            const char *const *argv,
                                            const char *const *envp);

} // namespace LaunchPad
