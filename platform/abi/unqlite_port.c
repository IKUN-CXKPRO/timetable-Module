/*
 * unqlite_port.c — UnQLite 在 modlib 环境下的移植层
 *
 * 模块不链接 libc、也不解析任何外部符号，所以 UnQLite 引用到的 C 运行时
 * 必须在这里全部落地：
 *   文件 IO   -> 固件 NuttX 的 open/close/read/write/lseek/fsync/unlink/rename/mkdir
 *   堆        -> 固件 heap_malloc/heap_zalloc/heap_free
 *   errno     -> 固件 errno_location
 *   字符串/字符分类 -> 本地实现
 *   printf 系 -> 精简实现（只服务 UnQLite 的错误信息）
 *   时间      -> clock_gettime + 自实现 gmtime
 *   Jx9 的 VFS -> 全部桩（我们只用 KV 引擎，不用 Jx9 脚本）
 *
 * stat 刻意不调用固件：NuttX 的 struct stat 布局与本地声明未必一致，
 * 这里用 open+lseek 自行填充，unixFileSize 只依赖 st_size，安全。
 */
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/uio.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <sys/file.h>
#include <utime.h>
#include <dirent.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>

/* Select the build target include directory before this directory's legacy
 * p67 firmware.h. Quoted inclusion silently bound q66 to p67 addresses. */
#include <firmware.h>

/* ---- 固件函数指针（地址见 platform/abi/firmware.h） ---- */
typedef int (*fw_open_fn)(const char *, int, ...);
typedef int (*fw_close_fn)(int);
typedef int32_t (*fw_read_fn)(int, void *, uint32_t);
typedef int32_t (*fw_write_fn)(int, const void *, uint32_t);
/* 符号表原型是 int64_t(int, int64_t, int)：offset 是 64 位，占 r2:r3。
 * 早先按 32 位写，参数错位，UnQLite 的每次寻址都落到错误位置。 */
typedef int64_t (*fw_lseek_fn)(int, int64_t, int);
typedef int (*fw_one_path_fn)(const char *);
typedef int (*fw_fd_fn)(int);
typedef int (*fw_two_path_fn)(const char *, const char *);
typedef int (*fw_mkdir_fn)(const char *, uint32_t);
typedef void *(*fw_malloc_fn)(uint32_t);
typedef int (*fw_free_fn)(void *);
typedef int *(*fw_errno_fn)(void);

static fw_open_fn fw_open(void) { return (fw_open_fn)(uintptr_t)FW_OPEN; }
static fw_close_fn fw_close(void) { return (fw_close_fn)(uintptr_t)FW_CLOSE; }
static fw_read_fn fw_read(void) { return (fw_read_fn)(uintptr_t)FW_READ; }
static fw_write_fn fw_write(void) { return (fw_write_fn)(uintptr_t)FW_WRITE; }
static fw_lseek_fn fw_lseek(void) { return (fw_lseek_fn)(uintptr_t)FW_LSEEK; }
static fw_one_path_fn fw_unlink(void) { return (fw_one_path_fn)(uintptr_t)FW_UNLINK; }
static fw_fd_fn fw_fsync(void) { return (fw_fd_fn)(uintptr_t)FW_FSYNC; }
static fw_two_path_fn fw_rename(void) { return (fw_two_path_fn)(uintptr_t)FW_RENAME; }
static fw_mkdir_fn fw_mkdir(void) { return (fw_mkdir_fn)(uintptr_t)FW_MKDIR; }
static fw_malloc_fn fw_malloc(void) { return (fw_malloc_fn)(uintptr_t)FW_HEAP_MALLOC; }
static fw_malloc_fn fw_zalloc(void) { return (fw_malloc_fn)(uintptr_t)FW_HEAP_ZALLOC; }
static fw_free_fn fw_free(void) { return (fw_free_fn)(uintptr_t)FW_HEAP_FREE; }
static fw_errno_fn fw_errno(void) { return (fw_errno_fn)(uintptr_t)FW_ERRNO_LOCATION; }

