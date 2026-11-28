#ifndef MINI_GRP_H
#define MINI_GRP_H
struct group { char *gr_name; char *gr_passwd; int gr_gid; char **gr_mem; };
struct group *getgrgid(int);
struct group *getgrnam(const char *);
#endif
