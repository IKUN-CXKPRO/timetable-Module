#ifndef MINI_SYS_UIO_H
#define MINI_SYS_UIO_H
#include <stddef.h>
struct iovec { void *iov_base; size_t iov_len; };
int readv(int, const struct iovec *, int);
int writev(int, const struct iovec *, int);
#endif
