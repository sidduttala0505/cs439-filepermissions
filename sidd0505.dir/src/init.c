// Relay race in anonymous MAP_SHARED memory
// 5 runners run one at a time, each one adds a letter to a shared message
// and signs its own slot on a second page nobody touched before fork

#define PAGE 4096

__asm__(".text\n.global _start\n_start: call main; mov %eax, %edi; mov $231, %eax; syscall; ud2\n");

static long sys(long n, long a, long b, long c, long d, long e, long f) {
  register long r10 __asm__("r10") = d;
  register long r8 __asm__("r8") = e;
  register long r9 __asm__("r9") = f;
  __asm__ volatile("syscall" : "+a"(n) : "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8), "r"(r9) : "rcx", "r11", "memory");
  return n;
}

static void say(const char *s) {
  long n = 0;
  while (s[n] != 0) {
    n++;
  }
  sys(1, 1, (long)s, n, 0, 0, 0);
}

static void say_char(char c) {
  char s[2] = {c, 0};
  say(s);
}

// read and write, shared or private (0x20 is MAP_ANONYMOUS)
static char *map(long bytes, int type) {
  return (char *)sys(9, 0, bytes, 3, type | 0x20, -1, 0);
}

int main(void) {
  const char *letters = "RELAY";
  char *message = map(2 * PAGE, 0x01);
  char *slots = message + PAGE;
  char *mine = map(PAGE, 0x02);
  message[0] = 0;
  mine[0] = 'p';

  for (int i = 0; i < 5; i++) {
    long pid = sys(57, 0, 0, 0, 0, 0, 0);
    if (pid == 0) {
      say("runner got \"");
      say(message);
      say("\", adds ");
      say_char(letters[i]);
      say("\n");
      message[i] = letters[i];
      message[i + 1] = 0;
      slots[i] = '1' + i;
      mine[0] = 'x';
      sys(231, 0, 0, 0, 0, 0, 0);
    }
    sys(61, pid, 0, 0, 0, 0, 0);
  }

  say("message: ");
  say(message);
  say("\nslots: ");
  for (int i = 0; i < 5; i++) {
    say_char(slots[i] == 0 ? '-' : slots[i]);
  }
  say(mine[0] == 'p' ? "\nprivate page kept\n" : "\nprivate page changed\n");
  return 0;
}
