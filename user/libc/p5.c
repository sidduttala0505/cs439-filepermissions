// wrappers for the p5 system calls

#include <fcntl.h>
#include <sys/reboot.h>
#include <sys/wait.h>
#include <unistd.h>

ssize_t read(int fd, void *buf, size_t count) {
  return syscall(SYS_read, fd, (long)buf, (long)count, 0, 0, 0);
}

int open(const char *path, int flags, ...) {
  return (int)syscall(SYS_open, (long)path, flags, 0, 0, 0, 0);
}

int openat(int dirfd, const char *path, int flags, ...) {
  return (int)syscall(SYS_openat, dirfd, (long)path, flags, 0, 0, 0);
}

int close(int fd) { return (int)syscall(SYS_close, fd, 0, 0, 0, 0, 0); }

off_t lseek(int fd, off_t offset, int whence) {
  return syscall(SYS_lseek, fd, offset, whence, 0, 0, 0);
}

pid_t getpid(void) { return (pid_t)syscall(SYS_getpid, 0, 0, 0, 0, 0, 0); }
pid_t getppid(void) { return (pid_t)syscall(SYS_getppid, 0, 0, 0, 0, 0, 0); }
pid_t gettid(void) { return (pid_t)syscall(SYS_gettid, 0, 0, 0, 0, 0, 0); }

pid_t fork(void) { return (pid_t)syscall(SYS_fork, 0, 0, 0, 0, 0, 0); }

int execve(const char *path, char *const argv[], char *const envp[]) {
  return (int)syscall(SYS_execve, (long)path, (long)argv, (long)envp, 0, 0,
                      0);
}

int execveat(int dirfd, const char *path, char *const argv[],
             char *const envp[], int flags) {
  return (int)syscall(SYS_execveat, dirfd, (long)path, (long)argv,
                      (long)envp, flags, 0);
}

pid_t wait4(pid_t pid, int *status, int options, struct rusage *usage) {
  return (pid_t)syscall(SYS_wait4, pid, (long)status, options, (long)usage,
                        0, 0);
}

pid_t waitpid(pid_t pid, int *status, int options) {
  return wait4(pid, status, options, 0);
}

int reboot(int cmd) {
  // the two magic numbers Linux wants first
  return (int)syscall(SYS_reboot, 0xfee1dead, 0x28121969, cmd, 0, 0, 0);
}
