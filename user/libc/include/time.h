#pragma once

struct timespec {
  long tv_sec;
  long tv_nsec;
};

// Waits at least req's time. rem is never written (no EINTR)
int nanosleep(const struct timespec *req, struct timespec *rem);
