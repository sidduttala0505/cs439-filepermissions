#include <futex.h>
#include <unistd.h>

int futex_wait(uint32_t *addr, uint32_t val) {
  return (int)syscall(SYS_futex, (long)addr, FUTEX_WAIT, val, 0, 0, 0);
}

int futex_wake(uint32_t *addr, int n) {
  return (int)syscall(SYS_futex, (long)addr, FUTEX_WAKE, n, 0, 0, 0);
}