/* ---- 字符串 ---- */
void *memcpy(void *dst, const void *src, size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    while (n-- > 0u) *d++ = *s++;
    return dst;
}

void *memmove(void *dst, const void *src, size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d == s || n == 0u) return dst;
    if (d < s) {
        while (n-- > 0u) *d++ = *s++;
    } else {
        d += n;
        s += n;
        while (n-- > 0u) *--d = *--s;
    }
    return dst;
}

void *memset(void *dst, int c, size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    while (n-- > 0u) *d++ = (uint8_t)c;
    return dst;
}

int memcmp(const void *a, const void *b, size_t n)
{
    const uint8_t *x = (const uint8_t *)a;
    const uint8_t *y = (const uint8_t *)b;
    while (n-- > 0u) {
        if (*x != *y) return (int)*x - (int)*y;
        x++;
        y++;
    }
    return 0;
}

size_t strlen(const char *s)
{
    size_t n = 0;
    while (s[n] != '\0') n++;
    return n;
}

int strcmp(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return (int)(uint8_t)*a - (int)(uint8_t)*b;
}

int strncmp(const char *a, const char *b, size_t n)
{
    while (n > 0u && *a != '\0' && *a == *b) {
        a++;
        b++;
        n--;
    }
    if (n == 0u) return 0;
    return (int)(uint8_t)*a - (int)(uint8_t)*b;
}

char *strcpy(char *dst, const char *src)
{
    char *d = dst;
    while ((*d++ = *src++) != '\0') { }
    return dst;
}

