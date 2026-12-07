#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

// skips spaces, ends the word with a 0 and returns it
static char *next_word(char **p) {
  while (**p == ' ' || **p == '\t') {
    (*p)++;
  }
  char *word = *p;
  while (**p != 0 && **p != ' ' && **p != '\t') {
    (*p)++;
  }
  if (**p != 0) {
    **p = 0;
    (*p)++;
  }
  return word;
}

// each line is: path uid gid mode
static void apply_owners(void) {
  static char buf[4096];
  int fd = open("/etc/owners", O_RDONLY);
  if (fd < 0) {
    puts("init: no /etc/owners");
    return;
  }
  int n = 0;
  while (n < (int)sizeof(buf) - 1) {
    int got = read(fd, buf + n, sizeof(buf) - 1 - n);
    if (got <= 0) {
      break;
    }
    n += got;
  }
  buf[n] = 0;
  close(fd);

  char *line = buf;
  while (*line != 0) {
    // cut off this line
    char *end = line;
    while (*end != 0 && *end != '\n') {
      end++;
    }
    char *rest = *end == '\n' ? end + 1 : end;
    *end = 0;

    char *p = line;
    char *path = next_word(&p);
    char *uid = next_word(&p);
    char *gid = next_word(&p);
    char *mode = next_word(&p);
    if (path[0] != 0) {
      if (chown(path, atoi(uid), atoi(gid)) < 0 ||
          chmod(path, atoi_octal(mode)) < 0) {
        print("init: can't set ");
        puts(path);
      }
    }
    line = rest;
  }
}

// first process, runs as root
int main(void) {
  apply_owners();

  // a new login each time the last user exits
  while (1) {
    pid_t pid = fork();
    if (pid == 0) {
      char *argv[] = {"/sbin/login", NULL};
      char *envp[] = {NULL};
      execve("/sbin/login", argv, envp);
      puts("init: can't run /sbin/login");
      exit(2);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    // login exits with 2 when the input is done
    if (WEXITSTATUS(status) == 2) {
      break;
    }
  }
  return 0;
}
