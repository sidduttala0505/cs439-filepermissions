#include <unistd.h>

int dup3(int oldfd, int newfd, int flags) {
  return (int)syscall(SYS_dup3, oldfd, newfd, flags, 0, 0, 0);
}

int pipe2(int pipefd[2], int flags) {
  return (int)syscall(SYS_pipe2, (long)pipefd, flags, 0, 0, 0, 0);
}

int pipe(int pipefd[2]) { return pipe2(pipefd, 0); }

int chdir(const char *path) {
  return (int)syscall(SYS_chdir, (long)path, 0, 0, 0, 0, 0);
}

char *getcwd(char *buf, size_t size) {
  if (syscall(SYS_getcwd, (long)buf, (long)size, 0, 0, 0, 0) < 0) {
    return NULL;
  }
  return buf;
}
