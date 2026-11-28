#ifndef MINI_SYS_MMAN_H
#define MINI_SYS_MMAN_H
#include <stddef.h>
void *mmap(void *, size_t, int, int, int, int64_t);
int munmap(void *, size_t);
int mprotect(void *, size_t, int);
int msync(void *, size_t, int);
#define PROT_NONE 0x0
#define PROT_READ 0x1
#define PROT_WRITE 0x2
#define MAP_SHARED 0x01
#define MAP_PRIVATE 0x02
#define MAP_FAILED ((void *)-1)
#define MAP_FILE 0
#define MAP_ANONYMOUS 0x20
#define MS_SYNC 4
#endif
