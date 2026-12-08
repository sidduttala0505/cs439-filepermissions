#include <fcntl.h>
#include <string.h>

#include "common.h"

// setuid root, so it can open /etc/passwd even for normal users

// salt from the cpu's cycle counter, there's no random syscall
static void new_salt(char *out) {
  unsigned int lo, hi;
  __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
  const char *digits = "0123456789abcdef";
  for (int i = 7; i >= 0; i--) {
    out[i] = digits[lo & 0xf];
    lo >>= 4;
  }
  out[8] = 0;
}

int main(void) {
  static char buf[4096];
  int fd = open("/etc/passwd", O_RDWR);
  if (fd < 0) {
    puts("passwd: can't open /etc/passwd");
    return 1;
  }
  int n = read(fd, buf, sizeof(buf) - 1);
  if (n < 0) {
    return 1;
  }
  buf[n] = 0;

  // find our line by the real uid, USER can be faked
  int me = getuid();
  char *p = buf;
  while (*p != 0) {
    char *start = p;
    char *line = next_field(&p, '\n');
    char *f[7];
    for (int i = 0; i < 7; i++) {
      f[i] = next_field(&line, ':');
    }
    if (atoi(f[3]) != me) {
      continue;
    }

    char pw[MAX], h[17];
    read_line("old password: ", pw, 0);
    hash(f[1], pw, h);
    if (strcmp(h, f[2]) != 0) {
      puts("passwd: wrong password");
      return 1;
    }
    read_line("new password: ", pw, 0);

    char salt[9];
    new_salt(salt);
    hash(salt, pw, h);

    // salt and hash have fixed widths, so overwrite them in place
    char out[26];
    strcpy(out, salt);
    out[8] = ':';
    strcpy(out + 9, h);
    lseek(fd, (start - buf) + strlen(f[0]) + 1, SEEK_SET);
    write(fd, out, 25);
    close(fd);
    puts("passwd: password changed");
    return 0;
  }
  puts("passwd: no such user");
  return 1;
}
