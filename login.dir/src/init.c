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

// TODO: remove, just checks owners worked
static void try_open(const char *path) {
  print(path);
  puts(open(path, O_RDONLY) < 0 ? ": denied" : ": ok");
}

static void check_as_sid(void) {
  pid_t pid = fork();
  if (pid == 0) {
    setgid(1000);
    setuid(1000);
    try_open("/etc/owners");
    try_open("/home/sid/notes.txt");
    try_open("/home/bob/notes.txt");
    try_open("/home/shared/plan.txt");
    exit(0);
  }
  waitpid(pid, 0, 0);
}

// first process, runs as root
int main(void) {
  apply_owners();
  check_as_sid();
  // TODO: the login loop (step 13)
  return 0;
}
