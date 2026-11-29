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
#define STORE_MAX_BYTES 2048

static void str_copy(char *dst, const char *src, uint32_t cap)
{
    uint32_t i = 0;
    while (i + 1u < cap && src[i] != '\0') {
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

    fd = open_f(STORE_PATH, 1); /* NuttX O_RDONLY = 1 */
    if (fd < 0) return 0;
    while (total + 1u < cap) {
        got = read_f(fd, buf + total, cap - 1u - total);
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
    written = (len > 0u) ? write_f(fd, data, len) : 0;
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
        int field = 0;
        tt_schedule item;
        char *p = &raw[pos];
        char *line_end = p;

        zero(&item, sizeof(item));
        item.repeat_interval = 1u;
        item.remind_enabled = 1u;
        while (line_end < raw + size && *line_end != '\n' && *line_end != '\r') line_end++;
        if (line_end == p) {
            pos = (uint32_t)(line_end - raw) + 1u;
            continue;
        }
        *line_end = '\0';

        while (*p != '\0' && field < 22) {
            char *sep = p;
            int consumed;
            int has_more;
            while (*sep != '\0' && *sep != '|') sep++;
            has_more = (*sep == '|');
            if (has_more) *sep = '\0';
            switch (field) {
            case 0: str_copy(item.name, p, TT_NAME_MAX); break;
            case 1: str_copy(item.place, p, TT_PLACE_MAX); break;
            case 2: item.start_hour = (uint8_t)parse_u32(p, &consumed); break;
            case 3: item.start_min = (uint8_t)parse_u32(p, &consumed); break;
            case 4: item.end_hour = (uint8_t)parse_u32(p, &consumed); break;
            case 5: item.end_min = (uint8_t)parse_u32(p, &consumed); break;
            case 6: item.remind_min = (uint16_t)parse_u32(p, &consumed); break;
            case 7: item.repeat_type = (uint8_t)parse_u32(p, &consumed); break;
            case 8: item.alarm = (uint8_t)parse_u32(p, &consumed); break;
            case 9: item.start_year = (uint16_t)parse_u32(p, &consumed); break;
            case 10: item.start_month = (uint8_t)parse_u32(p, &consumed); break;
            case 11: item.start_day = (uint8_t)parse_u32(p, &consumed); break;
            case 12: str_copy(item.note, p, TT_NOTE_MAX); break;
            case 13: item.event_type = (uint8_t)parse_u32(p, &consumed); break;
            case 14: item.all_day = (uint8_t)parse_u32(p, &consumed); break;
            case 15: item.end_year = (uint16_t)parse_u32(p, &consumed); break;
            case 16: item.end_month = (uint8_t)parse_u32(p, &consumed); break;
            case 17: item.end_day = (uint8_t)parse_u32(p, &consumed); break;
            case 18: item.repeat_freq = (uint8_t)parse_u32(p, &consumed); break;
            case 19: item.repeat_interval = (uint8_t)parse_u32(p, &consumed); break;
            case 20: item.remind_enabled = (uint8_t)parse_u32(p, &consumed); break;
            case 21: item.countdown = (uint8_t)parse_u32(p, &consumed); break;
            default: break;
            }
            field++;
            if (!has_more) break;
            p = sep + 1;
        }
        if (item.repeat_interval == 0u) item.repeat_interval = 1u;
        if (item.end_year == 0u) {
            item.end_year = item.start_year;
            item.end_month = item.start_month;
            item.end_day = item.start_day;
        }
        if (item.name[0] != '\0') out[count++] = item;
        pos = (uint32_t)(line_end - raw) + 1u;
    }
    return count;
}

int tt_store_save(const tt_schedule *items, int count)
{
    static char buf[STORE_MAX_BYTES];
    int at = 0;
    int i;

    if (items == 0 || count < 0) return -1;
    for (i = 0; i < count && at < (int)sizeof(buf) - 180; i++) {
        const tt_schedule *it = &items[i];
        const char *fields[2];
        int f;
        fields[0] = it->name;
        fields[1] = it->place;
        for (f = 0; f < 2; f++) {
            const char *s = fields[f];
            while (*s != '\0' && at < (int)sizeof(buf) - 2) {
                if (*s != '|' && *s != '\n' && *s != '\r') buf[at++] = *s;
                s++;
            }
            buf[at++] = '|';
        }
        at = append_u32(buf, at, it->start_hour);      buf[at++] = '|';
        at = append_u32(buf, at, it->start_min);       buf[at++] = '|';
        at = append_u32(buf, at, it->end_hour);        buf[at++] = '|';
        at = append_u32(buf, at, it->end_min);         buf[at++] = '|';
        at = append_u32(buf, at, it->remind_min);      buf[at++] = '|';
        at = append_u32(buf, at, it->repeat_type);     buf[at++] = '|';
        at = append_u32(buf, at, it->alarm);           buf[at++] = '|';
        at = append_u32(buf, at, it->start_year);      buf[at++] = '|';
        at = append_u32(buf, at, it->start_month);     buf[at++] = '|';
        at = append_u32(buf, at, it->start_day);       buf[at++] = '|';
        {
            const char *s = it->note;
            while (*s != '\0' && at < (int)sizeof(buf) - 2) {
                if (*s != '|' && *s != '\n' && *s != '\r') buf[at++] = *s;
                s++;
            }
            buf[at++] = '|';
        }
        at = append_u32(buf, at, it->event_type);      buf[at++] = '|';
        at = append_u32(buf, at, it->all_day);         buf[at++] = '|';
        at = append_u32(buf, at, it->end_year);        buf[at++] = '|';
        at = append_u32(buf, at, it->end_month);       buf[at++] = '|';
        at = append_u32(buf, at, it->end_day);         buf[at++] = '|';
        at = append_u32(buf, at, it->repeat_freq);     buf[at++] = '|';
        at = append_u32(buf, at, it->repeat_interval); buf[at++] = '|';
        at = append_u32(buf, at, it->remind_enabled);  buf[at++] = '|';
        at = append_u32(buf, at, it->countdown);       buf[at++] = '\n';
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

int tt_store_update(int index, const tt_schedule *item)
{
    static tt_schedule items[TT_MAX_SCHEDULES];
    int count;

    if (item == 0 || index < 0) return -1;
    count = tt_store_load(items, TT_MAX_SCHEDULES);
    if (index >= count) return -2;
    items[index] = *item;
    return tt_store_save(items, count);
}

int tt_store_delete(int index)
{
    static tt_schedule items[TT_MAX_SCHEDULES];
    int count;
    int i;

    if (index < 0) return -1;
    count = tt_store_load(items, TT_MAX_SCHEDULES);
    if (index >= count) return -2;
    for (i = index; i + 1 < count; i++) {
        items[i] = items[i + 1];
    }
    return tt_store_save(items, count - 1);
}

int32_t *tt_localtime_r(const void *timep, int32_t *tm)
{
    localtime_r_fn localtime_f = (localtime_r_fn)(uintptr_t)FW_LOCALTIME_R;
    int64_t t, days, rem, z, era, doe, yoe, yr, doy, mp, dy, mo;
    if (timep == 0 || tm == 0) return 0;
    if (localtime_f != 0) return localtime_f((const uint8_t *)timep, tm);

    t = *(const int64_t *)timep + 8 * 3600;
    days = t / 86400;
    rem = t % 86400;
    if (rem < 0) { rem += 86400; days--; }
    tm[0] = (int32_t)(rem % 60);
    tm[1] = (int32_t)((rem / 60) % 60);
    tm[2] = (int32_t)(rem / 3600);

    z = days + 719468;
    era = (z >= 0 ? z : z - 146096) / 146097;
    doe = z - era * 146097;
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    yr = yoe + era * 400;
    doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    mp = (5 * doy + 2) / 153;
    dy = doy - (153 * mp + 2) / 5 + 1;
    mo = (mp < 10) ? mp + 3 : mp - 9;
    tm[3] = (int32_t)dy;
    tm[4] = (int32_t)mo - 1;
    tm[5] = (int32_t)(yr + (mo <= 2 ? 1 : 0) - 1900);
    return tm;
}

void tt_clock_now(uint8_t *hour, uint8_t *minute)
{
    clock_gettime_fn gettime_f = (clock_gettime_fn)(uintptr_t)FW_CLOCK_GETTIME;
    uint64_t ts[2] = {0, 0};
    int32_t tm[11];

    if (hour) *hour = 0;
    if (minute) *minute = 0;
    zero(tm, sizeof(tm));
    if (gettime_f(0u, ts) != 0) return;
    if (tt_localtime_r(ts, tm) == 0) return;
    if (hour) *hour = (uint8_t)(tm[2] & 0xFF);
    if (minute) *minute = (uint8_t)(tm[1] & 0xFF);
}

void tt_clock_today(uint16_t *year, uint8_t *month, uint8_t *day)
{
    clock_gettime_fn gettime_f = (clock_gettime_fn)(uintptr_t)FW_CLOCK_GETTIME;
    uint64_t ts[2] = {0, 0};
    int32_t tm[11];
    uint32_t i;

    if (year) *year = 2026;
    if (month) *month = 1;
    if (day) *day = 1;
    for (i = 0; i < 11u; i++) tm[i] = 0;
    if (gettime_f(0u, ts) != 0) return;
    if (tt_localtime_r(ts, tm) == 0) return;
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
    tt_clock_today(&item->start_year, &item->start_month, &item->start_day);
    item->end_year = item->start_year;
    item->end_month = item->start_month;
    item->end_day = item->start_day;
    tt_clock_now(&hour, &minute);
    minute = (uint8_t)(minute + 1u);
    if (minute >= 60u) {
        minute = (uint8_t)(minute - 60u);
        hour = (uint8_t)((hour + 1u) % 24u);
    }
    item->start_hour = hour;
    item->start_min = minute;
    item->end_hour = (uint8_t)((hour + 1u) % 24u);
    item->end_min = minute;
    item->repeat_type = TT_RPT_NEVER;
    item->repeat_freq = TT_FREQ_DAY;
    item->repeat_interval = 1u;
    item->remind_enabled = 1u;
    item->remind_min = 10u;
    item->alarm = 0u;
    item->countdown = 0u;
}
