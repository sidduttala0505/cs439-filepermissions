/* Copyright (C) 2026 Ahmed Gheith and contributors.
 *
 * Use restricted to classroom projects.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY
 * SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN ACTION
 * OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF OR IN
 * CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

#pragma once

#include <stddef.h>

/*
 * System calls, the ones the kernel has (kernel/syscall.h)
 *
 * Like Linux: a failing call returns -1 and sets errno (errno.h).
 */

typedef long ssize_t;
typedef long off_t;
typedef int pid_t;
typedef unsigned int uid_t;
typedef unsigned int gid_t;
typedef unsigned int mode_t;

#define SYS_read 0
#define SYS_write 1
#define SYS_open 2
#define SYS_close 3
#define SYS_lseek 8
#define SYS_mmap 9
#define SYS_munmap 11
#define SYS_sched_yield 24
#define SYS_getpid 39
#define SYS_fork 57
#define SYS_execve 59
#define SYS_exit 60        
#define SYS_wait4 61
#define SYS_getppid 110
#define SYS_reboot 169
#define SYS_gettid 186
#define SYS_exit_group 231 
#define SYS_openat 257
#define SYS_dup3 292
#define SYS_pipe2 293
#define SYS_chdir 80
#define SYS_getcwd 79
#define SYS_rt_sigaction 13
#define SYS_rt_sigreturn 15
#define SYS_kill 62
#define SYS_alarm 37
#define SYS_nanosleep 35
#define SYS_futex 202
#define SYS_execveat 322
#define SYS_clone3 435
#define SYS_chmod 90
#define SYS_chown 92
#define SYS_getuid 102
#define SYS_getgid 104
#define SYS_setuid 105
#define SYS_setgid 106
#define SYS_geteuid 107
#define SYS_getegid 108

#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

// Makes system call n with up to six arguments (pass 0 for the ones it
// doesn't take). Returns its result, or -1 with errno set if it failed.
long syscall(long n, long a0, long a1, long a2, long a3, long a4, long a5);

ssize_t read(int fd, void *buf, size_t count);
ssize_t write(int fd, const void *buf, size_t count);
int close(int fd);
int dup3(int oldfd, int newfd, int flags);
int pipe2(int pipefd[2], int flags);
int pipe(int pipefd[2]);
int chdir(const char *path);
// buf on success, NULL (with errno set) on failure
char *getcwd(char *buf, size_t size);
off_t lseek(int fd, off_t offset, int whence);

int sched_yield(void);

pid_t getpid(void);
pid_t getppid(void);
pid_t gettid(void);

pid_t fork(void);
int execve(const char *path, char *const argv[], char *const envp[]);
int execveat(int dirfd, const char *path, char *const argv[],
             char *const envp[], int flags);

// Ends the process (every thread) right away
__attribute__((noreturn)) void _exit(int status);

// users and permissions
uid_t getuid(void);
gid_t getgid(void);
uid_t geteuid(void);
gid_t getegid(void);
// root only
int setuid(uid_t uid);
int setgid(gid_t gid);
int chmod(const char *path, mode_t mode);
int chown(const char *path, uid_t uid, gid_t gid);

unsigned int sleep(unsigned int seconds);
