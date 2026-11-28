#ifndef MINI_UNISTD_H
#define MINI_UNISTD_H
#include <stddef.h>
#include <stdint.h>
typedef int pid_t;
typedef int64_t off_t2;
int close(int);
int open(const char *, int, ...);
int32_t read(int, void *, uint32_t);
int32_t write(int, const void *, uint32_t);
int64_t lseek(int, int64_t, int);
int unlink(const char *);
int rmdir(const char *);
int access(const char *, int);
int fsync(int);
int ftruncate(int, int64_t);
int getpid(void);
uint32_t getuid(void);
uint32_t getgid(void);
uint32_t umask(uint32_t);
int link(const char *, const char *);
int chroot(const char *);
int chdir(const char *);
char *getcwd(char *, size_t);
int usleep(uint32_t);
uint32_t sleep(uint32_t);
int truncate(const char *, int64_t);
int chmod(const char *, uint32_t);
int chown(const char *, uint32_t, uint32_t);
int symlink(const char *, const char *);
int32_t readlink(const char *, char *, uint32_t);
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define F_OK 0
#define X_OK 1
#define R_OK 4
#define W_OK 2
#endif
