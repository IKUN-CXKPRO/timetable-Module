/*
 * calendar_store.c — 用内嵌 UnQLite 读写系统日历库
 *
 * 数据布局（真实样本反推，见 documentation/research/schedule-abi-3.101.043.md）：
 *   key = "c_data"
 *   value = repeated { 1: item }
 *   item  = { 1 title, 2 ?, 3 ?, 4 start, 5 end, 6 ?, 7 ?, 8 ?, 9 ? }
 *
 * 策略：读出全部 → 反序列化 → 追加 → 重新序列化 → 写回。
 * 未定语义的字段按原值透传；新增条目只填空串/0，不做猜测。
 */
#include <stdint.h>

#include "firmware.h"
#include "schedule_store.h"
#include "unqlite.h"
#include "calendar_store.h"
#include "notification.h"

#define CAL_DB_PATH TT_CAL_DB_PATH
#define CAL_KEY "c_data"
#define CAL_BUF_SIZE 8192
#define CAL_MAX_ITEMS_IN_DB 64

/* UnQLite 的 OPEN_CREATE 只建文件、不建目录。
 * 这台设备若从没同步过日程，/data/app/calendar 根本不存在，open 会直接失败，
 * 文件自然永远不会出现。所以开库前先补两级目录（已存在时 mkdir 返回 -1，忽略）。
 * 与 Chaos 用的是同一个 NuttX mkdir（0x0C1D05E9）。 */
static void ensure_cal_dir(void)
{
    typedef int (*mkdir_fn)(const char *, uint32_t);
    const mkdir_fn mk = (mkdir_fn)(uintptr_t)FW_MKDIR;
    if (mk == 0) return;
    (void)mk("/data", 0755u);
    (void)mk("/data/app", 0755u);
    (void)mk("/data/app/calendar", 0755u);
}

int cal_file_size(void)
{
    typedef int (*open_fn)(const char *, int, ...);
    typedef int64_t (*lseek_fn)(int, int64_t, int);
    typedef int (*close_fn)(int);
    int fd;
    int64_t size;

    /* NuttX O_RDONLY = 1 */
    fd = ((open_fn)(uintptr_t)FW_OPEN)(CAL_DB_PATH, 1);
    if (fd < 0) return -1;
    size = ((lseek_fn)(uintptr_t)FW_LSEEK)(fd, 0, 2);
    (void)((close_fn)(uintptr_t)FW_CLOSE)(fd);
    return (size > 0) ? (int)size : 0;
}

static uint8_t s_buf[CAL_BUF_SIZE];
static cal_item s_items[CAL_MAX_ITEMS_IN_DB];

static uint32_t str_len(const char *s)
{
    uint32_t n = 0;
    while (s[n] != '\0') n++;
    return n;
}

