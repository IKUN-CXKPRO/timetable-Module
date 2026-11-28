#ifndef MINI_STDLIB_H
#define MINI_STDLIB_H
#include <stddef.h>
void *malloc(size_t);
void *calloc(size_t, size_t);
void *realloc(void *, size_t);
void free(void *);
int abs(int);
long labs(long);
double strtod(const char *, char **);
long strtol(const char *, char **, int);
unsigned long strtoul(const char *, char **, int);
int atoi(const char *);
void qsort(void *, size_t, size_t, int (*)(const void *, const void *));
void abort(void);
void exit(int);
char *getenv(const char *);
int setenv(const char *, const char *, int);
int unsetenv(const char *);
char *realpath(const char *, char *);
int system(const char *);
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
#endif
