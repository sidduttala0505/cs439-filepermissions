#include <time.h>
#include <unistd.h>

uid_t getuid(void) { return (uid_t)syscall(SYS_getuid, 0, 0, 0, 0, 0, 0); }

gid_t getgid(void) { return (gid_t)syscall(SYS_getgid, 0, 0, 0, 0, 0, 0); }

uid_t geteuid(void) { return (uid_t)syscall(SYS_geteuid, 0, 0, 0, 0, 0, 0); }

gid_t getegid(void) { return (gid_t)syscall(SYS_getegid, 0, 0, 0, 0, 0, 0); }

int setuid(uid_t uid) {
  return (int)syscall(SYS_setuid, uid, 0, 0, 0, 0, 0);
}

int setgid(gid_t gid) {
  return (int)syscall(SYS_setgid, gid, 0, 0, 0, 0, 0);
}

int chmod(const char *path, mode_t mode) {
  return (int)syscall(SYS_chmod, (long)path, mode, 0, 0, 0, 0);
}

int chown(const char *path, uid_t uid, gid_t gid) {
  return (int)syscall(SYS_chown, (long)path, uid, gid, 0, 0, 0);
}

unsigned int sleep(unsigned int seconds) {
  struct timespec t = {seconds, 0};
  nanosleep(&t, 0);
  return 0;
}
