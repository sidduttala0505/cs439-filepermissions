#pragma once

#include <unistd.h>

// The only signals the kernel has
#define SIGINT 2
#define SIGUSR1 10
#define SIGSEGV 11
#define SIGALRM 14
#define SIGTERM 15

#define SA_SIGINFO 0x4
#define SA_RESTORER 0x04000000
#define SA_RESTART 0x10000000

// A set of signals: signal n is bit n - 1
typedef unsigned long sigset_t;

typedef struct {
  int si_signo;
  int si_errno;
  int si_code;
  int unused[29];
} siginfo_t;

typedef void (*sighandler_t)(int);

#define SIG_DFL ((sighandler_t)0)
#define SIG_IGN ((sighandler_t)1)
#define SIG_ERR ((sighandler_t)-1)

// What the kernel's rt_sigaction takes (not glibc's layout)
struct sigaction {
  union {
    sighandler_t sa_handler;
    void (*sa_sigaction)(int, siginfo_t *, void *);
  };
  unsigned long sa_flags;
  void (*sa_restorer)(void);
  sigset_t sa_mask;
};

int sigemptyset(sigset_t *set);
int sigaddset(sigset_t *set, int sig);

// oldact is ignored by the kernel
int sigaction(int sig, const struct sigaction *act, struct sigaction *oldact);
sighandler_t signal(int sig, sighandler_t handler);

int kill(pid_t pid, int sig);
int raise(int sig);

// SIGALRM in seconds, 0 cancels: the seconds the earlier alarm had left
unsigned int alarm(unsigned int seconds);
