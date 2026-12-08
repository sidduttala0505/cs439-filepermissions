# builds every program on the disk with the libc in ../user/libc
# make            everything
# make sbin/init  just one

USER_DIR = ../user

CC = gcc
CFLAGS = -O2 -Wall -Werror -ffreestanding -fno-pie -fno-stack-protector \
         -fcf-protection=none -fno-asynchronous-unwind-tables \
         -fno-tree-loop-distribute-patterns -I$(USER_DIR)/libc/include
LDFLAGS = -static -nostdlib -no-pie -s -Wl,--build-id=none \
          -Wl,-z,noexecstack -Wl,-z,noseparate-code

LIBC = $(wildcard $(USER_DIR)/libc/*.c $(USER_DIR)/libc/*.S)
HEADERS = $(wildcard $(USER_DIR)/libc/include/*.h $(USER_DIR)/libc/include/sys/*.h)

SBIN = sbin/init sbin/login sbin/nologin
BIN = bin/sh bin/cat bin/whoami bin/kill bin/passwd

all: $(SBIN) $(BIN)

sbin/%: src/%.c src/common.h $(LIBC) $(HEADERS) Makefile
	mkdir -p sbin
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $< $(LIBC)

bin/%: src/%.c src/common.h $(LIBC) $(HEADERS) Makefile
	mkdir -p bin
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $< $(LIBC)

clean:
	rm -f $(SBIN) $(BIN)

.PHONY: all clean