char *strncpy(char *dst, const char *src, size_t n)
{
    size_t i = 0;
    while (i < n && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    while (i < n) dst[i++] = '\0';
    return dst;
}

char *strchr(const char *s, int c)
{
    while (*s != '\0') {
        if (*s == (char)c) return (char *)s;
        s++;
    }
    return (c == 0) ? (char *)s : 0;
}

char *strrchr(const char *s, int c)
{
    const char *last = 0;
    while (*s != '\0') {
        if (*s == (char)c) last = s;
        s++;
    }
    if (c == 0) return (char *)s;
    return (char *)last;
}

char *strstr(const char *hay, const char *needle)
{
    size_t nl = strlen(needle);
    if (nl == 0u) return (char *)hay;
    while (*hay != '\0') {
        if (strncmp(hay, needle, nl) == 0) return (char *)hay;
        hay++;
    }
    return 0;
}

/* 大小写不敏感比较（UnQLite 的 SyStrnicmp） */
int strncasecmp(const char *a, const char *b, size_t n)
{
    while (n > 0u && *a != '\0') {
        int ca = (int)(uint8_t)*a, cb = (int)(uint8_t)*b;
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return ca - cb;
        a++;
        b++;
        n--;
    }
    return 0;
}

/* ---- 字符分类 ---- */
int isspace(int c) { return c == ' ' || c == '\t' || c == '\n' || c == '\v' || c == '\f' || c == '\r'; }
int isdigit(int c) { return c >= '0' && c <= '9'; }
int isupper(int c) { return c >= 'A' && c <= 'Z'; }
int islower(int c) { return c >= 'a' && c <= 'z'; }
int isalpha(int c) { return isupper(c) || islower(c); }
int isalnum(int c) { return isalpha(c) || isdigit(c); }
int isxdigit(int c) { return isdigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
int isprint(int c) { return c >= 0x20 && c < 0x7F; }
int isgraph(int c) { return c > 0x20 && c < 0x7F; }
int ispunct(int c) { return isgraph(c) && !isalnum(c); }
int iscntrl(int c) { return (c >= 0 && c < 0x20) || c == 0x7F; }
int toupper(int c) { return islower(c) ? c - 32 : c; }
int tolower(int c) { return isupper(c) ? c + 32 : c; }

/* ---- 堆 ----
 * 固件只导出 heap_malloc/heap_zalloc/heap_free，没有 heap_realloc，也查不到
 * 单块大小。因此用一个旁表记录分配长度，realloc 时才知道该复制多少字节。
 * 没记录到（表满/外来指针）就只分配不复制——宁可丢内容也不越界读。
 */
#define ALLOC_SLOTS 512

static struct {
    void *ptr;
    uint32_t size;
} s_allocs[ALLOC_SLOTS];

static void alloc_note(void *p, uint32_t size)
{
    int i;
    if (p == 0) return;
    for (i = 0; i < ALLOC_SLOTS; i++) {
        if (s_allocs[i].ptr == 0) {
            s_allocs[i].ptr = p;
            s_allocs[i].size = size;
            return;
        }
    }
}

static uint32_t alloc_take(void *p)
{
    int i;
    if (p == 0) return 0;
    for (i = 0; i < ALLOC_SLOTS; i++) {
        if (s_allocs[i].ptr == p) {
            uint32_t size = s_allocs[i].size;
            s_allocs[i].ptr = 0;
            s_allocs[i].size = 0;
            return size;
        }
    }
    return 0;
}

void *malloc(size_t n)
{
    void *p;
    if (n == 0u) n = 1;
    p = fw_malloc()((uint32_t)n);
    alloc_note(p, (uint32_t)n);
    return p;
}

void *calloc(size_t n, size_t size)
{
    size_t total = n * size;
    void *p;
    if (total == 0u) total = 1;
    if (fw_zalloc() != 0) {
        p = fw_zalloc()((uint32_t)total);
    } else {
        p = fw_malloc()((uint32_t)total);
        if (p != 0) memset(p, 0, total);
    }
    alloc_note(p, (uint32_t)total);
    return p;
}

void free(void *p)
{
    if (p == 0) return;
    (void)alloc_take(p);
    (void)fw_free()(p);
}

void *realloc(void *p, size_t n)
{
    void *q;
    uint32_t old;
    if (p == 0) return malloc(n);
    if (n == 0u) {
        free(p);
        return 0;
    }
    old = alloc_take(p);
    q = malloc(n);
    if (q == 0) {
        alloc_note(p, old); /* 失败则保留原块 */
        return 0;
    }
    if (old != 0u) {
        memcpy(q, p, (old < (uint32_t)n) ? old : (uint32_t)n);
    }
    (void)fw_free()(p);
    return q;
}

/* ---- errno ---- */
int *__mini_errno_location(void)
{
    return fw_errno()();
}

/* ---- 文件 IO ---- */
int open(const char *path, int flags, ...)
{
    int mode = 0666;
    return fw_open()(path, flags, mode);
}

int close(int fd)
{
    return fw_close()(fd);
}

int32_t read(int fd, void *buf, uint32_t n)
{
    return fw_read()(fd, buf, n);
}

int32_t write(int fd, const void *buf, uint32_t n)
{
    return fw_write()(fd, buf, n);
}

int64_t lseek(int fd, int64_t offset, int whence)
{
    return fw_lseek()(fd, offset, whence);
}

int unlink(const char *path)
{
    return fw_unlink()(path);
}

int fsync(int fd)
{
    return fw_fsync()(fd);
}

int rename(const char *a, const char *b)
{
    return fw_rename()(a, b);
}

int mkdir(const char *path, uint32_t mode)
{
    return fw_mkdir()(path, mode);
}

/* ftruncate：固件没有导出，UnQLite 仅在回滚 journal 时用到 */
int ftruncate(int fd, int64_t len)
{
    (void)fd;
    (void)len;
    return -1;
}

/* stat 系列自行填充，避开 NuttX 结构体布局差异 */
int stat(const char *path, struct stat *st)
{
    int fd;
    int64_t size;
    if (st == 0) return -1;
    fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    size = lseek(fd, 0, 2);
    close(fd);
    memset(st, 0, sizeof *st);
    st->st_mode = 0100644u; /* S_IFREG | 0644 */
    st->st_size = (size > 0) ? (uint64_t)size : 0u;
    return 0;
}

int lstat(const char *path, struct stat *st)
{
    return stat(path, st);
}

int fstat(int fd, struct stat *st)
{
    int64_t cur;
    int64_t size;
    if (st == 0) return -1;
    cur = lseek(fd, 0, 1);
    size = lseek(fd, 0, 2);
    if (cur >= 0) (void)lseek(fd, cur, 0);
    memset(st, 0, sizeof *st);
    st->st_mode = 0100644u;
    st->st_size = (size > 0) ? (uint64_t)size : 0u;
    return 0;
}

int access(const char *path, int mode)
{
    int fd;
    (void)mode;
    fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    close(fd);
    return 0;
}

/* ---- 时间 ---- */
typedef struct {
    int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst;
} tm_local;

time_t time(time_t *out)
{
    struct { int64_t sec; int32_t nsec; } ts;
    typedef int (*gt_fn)(uint32_t, void *);
    int64_t v = 0;
    ts.sec = 0;
    ts.nsec = 0;
    if (((gt_fn)(uintptr_t)FW_CLOCK_GETTIME)(0u, &ts) == 0) v = ts.sec;
    if (out) *out = v;
    return v;
}

static void epoch_to_tm(int64_t t, tm_local *tm)
{
    int64_t days = t / 86400;
    int64_t rem = t % 86400;
    int64_t z, era, doe, yoe, y, doy, mp, d, m;
    if (rem < 0) {
        rem += 86400;
        days--;
    }
    tm->tm_hour = (int)(rem / 3600);
    tm->tm_min = (int)((rem % 3600) / 60);
    tm->tm_sec = (int)(rem % 60);
    /* Howard Hinnant 的 civil_from_days */
    z = days + 719468;
    era = (z >= 0 ? z : z - 146096) / 146097;
    doe = z - era * 146097;
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = yoe + era * 400;
    doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = (mp < 10) ? mp + 3 : mp - 9;
    tm->tm_year = (int)(y + (m <= 2 ? 1 : 0) - 1900);
    tm->tm_mon = (int)m - 1;
    tm->tm_mday = (int)d;
    tm->tm_wday = (int)((days + 4) % 7);
    if (tm->tm_wday < 0) tm->tm_wday += 7;
    tm->tm_yday = 0;
    tm->tm_isdst = 0;
}

struct tm *gmtime(const time_t *t)
{
    static tm_local s_tm;
    if (t == 0) return 0;
    epoch_to_tm(*t, &s_tm);
    return (struct tm *)&s_tm;
}

struct tm *localtime(const time_t *t)
{
    /* 设备本地时区由固件维护，这里按 UTC 返回（UnQLite 只用于头部时间戳） */
    return gmtime(t);
}

time_t mktime(struct tm *tm)
{
    int64_t days;
    int y = tm->tm_year + 1900;
    int m = tm->tm_mon + 1;
    int64_t era, yoe, doy, doe;
    y -= (m <= 2) ? 1 : 0;
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = y - era * 400;
    doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + tm->tm_mday - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    days = era * 146097 + doe - 719468;
    return (time_t)(days * 86400 + tm->tm_hour * 3600 + tm->tm_min * 60 + tm->tm_sec);
}

int gettimeofday(struct timeval *tv, struct timezone *tz)
{
    (void)tz;
    if (tv) {
        time_t now = time(0);
        tv->tv_sec = now;
        tv->tv_usec = 0;
    }
    return 0;
}

uint32_t sleep(uint32_t sec) { (void)sec; return 0; }
int usleep(uint32_t us) { (void)us; return 0; }

/* ---- 进程/用户信息：设备上无意义，返回固定值 ---- */
int getpid(void) { return 1; }
uint32_t getuid(void) { return 0; }
uint32_t getgid(void) { return 0; }
uint32_t umask(uint32_t m) { (void)m; return 022; }

/* ---- Jx9 VFS：整块不用，全部桩 ---- */
char *getenv(const char *name) { (void)name; return 0; }
int setenv(const char *n, const char *v, int o) { (void)n; (void)v; (void)o; return -1; }
int unsetenv(const char *n) { (void)n; return -1; }
int chdir(const char *p) { (void)p; return -1; }
char *getcwd(char *b, size_t n) { if (b && n) b[0] = '\0'; return 0; }
int chmod(const char *p, uint32_t m) { (void)p; (void)m; return -1; }
int chown(const char *p, uint32_t u, uint32_t g) { (void)p; (void)u; (void)g; return -1; }
int chroot(const char *p) { (void)p; return -1; }
int link(const char *a, const char *b) { (void)a; (void)b; return -1; }
int symlink(const char *a, const char *b) { (void)a; (void)b; return -1; }
int32_t readlink(const char *p, char *b, uint32_t n) { (void)p; (void)b; (void)n; return -1; }
int rmdir(const char *p) { (void)p; return -1; }
int utime(const char *p, const struct utimbuf *u) { (void)p; (void)u; return -1; }
char *realpath(const char *p, char *out) { (void)p; if (out) out[0] = '\0'; return 0; }
int fcntl(int fd, int cmd, ...)
{
    (void)fd;
    if (cmd == F_GETLK) {
        va_list ap;
        struct flock *fl;
        va_start(ap, cmd);
        fl = va_arg(ap, struct flock *);
        va_end(ap);
        if (fl != 0) fl->l_type = F_UNLCK;
        return 0;
    }
    if (cmd == F_SETLK || cmd == F_SETLKW || cmd == F_GETFD || cmd == F_SETFD) {
        return 0;
    }
    return -1;
}
int flock(int fd, int op) { (void)fd; (void)op; return -1; }
int truncate(const char *p, int64_t l) { (void)p; (void)l; return -1; }
int statvfs(const char *p, struct statvfs *s) { (void)p; (void)s; return -1; }
int fstatvfs(int fd, struct statvfs *s) { (void)fd; (void)s; return -1; }
int uname(struct utsname *u) { (void)u; return -1; }
int system(const char *c) { (void)c; return -1; }
struct passwd *getpwuid(int u) { (void)u; return 0; }
struct passwd *getpwnam(const char *n) { (void)n; return 0; }
struct group *getgrgid(int g) { (void)g; return 0; }
struct group *getgrnam(const char *n) { (void)n; return 0; }

void *mmap(void *a, size_t l, int p, int f, int fd, int64_t off)
{
    (void)a; (void)l; (void)p; (void)f; (void)fd; (void)off;
    return (void *)-1;
}
int munmap(void *a, size_t l) { (void)a; (void)l; return -1; }
int mprotect(void *a, size_t l, int p) { (void)a; (void)l; (void)p; return -1; }
int msync(void *a, size_t l, int f) { (void)a; (void)l; (void)f; return -1; }

DIR *opendir(const char *p) { (void)p; return 0; }
struct dirent *readdir(DIR *d) { (void)d; return 0; }
int closedir(DIR *d) { (void)d; return -1; }
void rewinddir(DIR *d) { (void)d; }

int readv(int fd, const struct iovec *v, int n)
{
    int32_t total = 0;
    int i;
    for (i = 0; i < n; i++) {
        int32_t r = read(fd, v[i].iov_base, (uint32_t)v[i].iov_len);
        if (r < 0) return total ? total : r;
        total += r;
        if ((uint32_t)r < v[i].iov_len) break;
    }
    return total;
}

int writev(int fd, const struct iovec *v, int n)
{
    int32_t total = 0;
    int i;
    for (i = 0; i < n; i++) {
        int32_t r = write(fd, v[i].iov_base, (uint32_t)v[i].iov_len);
        if (r < 0) return total ? total : r;
        total += r;
    }
    return total;
}

/* ---- 精简 printf：只满足 UnQLite 的错误信息格式化 ---- */
typedef struct {
    char *buf;
    size_t cap;
    size_t len;
} outbuf;

static void put(outbuf *o, char c)
{
    if (o->len + 1 < o->cap) o->buf[o->len] = c;
    o->len++;
}

static void puts_str(outbuf *o, const char *s)
{
    if (s == 0) s = "(null)";
    while (*s) put(o, *s++);
}

static void put_uint(outbuf *o, uint64_t v, int base, int width, char pad)
{
    char tmp[24];
    int n = 0;
    if (v == 0) tmp[n++] = '0';
    while (v > 0) {
        int d = (int)(v % (uint64_t)base);
        tmp[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
        v /= (uint64_t)base;
    }
    while (width > n) {
        put(o, pad);
        width--;
    }
    while (n > 0) put(o, tmp[--n]);
}

static void put_int(outbuf *o, int64_t v, int base, int width, char pad)
{
    if (v < 0) {
        put(o, '-');
        put_uint(o, (uint64_t)(-v), base, width ? width - 1 : 0, pad);
    } else {
        put_uint(o, (uint64_t)v, base, width, pad);
    }
}

static size_t vformat(char *buf, size_t cap, const char *fmt, va_list ap)
{
    outbuf o;
    o.buf = buf;
    o.cap = cap;
    o.len = 0;

    while (*fmt) {
        if (*fmt != '%') {
            put(&o, *fmt++);
            continue;
        }
        fmt++;
        {
            int width = 0;
            char pad = ' ';
            int is_long = 0;
            if (*fmt == '0') pad = '0';
            while (*fmt >= '0' && *fmt <= '9') {
                width = width * 10 + (*fmt - '0');
                fmt++;
            }
            while (*fmt == 'l' || *fmt == 'z' || *fmt == 'h') {
                if (*fmt == 'l') is_long = 1;
                fmt++;
                if (is_long && *fmt == 'l') fmt++;
            }
            switch (*fmt) {
            case 's':
                puts_str(&o, va_arg(ap, const char *));
                break;
            case 'c':
                put(&o, (char)va_arg(ap, int));
                break;
            case 'd':
            case 'i':
                if (is_long) {
                    put_int(&o, va_arg(ap, int64_t), 10, width, pad);
                } else {
                    put_int(&o, va_arg(ap, int), 10, width, pad);
                }
                break;
            case 'u':
                if (is_long) {
                    put_uint(&o, va_arg(ap, uint64_t), 10, width, pad);
                } else {
                    put_uint(&o, va_arg(ap, unsigned), 10, width, pad);
                }
                break;
            case 'x':
            case 'X':
                if (is_long) {
                    put_uint(&o, va_arg(ap, uint64_t), 16, width, pad);
                } else {
                    put_uint(&o, va_arg(ap, unsigned), 16, width, pad);
                }
                break;
            case 'p':
                puts_str(&o, "0x");
                put_uint(&o, (uintptr_t)va_arg(ap, void *), 16, 8, '0');
                break;
            case '%':
                put(&o, '%');
                break;
            default:
                put(&o, '%');
                put(&o, *fmt);
                break;
            }
            if (*fmt) fmt++;
        }
    }
    if (o.cap) {
        size_t at = (o.len < o.cap) ? o.len : o.cap - 1;
        buf[at] = '\0';
    }
    return o.len;
}

int vsnprintf(char *buf, size_t cap, const char *fmt, va_list ap)
{
    return (int)vformat(buf, cap, fmt, ap);
}

int snprintf(char *buf, size_t cap, const char *fmt, ...)
{
    va_list ap;
    int r;
    va_start(ap, fmt);
    r = (int)vformat(buf, cap, fmt, ap);
    va_end(ap);
    return r;
}

int sprintf(char *buf, const char *fmt, ...)
{
    va_list ap;
    int r;
    va_start(ap, fmt);
    r = (int)vformat(buf, (size_t)-1, fmt, ap);
    va_end(ap);
    return r;
}

int sscanf(const char *s, const char *fmt, ...)
{
    (void)s;
    (void)fmt;
    return 0;
}
