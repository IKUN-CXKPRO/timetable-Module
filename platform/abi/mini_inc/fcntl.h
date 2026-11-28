#ifndef MINI_FCNTL_H
#define MINI_FCNTL_H
/* NuttX (10pro-3.101.043) open flags */
#define O_RDONLY    0x0001
#define O_WRONLY    0x0002
#define O_RDWR      0x0003
#define O_CREAT     0x0004
#define O_EXCL      0x0008
#define O_APPEND    0x0010
#define O_TRUNC     0x0020
#define O_NONBLOCK  0x0040
#define O_SYNC      0x0080
#define O_CLOEXEC   0x0400
#define O_DIRECTORY 0x0800
struct flock { short l_type; short l_whence; int64_t l_start; int64_t l_len; int l_pid; };
#define F_DUPFD 0
#define F_GETFD 1
#define F_SETFD 2
#define F_GETFL 3
#define F_SETFL 4
#define F_GETLK 5
#define F_SETLK 6
#define F_SETLKW 7
#define F_RDLCK 0
#define F_WRLCK 1
#define F_UNLCK 2
int fcntl(int, int, ...);
#endif
