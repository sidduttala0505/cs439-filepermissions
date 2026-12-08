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

#include "lib/errno.h"
#include "proc/thread.h"
#include "sched/sync.h"
#include <cstdint>

struct SavedState;

// Where a system call comes in, called by syscallEntry_.
extern "C" const SavedState *syscallEntry();

// System calls: Linux's x86-64 conventions, one coroutine per call.
//   Q: Which registers hold the number, arguments and result?
//   Q: Why should a call avoid waiting on its common path?
//   Q: What happens to the core when a call has to wait?
class Syscall {
public:
  static constexpr uint64_t READ = 0;    // read(fd, buf, len), stdin only
  static constexpr uint64_t WRITE = 1;   // write(fd, buf, len)
  static constexpr uint64_t OPEN = 2;    // open(path, flags, mode)
  static constexpr uint64_t CLOSE = 3;   // close(fd)
  static constexpr uint64_t LSEEK = 8;   // lseek(fd, offset, whence)
  static constexpr uint64_t OPENAT = 257; // openat(dirfd, path, flags, mode)
  static constexpr uint64_t GETPID = 39;
  static constexpr uint64_t FORK = 57;
  static constexpr uint64_t WAIT4 = 61; // wait4(pid, status, options, rusage)
  static constexpr uint64_t GETPPID = 110;
  static constexpr uint64_t GETTID = 186;
  static constexpr uint64_t EXECVE = 59;   // execve(path, argv, envp)
  static constexpr uint64_t EXECVEAT = 322; // execveat(dirfd, path, argv, envp, flags)
  static constexpr uint64_t REBOOT = 169;   // reboot(magic1, magic2, cmd, arg)
  static constexpr uint64_t MMAP = 9;    // mmap(addr, length, prot, flags, fd,
                                         //      offset), anonymous only
  static constexpr uint64_t MUNMAP = 11; // munmap(addr, length)
  static constexpr uint64_t SCHED_YIELD = 24; // sched_yield(), always blocks
  static constexpr uint64_t EXIT = 60;        // exit(code), the calling thread
  static constexpr uint64_t EXIT_GROUP =
      231;                                // exit_group(code), the whole process
  static constexpr uint64_t CLONE3 = 435; // clone3(args, size), threads only
  static constexpr uint64_t DUP3 = 292; // dup3(oldfd, newfd, flags)
  static constexpr uint64_t PIPE2 = 293; // pipe2(pipefd, flags)
  static constexpr uint64_t CHDIR = 80;  // chdir(path)
  static constexpr uint64_t GETCWD = 79; // getcwd(buf, size)
  // rt_sigaction(signum, act, oldact, sigsetsize)
  static constexpr uint64_t RT_SIGACTION = 13;
  static constexpr uint64_t RT_SIGRETURN = 15; // rt_sigreturn()
  static constexpr uint64_t KILL = 62; // kill(pid, sig)
  static constexpr uint64_t ALARM = 37; // alarm(seconds)
  static constexpr uint64_t NANOSLEEP = 35; // nanosleep(req, rem)
  static constexpr uint64_t FUTEX = 202; // futex(uaddr, op, val, timeout)
  static constexpr uint64_t CHMOD = 90;   // chmod(path, mode)
  static constexpr uint64_t CHOWN = 92;   // chown(path, uid, gid)
  static constexpr uint64_t GETUID = 102;
  static constexpr uint64_t GETGID = 104;
  static constexpr uint64_t SETUID = 105; 
  static constexpr uint64_t SETGID = 106; 
  static constexpr uint64_t GETEUID = 107;
  static constexpr uint64_t GETEGID = 108;


