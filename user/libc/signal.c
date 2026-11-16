#include <signal.h>

// In signal_asm.S: where a handler returns to, it calls rt_sigreturn
void __restore_rt(void);

int sigemptyset(sigset_t *set) {
  *set = 0;
  return 0;
}

int sigaddset(sigset_t *set, int sig) {
  *set = *set | (1UL << (sig - 1));
  return 0;
}

int sigaction(int sig, const struct sigaction *act, struct sigaction *oldact) {
  struct sigaction copy;
  long a = 0;
  if (act != NULL) {
    copy = *act;
    copy.sa_flags = copy.sa_flags | SA_RESTORER;
    copy.sa_restorer = __restore_rt;
    a = (long)&copy;
  }
  return (int)syscall(SYS_rt_sigaction, sig, a, (long)oldact, 8, 0, 0);
}

// The old handler isn't known (no oldact), so SIG_DFL is given back
sighandler_t signal(int sig, sighandler_t handler) {
  struct sigaction sa;
  sa.sa_handler = handler;
  sa.sa_flags = 0;
  sa.sa_mask = 0;
  if (sigaction(sig, &sa, NULL) < 0) {
    return SIG_ERR;
  }
  return SIG_DFL;
}

int kill(pid_t pid, int sig) {
  return (int)syscall(SYS_kill, pid, sig, 0, 0, 0, 0);
}

int raise(int sig) { return kill(getpid(), sig); }

unsigned int alarm(unsigned int seconds) {
  return (unsigned int)syscall(SYS_alarm, seconds, 0, 0, 0, 0, 0);
}
