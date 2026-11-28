#ifndef MINI_UTIME_H
#define MINI_UTIME_H
struct utimbuf { long actime; long modtime; };
int utime(const char *, const struct utimbuf *);
#endif
