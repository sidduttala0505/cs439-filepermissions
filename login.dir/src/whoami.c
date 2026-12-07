#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

// prints like "sid (uid 1000)"
int main(void) {
  char *name = getenv("USER");
  print(name != NULL ? name : "?");

  // uid to text, backwards
  char num[16];
  int i = 15;
  num[i] = 0;
  unsigned int uid = getuid();
  do {
    num[--i] = '0' + uid % 10;
    uid /= 10;
  } while (uid > 0);

  print(" (uid ");
  print(num + i);
  puts(")");
  return 0;
}
