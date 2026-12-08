// shared by login and passwd
#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define MAX 32

// 64-bit FNV-1a of salt + pw, as 16 hex digits
static void hash(const char *salt, const char *pw, char *out) {
  unsigned long h = 0xcbf29ce484222325UL;
  const char *parts[2] = {salt, pw};
  for (int k = 0; k < 2; k++) {
    for (const char *c = parts[k]; *c != 0; c++) {
      h ^= (unsigned char)*c;
      h *= 0x100000001b3UL;
    }
  }
  const char *digits = "0123456789abcdef";
  for (int i = 15; i >= 0; i--) {
    out[i] = digits[h & 0xf];
    h >>= 4;
  }
  out[16] = 0;
}

// the keyboard doesn't echo, so we do (but not for passwords)
static void read_line(const char *prompt, char *buf, int echo) {
  print(prompt);
  int n = 0;
  while (1) {
    char c;
    if (read(0, &c, 1) <= 0) {
      exit(2); // no more input
    }
    if (c == '\n' || c == '\r') {
      break;
    }
    if (n < MAX - 1) {
      buf[n++] = c;
      if (echo) {
        write(1, &c, 1);
      }
    }
  }
  buf[n] = 0;
  print("\n");
}

// cuts the next field off at sep
static char *next_field(char **p, char sep) {
  char *field = *p;
  while (**p != 0 && **p != sep) {
    (*p)++;
  }
  if (**p != 0) {
    **p = 0;
    (*p)++;
  }
  return field;
}
