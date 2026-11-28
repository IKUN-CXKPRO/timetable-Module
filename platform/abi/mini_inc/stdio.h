#ifndef MINI_STDIO_H
#define MINI_STDIO_H
#include <stddef.h>
#include <stdarg.h>
typedef struct _mini_file FILE;
int sprintf(char *, const char *, ...);
int snprintf(char *, size_t, const char *, ...);
int vsnprintf(char *, size_t, const char *, va_list);
int sscanf(const char *, const char *, ...);
int rename(const char *, const char *);
#endif
