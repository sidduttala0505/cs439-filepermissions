CFLAGS = -O2 -Wall -Werror -ffreestanding -fno-pie -fno-stack-protector \
         -fcf-protection=none -fno-asynchronous-unwind-tables \
         -fno-tree-loop-distribute-patterns
LDFLAGS = -static -nostdlib -no-pie -s -Wl,--build-id=none \
          -Wl,-z,noexecstack -Wl,-z,noseparate-code

sbin/init: src/init.c Makefile
	mkdir -p sbin
	gcc $(CFLAGS) $(LDFLAGS) -o $@ src/init.c