  // clone3's flags (Linux's values).
  //   Q: Which are required for a thread, and which are ignored?
  static constexpr uint64_t CLONE_VM = 0x100;
  static constexpr uint64_t CLONE_FS = 0x200;
  static constexpr uint64_t CLONE_FILES = 0x400;
  static constexpr uint64_t CLONE_SIGHAND = 0x800;
  static constexpr uint64_t CLONE_THREAD = 0x10000;
  static constexpr uint64_t CLONE_SYSVSEM = 0x40000;
  static constexpr uint64_t CLONE_SETTLS = 0x80000;
  static constexpr uint64_t CLONE_PARENT_SETTID = 0x100000;
  static constexpr uint64_t CLONE_CHILD_CLEARTID = 0x200000;
  static constexpr int O_CLOEXEC = 02000000;

  // Error results: Linux's -errno values (lib/errno.h).
  static constexpr int64_t EPERM = Errno::EPERM;
  static constexpr int64_t E2BIG = Errno::E2BIG;
  static constexpr int64_t EBADF = Errno::EBADF;
  static constexpr int64_t EAGAIN = Errno::EAGAIN;
  static constexpr int64_t EFAULT = Errno::EFAULT;
  static constexpr int64_t EINVAL = Errno::EINVAL;
  static constexpr int64_t ENOSYS = Errno::ENOSYS;

  // Sets up the syscall instruction on this core.
  //   Q: Which MSRs does it write, and what goes in each?
  static void init_core();

  // The end of low-mem, user memory's canonical half.
  static constexpr uint64_t USER_END = UINT64_C(1) << 47;

  // Is [p, p + n) in low-mem?
  //   Q: Why compare n with USER_END - p rather than p + n with USER_END?
  static bool user_range(uint64_t p, uint64_t n) {
    return p < USER_END && n <= USER_END - p;
  }

private:
  // Runs the calling thread's system call, number (EAX).
  //   Q: Where does it find the arguments?
  static sync<int64_t> dispatch(Thread thread, uint32_t number);

  // The system calls, one file each (<name>.cc).
  static sync<int64_t> read(Thread thread);
  static sync<int64_t> write(Thread thread);
  static sync<int64_t> open(Thread thread);
  static sync<int64_t> openat(Thread thread);
  static sync<int64_t> close(Thread thread);
  static sync<int64_t> lseek(Thread thread);
  static sync<int64_t> getpid(Thread thread);
  static sync<int64_t> gettid(Thread thread);
  static sync<int64_t> getppid(Thread thread);
  static sync<int64_t> fork(Thread thread);
  static sync<int64_t> wait4(Thread thread);
  static sync<int64_t> execve(Thread thread);
  static sync<int64_t> execveat(Thread thread);
  static sync<int64_t> reboot(Thread thread);
  static sync<int64_t> mmap(Thread thread);
  static sync<int64_t> munmap(Thread thread);
  static sync<int64_t> clone3(Thread thread);
  static sync<int64_t> dup3(Thread thread);
  static sync<int64_t> pipe2(Thread thread);
  static sync<int64_t> chdir(Thread thread);
  static sync<int64_t> getcwd(Thread thread);
  static sync<int64_t> rt_sigaction(Thread thread);
  static sync<int64_t> rt_sigreturn(Thread thread);
  static sync<int64_t> kill(Thread thread);
  static sync<int64_t> alarm(Thread thread);
  static sync<int64_t> nanosleep(Thread thread);
  static sync<int64_t> futex(Thread thread);
  static sync<int64_t> chmod(Thread thread);
  static sync<int64_t> chown(Thread thread);
  static sync<int64_t> getuid(Thread thread);
  static sync<int64_t> getgid(Thread thread);
  static sync<int64_t> geteuid(Thread thread);
  static sync<int64_t> getegid(Thread thread);
  static sync<int64_t> setuid(Thread thread);
  static sync<int64_t> setgid(Thread thread);


  // Finishes a system call that had to wait.
  //   Q: How does the thread get back to user mode afterwards?
  static sync<void> finish(Thread thread, sync<int64_t> call);

  // Starts the system call; true if it's already done.
  static bool start();
  friend const SavedState * ::syscallEntry();
};
