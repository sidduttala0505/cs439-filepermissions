#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
  if (argc < 2) {
    puts("usage: kill pid");
    return 1;
  }
  if (kill(atoi(argv[1]), SIGTERM) < 0) {
    puts(errno == EPERM ? "kill: not permitted" : "kill: no such process");
    return 1;
  }
  return 0;
}
