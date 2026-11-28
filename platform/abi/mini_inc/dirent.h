#ifndef MINI_DIRENT_H
#define MINI_DIRENT_H
#include <stdint.h>
typedef struct __mini_dir DIR;
struct dirent {
    uint32_t d_ino;
    uint32_t d_off;
    uint16_t d_reclen;
    uint8_t  d_type;
    char     d_name[256];
};
DIR *opendir(const char *);
struct dirent *readdir(DIR *);
int closedir(DIR *);
void rewinddir(DIR *);
#endif
