#include "syscall/syscall.h"

#include "lib/debug.h"
#include "proc/tcb.h"

namespace {

constexpr uint32_t LINUX_REBOOT_MAGIC1 = 0xfee1dead;
// Linux takes any of these as the second key
constexpr uint32_t LINUX_REBOOT_MAGIC2[] = {0x28121969, 0x05121996, 0x16041998,
                                            0x20112000};

bool check_reboot_magic(uint32_t first, uint32_t second) {
  if (first != LINUX_REBOOT_MAGIC1) {
    return false;
  }
  for (const uint32_t key : LINUX_REBOOT_MAGIC2) {
    if (second == key) {
      return true;
    }
  }
  return false;
}

} // namespace

// reboot: every command powers off once the keys match
sync<int64_t> Syscall::reboot(Thread thread) {
  if (!check_reboot_magic(thread->state.arg<0, uint32_t>(),
                          thread->state.arg<1, uint32_t>())) {
    co_return EINVAL;
  }
  shutdown(true);
}
