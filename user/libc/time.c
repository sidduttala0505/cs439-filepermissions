#include <time.h>
#include <unistd.h>

int nanosleep(const struct timespec *req, struct timespec *rem) {
  return (int)syscall(SYS_nanosleep, (long)req, (long)rem, 0, 0, 0, 0);
}
