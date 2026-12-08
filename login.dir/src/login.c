#include <fcntl.h>
#include <string.h>

#include "common.h"

// one line of /etc/passwd
struct user {
  char name[MAX];
  char salt[16];
  char hash[32];
  int uid;
  int gid;
  char home[64];
  char program[64];
};

static int find_user(const char *name, struct user *u) {
  static char buf[4096];
  int fd = open("/etc/passwd", O_RDONLY);
  if (fd < 0) {
    return 0;
  }
  int n = read(fd, buf, sizeof(buf) - 1);
  close(fd);
  if (n < 0) {
    return 0;
  }
  buf[n] = 0;

  char *p = buf;
  while (*p != 0) {
    char *line = next_field(&p, '\n');
    char *f[7];
    for (int i = 0; i < 7; i++) {
      f[i] = next_field(&line, ':');
    }
    if (strcmp(f[0], name) == 0) {
      strcpy(u->name, f[0]);
      strcpy(u->salt, f[1]);
      strcpy(u->hash, f[2]);
      u->uid = atoi(f[3]);
      u->gid = atoi(f[4]);
      strcpy(u->home, f[5]);
      strcpy(u->program, f[6]);
      return 1;
    }
  }
  return 0;
}

static int check(struct user *u, const char *pw) {
  char h[17];
  hash(u->salt, pw, h);
  return strcmp(h, u->hash) == 0;
}

int main(void) {
  char name[MAX], pw[MAX];
  struct user u;
  for (int i = 0; i < 3; i++) {
    read_line("login: ", name, 1);
    read_line("password: ", pw, 0);
    if (find_user(name, &u) && check(&u, pw)) {
      chdir(u.home);
      // gid first, after setuid we aren't root anymore
      if (setgid(u.gid) < 0 || setuid(u.uid) < 0) {
        return 1;
      }
      static char user_env[MAX + 5], home_env[64 + 5];
      strcpy(user_env, "USER=");
      strcpy(user_env + 5, u.name);
      strcpy(home_env, "HOME=");
      strcpy(home_env + 5, u.home);
      char *argv[] = {u.program, 0};
      char *envp[] = {user_env, home_env, 0};
      execve(u.program, argv, envp);
      puts("login: can't run program");
      return 1;
    }
    sleep(1);
    puts("Login incorrect");
  }
  return 1;
}
