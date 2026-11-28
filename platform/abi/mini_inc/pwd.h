#ifndef MINI_PWD_H
#define MINI_PWD_H
struct passwd { char *pw_name; char *pw_dir; char *pw_shell; int pw_uid; int pw_gid; };
struct passwd *getpwuid(int);
struct passwd *getpwnam(const char *);
#endif
