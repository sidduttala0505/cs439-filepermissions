#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define LINE 128
#define ARGS 16

// echoes as it reads since the keyboard doesn't, returns 0 when input ends
static int read_line(char *buf) {
  int n = 0;
  while (1) {
    char c;
    if (read(0, &c, 1) <= 0) {
      return 0;
    }
    if (c == '\n' || c == '\r') {
      break;
    }
    if (n < LINE - 1) {
      buf[n++] = c;
      write(1, &c, 1);
    }
  }
  buf[n] = 0;
  print("\n");
  return 1;
}

// splits on spaces, returns how many words
static int split(char *line, char **args) {
  int count = 0;
  char *p = line;
  while (*p != 0 && count < ARGS - 1) {
    while (*p == ' ') {
      p++;
    }
    if (*p == 0) {
      break;
    }
    args[count++] = p;
    while (*p != 0 && *p != ' ') {
      p++;
    }
    if (*p != 0) {
      *p = 0;
      p++;
    }
  }
  args[count] = NULL;
  return count;
}

static void run(char **args) {
  // "cat" means /bin/cat
  char path[LINE + 5];
  if (args[0][0] == '/') {
    strcpy(path, args[0]);
  } else {
    strcpy(path, "/bin/");
    strcpy(path + 5, args[0]);
  }

  pid_t pid = fork();
  if (pid == 0) {
    execve(path, args, environ);
    print("sh: ");
    print(args[0]);
    puts(errno == EACCES ? ": permission denied" : ": not found");
    exit(1);
  }
  waitpid(pid, NULL, 0);
}

int main(void) {
  char *user = getenv("USER");
  char line[LINE];
  char *args[ARGS];

  while (1) {
    print(user != NULL ? user : "");
    print("$ ");
    if (!read_line(line)) {
      return 0;
    }
    if (split(line, args) == 0) {
      continue;
    }

    // these change the shell itself so they can't be programs
    if (strcmp(args[0], "exit") == 0) {
      return 0;
    }
    if (strcmp(args[0], "cd") == 0) {
      char *dir = args[1] != NULL ? args[1] : getenv("HOME");
      if (dir != NULL && chdir(dir) < 0) {
        print("cd: ");
        print(dir);
        puts(errno == EACCES ? ": permission denied" : ": not found");
      }
      continue;
    }
    run(args);
  }
}