static void str_copy(char *dst, uint32_t cap, const char *src)
{
    uint32_t i = 0;
    while (i + 1 < cap && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

/* Howard Hinnant 的 days_from_civil */
static int32_t days_from_civil(int32_t y, int32_t m, int32_t d)
{
    int32_t era, yoe, doy, doe;
    y -= (m <= 2) ? 1 : 0;
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = y - era * 400;
    doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

uint32_t cal_at(uint32_t year, uint32_t month, uint32_t day,
                uint32_t hour, uint32_t minute)
{
    typedef int (*clock_gettime_fn)(uint32_t, void *);
    typedef int32_t *(*localtime_r_fn)(const void *, int32_t *);
    struct {
        int64_t sec;
        int32_t nsec;
    } ts;
    int32_t tm[11];
    uint32_t i;
    uint32_t now;
    uint32_t day0;
    int32_t delta;

    ts.sec = 0;
    ts.nsec = 0;
    for (i = 0; i < 11u; i++) tm[i] = 0;
    if (((clock_gettime_fn)(uintptr_t)FW_CLOCK_GETTIME)(0u, &ts) != 0) return 0;
    now = (uint32_t)ts.sec;
    if (tt_localtime_r(&ts, tm) == 0) return now;

    /* tm[0]=sec tm[1]=min tm[2]=hour tm[3]=mday tm[4]=mon(0 基) tm[5]=year(1900 基) */
    day0 = now - (uint32_t)(tm[2] * 3600 + tm[1] * 60 + tm[0]);
    delta = days_from_civil((int32_t)year, (int32_t)month, (int32_t)day)
          - days_from_civil(tm[5] + 1900, tm[4] + 1, tm[3]);
    return (uint32_t)((int64_t)day0 + (int64_t)delta * 86400
                      + (int64_t)hour * 3600 + (int64_t)minute * 60);
}

uint32_t cal_today_at(uint32_t hour, uint32_t minute)
{
    typedef int (*clock_gettime_fn)(uint32_t, void *);
    typedef int32_t *(*localtime_r_fn)(const void *, int32_t *);
    struct {
        int64_t sec;
        int32_t nsec;
    } ts;
    int32_t tm[11];
    uint32_t i;
    uint32_t now;
    uint32_t day0;

    ts.sec = 0;
    ts.nsec = 0;
    for (i = 0; i < 11u; i++) tm[i] = 0;
    if (((clock_gettime_fn)(uintptr_t)FW_CLOCK_GETTIME)(0u, &ts) != 0) return 0;
    now = (uint32_t)ts.sec;
    if (tt_localtime_r(&ts, tm) == 0) return now;
    /* tm[0]=sec tm[1]=min tm[2]=hour */
    day0 = now - (uint32_t)(tm[2] * 3600 + tm[1] * 60 + tm[0]);
    return day0 + hour * 3600u + minute * 60u;
}

/* ---------------- protobuf 读 ---------------- */

typedef struct {
    const uint8_t *p;
    uint32_t len;
    uint32_t pos;
    int ok;
} pb_reader;

static uint32_t pb_varint(pb_reader *r)
{
    uint32_t v = 0;
    int shift = 0;
    while (r->pos < r->len && shift < 32) {
        uint8_t b = r->p[r->pos++];
        v |= (uint32_t)(b & 0x7F) << shift;
        if ((b & 0x80) == 0) return v;
        shift += 7;
    }
    r->ok = 0;
    return 0;
}

/* 读 length-delimited，返回起始指针与长度 */
static const uint8_t *pb_bytes(pb_reader *r, uint32_t *out_len)
{
    uint32_t n = pb_varint(r);
    const uint8_t *at;
    if (!r->ok || r->pos + n > r->len) {
        r->ok = 0;
        *out_len = 0;
        return 0;
    }
    at = r->p + r->pos;
    r->pos += n;
    *out_len = n;
    return at;
}

static void pb_read_str(pb_reader *r, char *dst, uint32_t cap)
{
    uint32_t n = 0;
    const uint8_t *at = pb_bytes(r, &n);
    uint32_t i;
    if (at == 0) {
        dst[0] = '\0';
        return;
    }
    if (n >= cap) n = cap - 1;
    for (i = 0; i < n; i++) {
        if (at[i] == 0) break;
        dst[i] = (char)at[i];
    }
    dst[i] = '\0';
}

static void parse_options(pb_reader *r,tt_course_settings *out)
{
    while(r->ok && r->pos<r->len){
        uint32_t key=pb_varint(r);if((key&7)!=0){r->ok=0;return;}
        uint32_t value=pb_varint(r);
        switch(key>>3){
        case 1:out->reminder_on=value!=0;break;
        case 2:if(value<=TT_REMINDER_MAX_MINUTES && out->count<TT_REMINDER_LIMIT){
            int duplicate=0;for(unsigned i=0;i<out->count;i++)if(out->times[i]==value)duplicate=1;
            if(!duplicate)out->times[out->count++]=(uint16_t)value;
        }break;
        case 3:out->alarm_on=value!=0;break;
        case 4:out->countdown_on=value!=0;break;
        default:break;
        }
    }
}

static void parse_item(pb_reader *r, cal_item *it)
{
    it->title[0] = '\0';
    it->field2[0] = '\0';
    it->field3[0] = '\0';
    it->field9[0] = '\0';
    it->start = 0;
    it->end = 0;
    it->field6 = 0;
    it->field7 = 0;
    it->field8 = 0;
    it->has_field8 = 0;
    it->has_options = 0;
    for(unsigned i=0;i<sizeof(it->options);i++)((uint8_t *)&it->options)[i]=0;

    while (r->ok && r->pos < r->len) {
        uint32_t key = pb_varint(r);
        uint32_t field = key >> 3;
        uint32_t wire = key & 7;
        if (!r->ok) return;
        if (wire == 0) {
            uint32_t v = pb_varint(r);
            if (field == 4) it->start = v;
            else if (field == 5) it->end = v;
            else if (field == 6) it->field6 = v;
            else if (field == 7) it->field7 = v;
            else if (field == 8) { it->field8 = v; it->has_field8 = 1; }
        } else if (wire == 2) {
            if (field == 1) pb_read_str(r, it->title, CAL_TITLE_MAX);
            else if (field == 2) pb_read_str(r, it->field2, CAL_TEXT_MAX);
            else if (field == 3) pb_read_str(r, it->field3, CAL_TEXT_MAX);
            else if (field == 9) pb_read_str(r, it->field9, CAL_TEXT_MAX);
            else if(field==100){
                uint32_t n;const uint8_t *bytes=pb_bytes(r,&n);
                if(bytes){pb_reader extra={bytes,n,0,1};parse_options(&extra,&it->options);if(!extra.ok){r->ok=0;return;}it->has_options=1;}
            }
            else {
                uint32_t skip = 0;
                (void)pb_bytes(r, &skip);
            }
        } else if (wire == 5) {
            if (r->pos + 4 > r->len) { r->ok = 0; return; }
            r->pos += 4;
        } else if (wire == 1) {
            if (r->pos + 8 > r->len) { r->ok = 0; return; }
            r->pos += 8;
        } else {
            r->ok = 0;
            return;
        }
    }
}

static int parse_all(const uint8_t *buf, uint32_t len, cal_item *out, int max)
{
    pb_reader top;
    int count = 0;

    top.p = buf;
    top.len = len;
    top.pos = 0;
    top.ok = 1;

    while (top.ok && top.pos < top.len) {
        uint32_t key = pb_varint(&top);
        uint32_t field = key >> 3;
        uint32_t wire = key & 7;
        if (!top.ok) break;
        if (field == 1 && wire == 2) {
            uint32_t n = 0;
            const uint8_t *at = pb_bytes(&top, &n);
            if (!top.ok) break;
            if (count < max) {
                pb_reader sub;
                sub.p = at;
                sub.len = n;
                sub.pos = 0;
                sub.ok = 1;
                parse_item(&sub, &out[count]);
                count++;
            }
        } else if (wire == 0) {
            (void)pb_varint(&top);
        } else if (wire == 2) {
            uint32_t skip = 0;
            (void)pb_bytes(&top, &skip);
        } else {
            break;
        }
    }
    return count;
}

/* ---------------- protobuf 写 ---------------- */

typedef struct {
    uint8_t *p;
    uint32_t cap;
    uint32_t len;
    int overflow;
} pb_writer;

static void w_varint(pb_writer *w, uint32_t v)
{
    do {
        uint8_t b = (uint8_t)(v & 0x7F);
        v >>= 7;
        if (v) b |= 0x80;
        if (w->len < w->cap) w->p[w->len] = b;
        else w->overflow = 1;
        w->len++;
    } while (v);
}

static void w_key(pb_writer *w, uint32_t field, uint32_t wire)
{
    w_varint(w, (field << 3) | wire);
}

static void w_str(pb_writer *w, uint32_t field, const char *s)
{
    uint32_t n = str_len(s);
    w_key(w, field, 2);
    w_varint(w, n);
    if (w->len + n <= w->cap) {
        uint32_t i;
        for (i = 0; i < n; i++) w->p[w->len + i] = (uint8_t)s[i];
    } else {
        w->overflow = 1;
    }
    w->len += n;
}

static void w_uint(pb_writer *w, uint32_t field, uint32_t v)
{
    w_key(w, field, 0);
    w_varint(w, v);
}

/* 序列化单条 item 到 tmp，再作为 field 1 写入 w */
static void write_item(pb_writer *w, const cal_item *it)
{
    uint8_t tmp[256];
    pb_writer sub;

    sub.p = tmp;
    sub.cap = sizeof tmp;
    sub.len = 0;
    sub.overflow = 0;

    w_str(&sub, 1, it->title);
    w_str(&sub, 2, it->field2);
    w_str(&sub, 3, it->field3);
    w_uint(&sub, 4, it->start);
    w_uint(&sub, 5, it->end);
    w_uint(&sub, 6, it->field6);
    w_uint(&sub, 7, it->field7);
    if (it->has_field8 || it->field8 != 0) w_uint(&sub, 8, it->field8);
    w_str(&sub, 9, it->field9);

    if(it->has_options){
        uint8_t buffer[64];pb_writer extra={buffer,sizeof(buffer),0,0};
        if(it->options.count>TT_REMINDER_LIMIT){w->overflow=1;return;}
        w_uint(&extra,1,it->options.reminder_on);
        for(unsigned i=0;i<it->options.count;i++)w_uint(&extra,2,it->options.times[i]);
        w_uint(&extra,3,it->options.alarm_on);w_uint(&extra,4,it->options.countdown_on);
        w_key(&sub,100,2);w_varint(&sub,extra.len);
        if(extra.overflow || sub.len+extra.len>sub.cap)sub.overflow=1;
        else{for(unsigned i=0;i<extra.len;i++)sub.p[sub.len++]=extra.p[i];}
    }
    if (sub.overflow) {w->overflow=1;return;}

    w_key(w, 1, 2);
    w_varint(w, sub.len);
    if (w->len + sub.len <= w->cap) {
        uint32_t i;
        for (i = 0; i < sub.len; i++) w->p[w->len + i] = tmp[i];
    } else {
        w->overflow = 1;
    }
    w->len += sub.len;
}

/* ---------------- 对外接口 ---------------- */

static int load_db(unqlite *db, int *count)
{
    unqlite_int64 size = 0;
    int rc;

    /* 先取长度，超过缓冲就放弃（避免把大库读崩） */
    rc = unqlite_kv_fetch(db, CAL_KEY, -1, 0, &size);
    if (rc == UNQLITE_NOTFOUND) {
        *count = 0;
        return 0;
    }
    if (rc != UNQLITE_OK) return -1;
    if (size == 0) {
        *count = 0;
        return 0;
    }
    if (size < 0 || size > (unqlite_int64)CAL_BUF_SIZE) return -1;

    rc = unqlite_kv_fetch(db, CAL_KEY, -1, s_buf, &size);
    if (rc != UNQLITE_OK) return -1;

    *count = parse_all(s_buf, (uint32_t)size, s_items, CAL_MAX_ITEMS_IN_DB);
    return 0;
}

static int s_last_error;

int cal_last_error(void)
{
    return s_last_error;
}

int cal_load(cal_item *out, int max)
{
    unqlite *db = 0;
    int count = 0;
    int i;
    int rc;

    ensure_cal_dir();
    if (unqlite_open(&db, CAL_DB_PATH, UNQLITE_OPEN_CREATE) != UNQLITE_OK) {
        s_last_error = -10;   /* cal_load: 打开失败 */
        return -1;
    }
    rc = load_db(db, &count);
    unqlite_close(db);
    if (rc != 0) {
        s_last_error = -11;
        return -1;
    }

    if (count > max) count = max;
    for (i = 0; i < count; i++) out[i] = s_items[i];
    return count;
}

/* Refresh only after commit and close: the stock model must see durable data. */
static int refresh_calendar(int rc, const uint8_t *data, uint32_t len)
{
    if (rc != 0) return rc;
#ifdef FW_CALENDAR_RELOAD_BUFFERED
    extern int tt_platform_calendar_reload(const uint8_t *, uint32_t);
    if (tt_platform_calendar_reload(data, len) != 0) {
        s_last_error = -31; /* DB saved; native model refresh failed. */
        return -5;
    }
#else
    (void)data;
    (void)len;
    if (FW_CALENDAR_RELOAD != 0u)
        ((void (*)(void))(uintptr_t)FW_CALENDAR_RELOAD)();
#endif
    tt_notify_calendar_write_success();
    return 0;
}

static int cal_append_impl(const cal_item *item)
{
    unqlite *db = 0;
    int count = 0;
    int i;
    pb_writer w;
    int rc = -1;

    ensure_cal_dir();
    if (unqlite_open(&db, CAL_DB_PATH, UNQLITE_OPEN_CREATE) != UNQLITE_OK) {
        s_last_error = -20;   /* cal_append: 打开失败 */
        return -1;
    }

    if (load_db(db, &count) != 0) {
        unqlite_close(db);
        s_last_error = -21;
        return -2;
    }
    if (count >= CAL_MAX_ITEMS_IN_DB) {
        unqlite_close(db);
        return -3;
    }

    s_items[count] = *item;
    count++;

    w.p = s_buf;
    w.cap = CAL_BUF_SIZE;
    w.len = 0;
    w.overflow = 0;
    for (i = 0; i < count; i++) write_item(&w, &s_items[i]);

    if (w.overflow) {
        unqlite_close(db);
        return -4;
    }

    if (unqlite_kv_store(db, CAL_KEY, -1, s_buf, (unqlite_int64)w.len) == UNQLITE_OK
        && unqlite_commit(db) == UNQLITE_OK) {
        rc = 0;
        s_last_error = 0;
    } else {
        s_last_error = -30;   /* kv_store / commit 失败 */
    }
    unqlite_close(db);
    return refresh_calendar(rc, s_buf, w.len);
}

static int str_eq(const char *a, const char *b)
{
    uint32_t i = 0;
    while (a[i] != '\0' && a[i] == b[i]) i++;
    return a[i] == b[i];
}

static int cal_replace_impl(const char *old_title, uint32_t old_start, const cal_item *new_item)
{
    unqlite *db = 0;
    int count = 0;
    int i;
    int found = -1;
    pb_writer w;
    int rc = -1;

    ensure_cal_dir();
    if (unqlite_open(&db, CAL_DB_PATH, UNQLITE_OPEN_CREATE) != UNQLITE_OK) {
        s_last_error = -20;
        return -1;
    }
    if (load_db(db, &count) != 0) {
        unqlite_close(db);
        s_last_error = -21;
        return -2;
    }

    for (i = 0; i < count; i++) {
        if (s_items[i].start == old_start && str_eq(s_items[i].title, old_title)) {
            found = i;
            break;
        }
    }

    if (new_item == 0) {
        if (found < 0) {
            unqlite_close(db);
            return 0;
        }
        for (i = found; i + 1 < count; i++) s_items[i] = s_items[i + 1];
        count--;
    } else if (found >= 0) {
        s_items[found] = *new_item;
    } else {
        if (count >= CAL_MAX_ITEMS_IN_DB) {
            unqlite_close(db);
            return -3;
        }
        s_items[count++] = *new_item;
    }

    w.p = s_buf;
    w.cap = CAL_BUF_SIZE;
    w.len = 0;
    w.overflow = 0;
    for (i = 0; i < count; i++) write_item(&w, &s_items[i]);

    if (w.overflow) {
        unqlite_close(db);
        return -4;
    }

    if (unqlite_kv_store(db, CAL_KEY, -1, s_buf, (unqlite_int64)w.len) == UNQLITE_OK
        && unqlite_commit(db) == UNQLITE_OK) {
        rc = 0;
        s_last_error = 0;
    } else {
        s_last_error = -30;
    }
    unqlite_close(db);
    return refresh_calendar(rc, s_buf, w.len);
}

static int cal_sync_batch_impl(const cal_item *items, int count)
{
    unqlite *db = 0;
    pb_writer w;
    int i;
    int rc = -1;

    if (items == 0 || count < 0) return -1;
    if (count > 20) count = 20;

    ensure_cal_dir();
    if (unqlite_open(&db, CAL_DB_PATH, UNQLITE_OPEN_CREATE) != UNQLITE_OK) {
        s_last_error = -20;
        return -1;
    }

    w.p = s_buf;
    w.cap = CAL_BUF_SIZE;
    w.len = 0;
    w.overflow = 0;
    for (i = 0; i < count; i++) write_item(&w, &items[i]);

    if (w.overflow) {
        unqlite_close(db);
        return -4;
    }

    if (unqlite_kv_store(db, CAL_KEY, -1, s_buf, (unqlite_int64)w.len) == UNQLITE_OK
        && unqlite_commit(db) == UNQLITE_OK) {
        rc = 0;
        s_last_error = 0;
    } else {
        s_last_error = -30;
    }
    unqlite_close(db);
    return refresh_calendar(rc, s_buf, w.len);
}

/* Include early open/validation/serialization failures in result notices. */
static int notify_write_failure(int rc)
{
    if (rc == -5) tt_notify_calendar_refresh_failed();
    else if (rc != 0) tt_notify_calendar_write_failed();
    return rc;
}
int cal_append(const cal_item *item)
{
    if (!item) return notify_write_failure(-1);
    return notify_write_failure(cal_append_impl(item));
}
int cal_replace(const char *title, uint32_t start, const cal_item *item)
{
    if (!title) return notify_write_failure(-1);
    return notify_write_failure(cal_replace_impl(title, start, item));
}
int cal_sync_batch(const cal_item *items, int count)
{
    return notify_write_failure(cal_sync_batch_impl(items, count));
}
