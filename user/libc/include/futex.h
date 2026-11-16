#pragma once

#include <stdint.h>

#define FUTEX_WAIT 0
#define FUTEX_WAKE 1
#define FUTEX_PRIVATE_FLAG 128

// Sleeps until a futex_wake on addr, but only if *addr is still val
// 0 once woken, -1 with errno EAGAIN if *addr wasn't val
int futex_wait(uint32_t *addr, uint32_t val);

// Wakes up to n threads waiting on addr: how many it woke
int futex_wake(uint32_t *addr, int n);
