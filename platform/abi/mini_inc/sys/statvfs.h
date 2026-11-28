#ifndef MINI_SYS_STATVFS_H
#define MINI_SYS_STATVFS_H
struct statvfs { unsigned long f_bsize, f_frsize, f_blocks, f_bfree, f_bavail, f_files, f_ffree; };
int statvfs(const char *, struct statvfs *);
int fstatvfs(int, struct statvfs *);
#endif
