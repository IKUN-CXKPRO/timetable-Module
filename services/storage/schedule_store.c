/*
 * schedule_store.c — 日程条目的本地存储（纯 C，不依赖 libc）
 *
 * 只用固件的 open/read/write/close 与 clock_gettime/localtime_r。
 */
#include <stdint.h>

#include "firmware.h"
#include "schedule_store.h"
#include "timetable.h"

typedef int (*open_fn)(const char *path, int flags, ...);
typedef int (*read_fn)(int fd, void *buf, uint32_t len);
typedef int (*write_fn)(int fd, const void *buf, uint32_t len);
typedef int (*close_fn)(int fd);
typedef int (*clock_gettime_fn)(uint32_t clock_id, uint64_t *ts);
typedef int32_t *(*localtime_r_fn)(const uint8_t *timep, int32_t *tm);

#define STORE_PATH TT_DATA_DIR "/schedules.txt"
#define STORE_MAX_BYTES 1024

static uint32_t str_len(const char *s)
{
    uint32_t n = 0;
    while (s[n] != '\0') n++;
    return n;
}

static void str_copy(char *dst, const char *src, uint32_t cap)
{
    uint32_t i = 0;
    while (i + 1 < cap && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void zero(void *base, uint32_t size)
{
    uint8_t *p = (uint8_t *)base;
    uint32_t i;
    for (i = 0; i < size; i++) p[i] = 0;
}

static int append_u32(char *buf, int at, uint32_t value)
{
    char tmp[12];
    int n = 0;
    do {
        tmp[n++] = (char)('0' + (value % 10u));
        value /= 10u;
    } while (value != 0u && n < 11);
    while (n > 0) buf[at++] = tmp[--n];
    return at;
}

static uint32_t parse_u32(const char *s, int *consumed)
{
    uint32_t value = 0;
    int n = 0;
    while (s[n] >= '0' && s[n] <= '9') {
        value = value * 10u + (uint32_t)(s[n] - '0');
        n++;
    }
    if (consumed) *consumed = n;
    return value;
}

static void ensure_store_dir(void)
{
    typedef int (*mkdir_fn)(const char *, uint32_t);
    const mkdir_fn mk = (mkdir_fn)(uintptr_t)FW_MKDIR;
    if (mk == 0) return;
    (void)mk("/data", 0755u);
    (void)mk(TT_DATA_DIR, 0755u);
}

static uint32_t file_read_all(char *buf, uint32_t cap)
{
    open_fn open_f = (open_fn)(uintptr_t)FW_OPEN;
    read_fn read_f = (read_fn)(uintptr_t)FW_READ;
    close_fn close_f = (close_fn)(uintptr_t)FW_CLOSE;
    int fd;
    int got;
    uint32_t total = 0;

    /* NuttX O_RDONLY = 1 */
    fd = open_f(STORE_PATH, 1);
    if (fd < 0) return 0;
    while (total + 1 < cap) {
        got = read_f(fd, buf + total, cap - 1 - total);
        if (got <= 0) break;
        total += (uint32_t)got;
    }
    buf[total] = '\0';
    (void)close_f(fd);
    return total;
}

static int file_write_all(const char *data, uint32_t len)
{
    open_fn open_f = (open_fn)(uintptr_t)FW_OPEN;
    write_fn write_f = (write_fn)(uintptr_t)FW_WRITE;
    close_fn close_f = (close_fn)(uintptr_t)FW_CLOSE;
    int fd;
    int written;

    ensure_store_dir();
    /* NuttX: O_WRONLY=2, O_CREAT=4, O_TRUNC=0x20 */
    fd = open_f(STORE_PATH, 2 | 4 | 0x20, 0666);
    if (fd < 0) return -1;
    written = write_f(fd, data, len);
    (void)close_f(fd);
    return (written == (int)len) ? 0 : -2;
}

int tt_store_load(tt_schedule *out, int capacity)
{
    static char raw[STORE_MAX_BYTES];
    uint32_t size;
    uint32_t pos = 0;
    int count = 0;

    if (out == 0 || capacity <= 0) return 0;
    size = file_read_all(raw, sizeof(raw));
    if (size == 0) return 0;

    while (pos < size && count < capacity) {
        /* 一行一条 */
        int field = 0;
        tt_schedule item;
        char *p = &raw[pos];
        char *line_end = p;

        zero(&item, sizeof(item));
        while (line_end < raw + size && *line_end != '\n' && *line_end != '\r') line_end++;
        if (line_end == p) { /* 空行 */
            pos = (uint32_t)(line_end - raw) + 1;
            continue;
        }
        *line_end = '\0';

        while (*p != '\0' && field < 12) {
            char *sep = p;
            int consumed;
            while (*sep != '\0' && *sep != '|') sep++;
            if (*sep == '|') *sep = '\0';
            switch (field) {
            case 0: str_copy(item.name, p, TT_NAME_MAX); break;
            case 1: str_copy(item.place, p, TT_PLACE_MAX); break;
            case 2: item.start_hour = (uint8_t)parse_u32(p, &consumed); break;
            case 3: item.start_min = (uint8_t)parse_u32(p, &consumed); break;
            case 4: item.end_hour = (uint8_t)parse_u32(p, &consumed); break;
            case 5: item.end_min = (uint8_t)parse_u32(p, &consumed); break;
            case 6: item.remind = (uint8_t)parse_u32(p, &consumed); break;
            case 7: item.repeat = (uint8_t)parse_u32(p, &consumed); break;
            case 8: item.alarm = (uint8_t)parse_u32(p, &consumed); break;
            case 9: item.year = (uint16_t)parse_u32(p, &consumed); break;
            case 10: item.month = (uint8_t)parse_u32(p, &consumed); break;
            case 11: item.day = (uint8_t)parse_u32(p, &consumed); break;
            default: break;
            }
            field++;
            p = (*sep == '\0') ? sep : sep + 1;
        }
        if (item.name[0] != '\0') out[count++] = item;
        pos = (uint32_t)(line_end - raw) + 1;
    }
    /* 老版本存的数据没有日期字段，按今天补上 */
    {
        int i;
        uint16_t y;
        uint8_t mo, d;
        int need = 0;
        for (i = 0; i < count; i++) {
            if (out[i].year == 0u) { need = 1; break; }
        }
        if (need) {
            tt_clock_today(&y, &mo, &d);
            for (i = 0; i < count; i++) {
                if (out[i].year == 0u) {
                    out[i].year = y;
                    out[i].month = mo;
                    out[i].day = d;
                }
            }
        }
    }
    return count;
}

int tt_store_save(const tt_schedule *items, int count)
{
    static char buf[STORE_MAX_BYTES];
    int at = 0;
    int i;

    if (items == 0 || count < 0) return -1;
    for (i = 0; i < count && at < (int)sizeof(buf) - 96; i++) {
        const tt_schedule *it = &items[i];
        const char *fields[2];
        int f;
        fields[0] = it->name;
        fields[1] = it->place;
        for (f = 0; f < 2; f++) {
            const char *s = fields[f];
            while (*s != '\0' && at < (int)sizeof(buf) - 2) buf[at++] = *s++;
            buf[at++] = '|';
        }
        at = append_u32(buf, at, it->start_hour);   buf[at++] = '|';
        at = append_u32(buf, at, it->start_min);    buf[at++] = '|';
        at = append_u32(buf, at, it->end_hour);     buf[at++] = '|';
        at = append_u32(buf, at, it->end_min);      buf[at++] = '|';
        at = append_u32(buf, at, it->remind);       buf[at++] = '|';
        at = append_u32(buf, at, it->repeat);       buf[at++] = '|';
        at = append_u32(buf, at, it->alarm);        buf[at++] = '|';
        at = append_u32(buf, at, it->year);         buf[at++] = '|';
        at = append_u32(buf, at, it->month);        buf[at++] = '|';
        at = append_u32(buf, at, it->day);          buf[at++] = '\n';
    }
    return file_write_all(buf, (uint32_t)at);
}

int tt_store_append(const tt_schedule *item)
{
    static tt_schedule items[TT_MAX_SCHEDULES];
    int count;

    if (item == 0) return -1;
    count = tt_store_load(items, TT_MAX_SCHEDULES);
    if (count >= TT_MAX_SCHEDULES) return -3;
    items[count] = *item;
    return tt_store_save(items, count + 1);
}

void tt_clock_now(uint8_t *hour, uint8_t *minute)
{
    clock_gettime_fn gettime_f = (clock_gettime_fn)(uintptr_t)FW_CLOCK_GETTIME;
    localtime_r_fn localtime_f = (localtime_r_fn)(uintptr_t)FW_LOCALTIME_R;
    uint64_t ts[2] = {0, 0};
    int32_t tm[11];

    if (hour) *hour = 0;
    if (minute) *minute = 0;
    zero(tm, sizeof(tm));
    if (gettime_f(0u, ts) != 0) return;
    if (localtime_f((const uint8_t *)ts, tm) == 0) return;
    if (hour) *hour = (uint8_t)(tm[2] & 0xFF);
    if (minute) *minute = (uint8_t)(tm[1] & 0xFF);
}

void tt_clock_today(uint16_t *year, uint8_t *month, uint8_t *day)
{
    clock_gettime_fn gettime_f = (clock_gettime_fn)(uintptr_t)FW_CLOCK_GETTIME;
    localtime_r_fn localtime_f = (localtime_r_fn)(uintptr_t)FW_LOCALTIME_R;
    uint64_t ts[2] = {0, 0};
    int32_t tm[11];
    uint32_t i;

    if (year) *year = 2026;
    if (month) *month = 1;
    if (day) *day = 1;
    for (i = 0; i < 11u; i++) tm[i] = 0;
    if (gettime_f(0u, ts) != 0) return;
    if (localtime_f((const uint8_t *)ts, tm) == 0) return;
    /* tm[3]=mday tm[4]=mon(0 基) tm[5]=year(1900 基) */
    if (year) *year = (uint16_t)(tm[5] + 1900);
    if (month) *month = (uint8_t)(tm[4] + 1);
    if (day) *day = (uint8_t)tm[3];
}

void tt_schedule_preset(tt_schedule *item)
{
    uint8_t hour;
    uint8_t minute;

    if (item == 0) return;
    zero(item, sizeof(*item));
    str_copy(item->name, "test", TT_NAME_MAX);
    tt_clock_today(&item->year, &item->month, &item->day);
    tt_clock_now(&hour, &minute);
    minute = (uint8_t)(minute + 1);
    if (minute >= 60) {
        minute = (uint8_t)(minute - 60);
        hour = (uint8_t)((hour + 1) % 24);
    }
    item->start_hour = hour;
    item->start_min = minute;
    item->end_hour = hour;
    item->end_min = (uint8_t)(minute + 1);
    if (item->end_min >= 60) {
        item->end_min = (uint8_t)(item->end_min - 60);
        item->end_hour = (uint8_t)((item->end_hour + 1) % 24);
    }
    item->remind = 0;
    item->repeat = 0;
    item->alarm = 0;
}
