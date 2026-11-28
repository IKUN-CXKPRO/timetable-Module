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

static uint32_t file_read_all(char *buf, uint32_t cap)
{
    open_fn open_f = (open_fn)(uintptr_t)FW_OPEN;
    read_fn read_f = (read_fn)(uintptr_t)FW_READ;
    close_fn close_f = (close_fn)(uintptr_t)FW_CLOSE;
    int fd;
    int got;
    uint32_t total = 0;

    fd = open_f(STORE_PATH, 0 /* O_RDONLY */);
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

    /* 2 = O_RDWR, 0x200 = O_CREAT, 0x400 = O_TRUNC（NuttX 取值，与 Chaos 一致） */
    fd = open_f(STORE_PATH, 2 | 0x200 | 0x400, 0666);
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

        while (*p != '\0' && field < 9) {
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
            default: break;
            }
            field++;
            p = (*sep == '\0') ? sep : sep + 1;
        }
        if (item.name[0] != '\0') out[count++] = item;
        pos = (uint32_t)(line_end - raw) + 1;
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
        at = append_u32(buf, at, it->alarm);        buf[at++] = '\n';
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

void tt_schedule_preset(tt_schedule *item)
{
    uint8_t hour;
    uint8_t minute;

    if (item == 0) return;
    zero(item, sizeof(*item));
    str_copy(item->name, "test", TT_NAME_MAX);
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
