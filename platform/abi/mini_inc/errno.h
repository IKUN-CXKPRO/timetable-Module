#ifndef MINI_ERRNO_H
#define MINI_ERRNO_H
int *__mini_errno_location(void);
#define errno (*__mini_errno_location())
#define ENOENT 2
#define EIO 5
#define ENOMEM 12
#define EACCES 13
#define EEXIST 17
#define EINVAL 22
#define EAGAIN 11
#define ETIMEDOUT 110
#define EINTR 4
#define EBUSY 16
#define ENOSPC 28
#define EROFS 30
#define ENOTDIR 20
#define EISDIR 21
#define ENOTEMPTY 39
#define ELOOP 40
#define ENAMETOOLONG 36
#define EMFILE 24
#define EBADF 9
#define EPERM 1
#define ESRCH 3
#define ENXIO 6
#define E2BIG 7
#define ENOEXEC 8
#define ECHILD 10
#define ENOTBLK 15
#define ENODEV 19
#define ENOLCK 37
#define EDEADLK 35
#define ENOTCONN 107
#define ESTALE 116
#define ENOSYS 38
#define EOPNOTSUPP 95
#define ENOTSUP 95
#define EOVERFLOW 75
#endif
