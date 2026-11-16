#pragma once

// open's flags, Linux's values (only reading works)
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_DIRECTORY 0200000
#define O_NOFOLLOW 0400000
#define O_CLOEXEC 02000000

#define AT_FDCWD -100
#define AT_SYMLINK_NOFOLLOW 0x100
#define AT_EMPTY_PATH 0x1000

// mode is ignored, the kernel can't create files
int open(const char *path, int flags, ...);
int openat(int dirfd, const char *path, int flags, ...);
