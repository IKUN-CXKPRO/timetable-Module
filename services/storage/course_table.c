/*
 * course_table.c — 净室实现的课程表 JSON 解析、内置示例与系统日程同步
 */
#include <stdint.h>
#include "../../platform/abi/mini_inc/stdlib.h"

#include "calendar_store.h"
#include "course_table.h"
#include "firmware.h"
#include "schedule_store.h"
#include "timetable.h"

#define JSON_INITIAL_CAP 8192u

static const char s_builtin_json[] =
"{\n"
"  \"name\": \"2026 秋 · 内置示例\",\n"
"  \"startDate\": \"2026-09-21\",\n"
"  \"totalWeeks\": 18,\n"
"  \"pc\": [4, 4, 0],\n"
"  \"ps\": [\"08:00\", \"14:00\", \"19:00\"],\n"
"  \"dt\": 45,\n"
"  \"breakMinutes\": 10,\n"
"  \"bigBreakMinutes\": 20,\n"
"  \"periodTimes\": [\n"
"    {\"period\": 1, \"start\": \"08:00\", \"end\": \"08:45\"},\n"
"    {\"period\": 2, \"start\": \"08:55\", \"end\": \"09:40\"},\n"
"    {\"period\": 3, \"start\": \"10:00\", \"end\": \"10:45\"},\n"
"    {\"period\": 4, \"start\": \"10:55\", \"end\": \"11:40\"},\n"
"    {\"period\": 5, \"start\": \"14:00\", \"end\": \"14:45\"},\n"
"    {\"period\": 6, \"start\": \"14:55\", \"end\": \"15:40\"},\n"
"    {\"period\": 7, \"start\": \"16:00\", \"end\": \"16:45\"},\n"
"    {\"period\": 8, \"start\": \"16:55\", \"end\": \"17:40\"}\n"
"  ],\n"
"  \"courses\": [\n"
"    {\"name\": \"高等数学\", \"teacher\": \"张建国\", \"room\": \"教学楼101\", \"class\": \"新能源1班\", \"day\": 1, \"from\": 1, \"to\": 2, \"weeks\": [1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18]},\n"
"    {\"name\": \"大学英语\", \"teacher\": \"Emily\", \"room\": \"教学楼205\", \"class\": \"新能源1班\", \"day\": 1, \"from\": 3, \"to\": 4, \"weeks\": [1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18]},\n"
"    {\"name\": \"大学体育\", \"teacher\": \"陈立\", \"room\": \"体育馆\", \"class\": \"新能源1班\", \"day\": 1, \"from\": 5, \"to\": 6, \"weeks\": [1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16]},\n"
"    {\"name\": \"物理化学\", \"teacher\": \"李雅琴\", \"room\": \"教学楼203\", \"class\": \"新能源1班\", \"day\": 2, \"from\": 1, \"to\": 2, \"weeks\": [1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18]},\n"
"    {\"name\": \"材料力学\", \"teacher\": \"王海涛\", \"room\": \"教学楼108\", \"class\": \"新能源1班\", \"day\": 2, \"from\": 3, \"to\": 4, \"weeks\": [1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18]},\n"
"    {\"name\": \"工程制图\", \"teacher\": \"赵敏\", \"room\": \"实验楼204\", \"class\": \"新能源1班\", \"day\": 2, \"from\": 5, \"to\": 6, \"weeks\": [1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18]},\n"
"    {\"name\": \"大学英语\", \"teacher\": \"Emily\", \"room\": \"教学楼205\", \"class\": \"新能源1班\", \"day\": 3, \"from\": 1, \"to\": 2, \"weeks\": [1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18]},\n"
"    {\"name\": \"新能源材料\", \"teacher\": \"孙博\", \"room\": \"教学楼302\", \"class\": \"新能源1班\", \"day\": 3, \"from\": 3, \"to\": 4, \"weeks\": [1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18]},\n"
"    {\"name\": \"高等数学\", \"teacher\": \"张建国\", \"room\": \"教学楼101\", \"class\": \"新能源1班\", \"day\": 3, \"from\": 5, \"to\": 6, \"weeks\": [1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18]},\n"
"    {\"name\": \"高等数学\", \"teacher\": \"张建国\", \"room\": \"教学楼101\", \"class\": \"新能源1班\", \"day\": 4, \"from\": 1, \"to\": 2, \"weeks\": [1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18]},\n"
"    {\"name\": \"物理化学\", \"teacher\": \"李雅琴\", \"room\": \"教学楼203\", \"class\": \"新能源1班\", \"day\": 4, \"from\": 3, \"to\": 4, \"weeks\": [1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18]},\n"
"    {\"name\": \"新能源材料\", \"teacher\": \"孙博\", \"room\": \"教学楼302\", \"class\": \"新能源1班\", \"day\": 4, \"from\": 5, \"to\": 6, \"weeks\": [1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18]},\n"
"    {\"name\": \"材料力学\", \"teacher\": \"王海涛\", \"room\": \"教学楼108\", \"class\": \"新能源1班\", \"day\": 5, \"from\": 1, \"to\": 2, \"weeks\": [1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18]},\n"
"    {\"name\": \"思想道德与法治\", \"teacher\": \"周敏\", \"room\": \"教学楼401\", \"class\": \"新能源1班\", \"day\": 5, \"from\": 3, \"to\": 4, \"weeks\": [3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18]}\n"
"  ]\n"
"}\n";

/* The course file is parsed after the transfer is committed.  Grow these
 * buffers with the file instead of imposing the old 8191-byte parser limit. */
static char *s_json_buf;
static uint32_t s_json_cap;
static char *s_settings_json;
static uint32_t s_settings_cap;

static int json_reserve(char **buffer, uint32_t *capacity, uint32_t needed)
{
    uint32_t next;
    char *grown;
    if (needed <= *capacity) return 1;
    next = *capacity ? *capacity : JSON_INITIAL_CAP;
    while (next < needed) {
        if (next > 0x7FFFFFFFu) return 0;
        next *= 2u;
    }
    grown = (char *)realloc(*buffer, next);
    if (!grown) return 0;
    *buffer = grown;
    *capacity = next;
    return 1;
}

static void zero_mem(void *p, uint32_t n)
{
    uint8_t *b = (uint8_t *)p;
    uint32_t i;
    for (i = 0; i < n; i++) b[i] = 0;
}

static uint32_t c_strlen(const char *s)
{
    uint32_t n = 0;
    while (s[n] != '\0') n++;
    return n;
}

static int str_eq(const char *a, const char *b)
{
    uint32_t i = 0;
    while (a[i] != '\0' && a[i] == b[i]) i++;
    return a[i] == b[i];
}

static void c_strcpy(char *dst, uint32_t cap, const char *src)
{
    uint32_t i = 0;
    while (i + 1u < cap && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

/* ---- 极简 JSON 扫描器 ---- */

typedef struct {
    const char *p;
    uint32_t len;
    uint32_t pos;
} j_cur;

static void j_ws(j_cur *c)
{
    while (c->pos < c->len) {
        char ch = c->p[c->pos];
        if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') c->pos++;
        else break;
    }
}

static int j_peek(j_cur *c)
{
    j_ws(c);
    return (c->pos < c->len) ? (int)(uint8_t)c->p[c->pos] : -1;
}

static int j_expect(j_cur *c, char ch)
{
    if (j_peek(c) != (int)(uint8_t)ch) return 0;
    c->pos++;
    return 1;
}

static int j_str(j_cur *c, char *out, uint32_t cap)
{
    uint32_t n = 0;
    if (!j_expect(c, '"')) return 0;
    while (c->pos < c->len) {
        char ch = c->p[c->pos++];
        if (ch == '"') {
            if (out && cap > 0u) out[n] = '\0';
            return 1;
        }
        if (ch == '\\' && c->pos < c->len) {
            ch = c->p[c->pos++];
            if (ch == 'n') ch = '\n';
            else if (ch == 't') ch = '\t';
        }
        if (out && n + 1u < cap) out[n++] = ch;
    }
    if (out && cap > 0u) out[n] = '\0';
    return 0;
}

static int j_int(j_cur *c, int32_t *out)
{
    int neg = 0;
    int32_t v = 0;
    int any = 0;
    j_ws(c);
    if (c->pos < c->len && c->p[c->pos] == '-') { neg = 1; c->pos++; }
    while (c->pos < c->len && c->p[c->pos] >= '0' && c->p[c->pos] <= '9') {
        v = v * 10 + (c->p[c->pos] - '0');
        any = 1;
        c->pos++;
    }
    if (!any) return 0;
    if (out) *out = neg ? -v : v;
    return 1;
}

static void j_skip(j_cur *c)
{
    int ch = j_peek(c);
    if (ch == '"') {
        (void)j_str(c, 0, 0u);
    } else if (ch == '{') {
        c->pos++;
        while (c->pos < c->len && j_peek(c) != '}') {
            if (j_peek(c) == ',') { c->pos++; continue; }
            (void)j_str(c, 0, 0u);
            (void)j_expect(c, ':');
            j_skip(c);
        }
        (void)j_expect(c, '}');
    } else if (ch == '[') {
        c->pos++;
        while (c->pos < c->len && j_peek(c) != ']') {
            if (j_peek(c) == ',') { c->pos++; continue; }
            j_skip(c);
        }
        (void)j_expect(c, ']');
    } else {
        while (c->pos < c->len) {
            char x = c->p[c->pos];
            if (x == ',' || x == '}' || x == ']' || x == ' ' || x == '\n' || x == '\r' || x == '\t') break;
            c->pos++;
        }
    }
}

static void parse_date_str(const char *s, uint16_t *y, uint8_t *m, uint8_t *d)
{
    int32_t v[3] = { 2026, 9, 21 };
    int idx = 0;
    int32_t cur = 0;
    while (*s != '\0' && idx < 3) {
        if (*s >= '0' && *s <= '9') {
            cur = cur * 10 + (*s - '0');
        } else {
            v[idx++] = cur;
            cur = 0;
        }
        s++;
    }
    if (idx < 3) v[idx] = cur;
    *y = (uint16_t)v[0];
    *m = (uint8_t)v[1];
    *d = (uint8_t)v[2];
}

static void parse_hm_str(const char *s, uint8_t *h, uint8_t *m)
{
    int32_t v[2] = { 8, 0 };
    int idx = 0;
    int32_t cur = 0;
    while (*s != '\0' && idx < 2) {
        if (*s >= '0' && *s <= '9') cur = cur * 10 + (*s - '0');
        else { v[idx++] = cur; cur = 0; }
        s++;
    }
    if (idx < 2) v[idx] = cur;
    *h = (uint8_t)v[0];
    *m = (uint8_t)v[1];
}

static void parse_periods(j_cur *c, tt_course_table *tbl)
{
    if (!j_expect(c, '[')) { j_skip(c); return; }
    while (c->pos < c->len && j_peek(c) != ']') {
        if (j_peek(c) == ',') { c->pos++; continue; }
        if (!j_expect(c, '{')) { j_skip(c); continue; }
        tt_period_time pt;
        zero_mem(&pt, sizeof(pt));
        while (c->pos < c->len && j_peek(c) != '}') {
            char key[24];
            if (j_peek(c) == ',') { c->pos++; continue; }
            if (!j_str(c, key, sizeof(key))) break;
            (void)j_expect(c, ':');
            if (str_eq(key, "period")) {
                int32_t v = 0;
                if (j_int(c, &v)) pt.period = (uint8_t)v;
            } else if (str_eq(key, "start")) {
                char buf[12];
                if (j_str(c, buf, sizeof(buf))) parse_hm_str(buf, &pt.start_hour, &pt.start_min);
            } else if (str_eq(key, "end")) {
                char buf[12];
                if (j_str(c, buf, sizeof(buf))) parse_hm_str(buf, &pt.end_hour, &pt.end_min);
            } else {
                j_skip(c);
            }
        }
        (void)j_expect(c, '}');
        if (pt.period > 0u && tbl->period_count < TT_MAX_PERIODS) {
            tbl->periods[tbl->period_count++] = pt;
        }
    }
    (void)j_expect(c, ']');
}

static void parse_courses(j_cur *c, tt_course_table *tbl)
{
    if (!j_expect(c, '[')) { j_skip(c); return; }
    while (c->pos < c->len && j_peek(c) != ']') {
        if (j_peek(c) == ',') { c->pos++; continue; }
        if (!j_expect(c, '{')) { j_skip(c); continue; }
        tt_course cr;
        zero_mem(&cr, sizeof(cr));
        while (c->pos < c->len && j_peek(c) != '}') {
            char key[24];
            if (j_peek(c) == ',') { c->pos++; continue; }
            if (!j_str(c, key, sizeof(key))) break;
            (void)j_expect(c, ':');
            if (str_eq(key, "name")) {
                (void)j_str(c, cr.name, sizeof(cr.name));
            } else if (str_eq(key, "teacher")) {
                (void)j_str(c, cr.teacher, sizeof(cr.teacher));
            } else if (str_eq(key, "room")) {
                (void)j_str(c, cr.room, sizeof(cr.room));
            } else if (str_eq(key, "class")) {
                (void)j_str(c, cr.class_name, sizeof(cr.class_name));
            } else if (str_eq(key, "day")) {
                int32_t v = 1;
                if (j_int(c, &v)) cr.day = (uint8_t)v;
            } else if (str_eq(key, "from")) {
                int32_t v = 1;
                if (j_int(c, &v)) cr.from = (uint8_t)v;
            } else if (str_eq(key, "to")) {
                int32_t v = 1;
                if (j_int(c, &v)) cr.to = (uint8_t)v;
            } else if (str_eq(key, "weeks")) {
                if (j_expect(c, '[')) {
                    while (c->pos < c->len && j_peek(c) != ']') {
                        int32_t w = 0;
                        if (j_peek(c) == ',') { c->pos++; continue; }
                        if (j_int(c, &w)) {
                            if (w >= 1 && w <= 32) cr.weeks_mask |= (UINT32_C(1) << (w - 1));
                        } else {
                            j_skip(c);
                        }
                    }
                    (void)j_expect(c, ']');
                } else {
                    j_skip(c);
                }
            } else {
                j_skip(c);
            }
        }
        (void)j_expect(c, '}');
        if (cr.name[0] != '\0' && tbl->course_count < TT_MAX_COURSES) {
            tbl->courses[tbl->course_count++] = cr;
        }
    }
    (void)j_expect(c, ']');
}

const uint16_t tt_reminder_presets[TT_REMINDER_PRESET_COUNT] = {0,5,10,15,30,60,1440,2880,10080};
void tt_course_settings_default(tt_course_settings *p)
{
    zero_mem(p,sizeof(*p));p->reminder_on=1;p->count=1;p->times[0]=10;
}
int tt_course_settings_toggle(tt_course_settings *p,uint16_t minutes)
{
    if(minutes>TT_REMINDER_MAX_MINUTES)return -1;
    unsigned i=0;while(i<p->count && p->times[i]<minutes)i++;
    if(i<p->count && p->times[i]==minutes){
        for(unsigned j=i+1;j<p->count;j++)p->times[j-1]=p->times[j];p->count--;return 0;
    }
    if(p->count>=TT_REMINDER_LIMIT)return -1;
    for(unsigned j=p->count;j>i;j--)p->times[j]=p->times[j-1];
    p->times[i]=minutes;p->count++;return 0;
}
static int j_bool(j_cur *c,uint8_t *out)
{
    j_ws(c);
    if(c->pos+4<=c->len && c->p[c->pos]=='t' && c->p[c->pos+1]=='r' && c->p[c->pos+2]=='u' && c->p[c->pos+3]=='e'){*out=1;c->pos+=4;return 1;}
    if(c->pos+5<=c->len && c->p[c->pos]=='f' && c->p[c->pos+1]=='a' && c->p[c->pos+2]=='l' && c->p[c->pos+3]=='s' && c->p[c->pos+4]=='e'){*out=0;c->pos+=5;return 1;}
    j_skip(c);return 0;
}
static void parse_settings(j_cur *c,tt_course_settings *p)
{
    uint16_t legacy=10;int has_times=0;
    if(!j_expect(c,'{')){j_skip(c);return;}
    while(c->pos<c->len && j_peek(c)!='}'){
        char key[24];if(j_peek(c)==','){c->pos++;continue;}
        if(!j_str(c,key,sizeof(key)) || !j_expect(c,':'))break;
        if(str_eq(key,"reminderOn"))j_bool(c,&p->reminder_on);
        else if(str_eq(key,"alarmOn"))j_bool(c,&p->alarm_on);
        else if(str_eq(key,"countdownOn"))j_bool(c,&p->countdown_on);
        else if(str_eq(key,"reminderMinutes")){
            int32_t n;if(j_int(c,&n)){if(n>=0 && (uint32_t)n<=TT_REMINDER_MAX_MINUTES)legacy=(uint16_t)n;}else j_skip(c);
        }else if(str_eq(key,"reminderTimes") && j_peek(c)=='['){
            c->pos++;has_times=1;p->count=0;
            while(c->pos<c->len && j_peek(c)!=']'){
                int32_t n;if(j_peek(c)==','){c->pos++;continue;}
                if(j_int(c,&n)){
                    int exists=0;for(unsigned i=0;i<p->count;i++)if(p->times[i]==n)exists=1;
                    if(n>=0 && (uint32_t)n<=TT_REMINDER_MAX_MINUTES && !exists)(void)tt_course_settings_toggle(p,(uint16_t)n);
                }else j_skip(c);
            }(void)j_expect(c,']');
        }else j_skip(c);
    }(void)j_expect(c,'}');
    if(!has_times){p->count=1;p->times[0]=legacy;}
}

static void parse_json(const char *json, uint32_t len, tt_course_table *tbl)
{
    j_cur c;
    zero_mem(tbl, sizeof(*tbl));
    tt_course_settings_default(&tbl->settings);
    c.p = json;
    c.len = len;
    c.pos = 0u;
    if (!j_expect(&c, '{')) return;
    while (c.pos < c.len && j_peek(&c) != '}') {
        char key[24];
        if (j_peek(&c) == ',') { c.pos++; continue; }
        if (!j_str(&c, key, sizeof(key))) break;
        (void)j_expect(&c, ':');
        if (str_eq(key, "name")) {
            (void)j_str(&c, tbl->name, sizeof(tbl->name));
        } else if (str_eq(key, "startDate")) {
            char buf[16];
            if (j_str(&c, buf, sizeof(buf))) {
                parse_date_str(buf, &tbl->start_year, &tbl->start_month, &tbl->start_day);
            }
        } else if (str_eq(key, "totalWeeks")) {
            int32_t v = 18;
            if (j_int(&c, &v)) tbl->total_weeks = (uint8_t)v;
        } else if (str_eq(key, "periodTimes")) {
            parse_periods(&c, tbl);
        } else if (str_eq(key, "settings")) {
            parse_settings(&c, &tbl->settings);
        } else if (str_eq(key, "courses")) {
            parse_courses(&c, tbl);
        } else {
            j_skip(&c);
        }
    }
}

/* ---- 文件读写 ---- */

static void ensure_dir(void)
{
    typedef int (*mkdir_fn)(const char *, uint32_t);
    const mkdir_fn mk = (mkdir_fn)(uintptr_t)FW_MKDIR;
    if (mk == 0) return;
    (void)mk("/data", 0755u);
    (void)mk(TT_DATA_DIR, 0755u);
}

int tt_course_table_load(tt_course_table *out)
{
    typedef int (*open_fn)(const char *, int, ...);
    typedef int (*read_fn)(int, void *, uint32_t);
    typedef int (*write_fn)(int, const void *, uint32_t);
    typedef int (*close_fn)(int);
    open_fn open_f = (open_fn)(uintptr_t)FW_OPEN;
    read_fn read_f = (read_fn)(uintptr_t)FW_READ;
    write_fn write_f = (write_fn)(uintptr_t)FW_WRITE;
    close_fn close_f = (close_fn)(uintptr_t)FW_CLOSE;
    int fd;
    uint32_t total = 0;
    int failed = 0;

    if (out == 0) return -1;
    fd = open_f(TT_COURSE_JSON_PATH, 1); /* NuttX O_RDONLY = 1 */
    if (fd >= 0) {
        while (1) {
            uint32_t available;
            if (!json_reserve(&s_json_buf, &s_json_cap, total + 2u)) {
                failed = 1;
                break;
            }
            available = s_json_cap - 1u - total;
            int got = read_f(fd, s_json_buf + total, available);
            if (got < 0) {
                failed = 1;
                break;
            }
            if (got == 0) break;
            total += (uint32_t)got;
        }
        (void)close_f(fd);
        if (failed) return -1;
        s_json_buf[total] = '\0';
    }

    if (total == 0u) {
        uint32_t blen = c_strlen(s_builtin_json);
        ensure_dir();
        fd = open_f(TT_COURSE_JSON_PATH, 2 | 4 | 0x20, 0666); /* O_WRONLY|O_CREAT|O_TRUNC */
        if (fd >= 0) {
            (void)write_f(fd, s_builtin_json, blen);
            (void)close_f(fd);
        }
        if (!json_reserve(&s_json_buf, &s_json_cap, blen + 1u)) return -1;
        c_strcpy(s_json_buf, s_json_cap, s_builtin_json);
        parse_json(s_json_buf, blen, out);
        return 0;
    }

    parse_json(s_json_buf, total, out);
    return 0;
}

/* Merge only managed settings, preserving the course JSON and other plugin
 * settings verbatim. Publish with fsync+rename so a failed save keeps the old file. */
typedef struct {uint32_t at;int full;} settings_writer;
static void settings_bytes(settings_writer *w,const char *p,uint32_t n)
{
    if (n > 0xFFFFFFFFu - w->at - 1u ||
        !json_reserve(&s_settings_json, &s_settings_cap, w->at + n + 1u)) {
        w->full=1;
        return;
    }
    for(uint32_t i=0;i<n;i++)s_settings_json[w->at++]=p[i];
}
static void settings_text(settings_writer *w,const char *s){settings_bytes(w,s,c_strlen(s));}
static void settings_number(settings_writer *w,uint32_t n)
{
    char b[10];unsigned len=0;do{b[len++]=(char)('0'+n%10);n/=10;}while(n);
    while(len)settings_bytes(w,&b[--len],1);
}
static int managed_setting(const char *key)
{
    return str_eq(key,"reminderOn") || str_eq(key,"reminderMinutes") || str_eq(key,"reminderTimes") || str_eq(key,"alarmOn") || str_eq(key,"countdownOn");
}
int tt_course_settings_save(const tt_course_settings *p)
{
    const char *temp=TT_COURSE_JSON_PATH ".settings.part";
    uint32_t start=0,end=0,close=0;int any_root=0;
    if(!p || p->count>TT_REMINDER_LIMIT)return -1;
    for(unsigned i=0;i<p->count;i++)if(p->times[i]>TT_REMINDER_MAX_MINUTES || (i && p->times[i]<=p->times[i-1]))return -1;
    int source=((int (*)(const char *,int,...))(uintptr_t)FW_OPEN)(TT_COURSE_JSON_PATH,1);
    if(source<0)return -1;
    uint32_t length=0;int failed=0;
    while(1){
        uint32_t available;
        if(!json_reserve(&s_json_buf,&s_json_cap,length+2u)){failed=1;break;}
        available=s_json_cap-1u-length;
        int got=((int (*)(int,void *,uint32_t))(uintptr_t)FW_READ)(source,s_json_buf+length,available);
        if(got<0){failed=1;break;}if(!got)break;length+=(uint32_t)got;
    }
    if(((int (*)(int))(uintptr_t)FW_CLOSE)(source))failed=1;
    if(failed || !length)return -1;s_json_buf[length]=0;
    j_cur c={s_json_buf,length,0};
    if(!j_expect(&c,'{'))return -1;
    while(c.pos<c.len && j_peek(&c)!='}'){
        char key[24];if(j_peek(&c)==','){c.pos++;continue;}
        if(!j_str(&c,key,sizeof(key)) || !j_expect(&c,':'))return -1;
        any_root=1;j_ws(&c);uint32_t a=c.pos;j_skip(&c);
        if(str_eq(key,"settings")){start=a;end=c.pos;}
    }
    close=c.pos;if(!j_expect(&c,'}'))return -1;
    settings_writer w={0,0};
    settings_bytes(&w,s_json_buf,start?start:close);
    if(!start)settings_text(&w,any_root?",\"settings\":":"\"settings\":");
    settings_text(&w,"{");
    if(start && s_json_buf[start]=='{'){
        j_cur old={s_json_buf,end,start+1};
        while(old.pos<old.len && j_peek(&old)!='}'){
            char key[24];if(j_peek(&old)==','){old.pos++;continue;}
            uint32_t a=old.pos;
            if(!j_str(&old,key,sizeof(key)) || !j_expect(&old,':'))return -1;
            j_skip(&old);
            if(!managed_setting(key)){settings_bytes(&w,s_json_buf+a,old.pos-a);settings_text(&w,",");}
        }
    }
    settings_text(&w,"\"reminderOn\":");settings_text(&w,p->reminder_on?"true":"false");
    settings_text(&w,",\"reminderMinutes\":");settings_number(&w,p->count?p->times[0]:0);
    settings_text(&w,",\"reminderTimes\":[");
    for(unsigned i=0;i<p->count;i++){if(i)settings_text(&w,",");settings_number(&w,p->times[i]);}
    settings_text(&w,"],\"alarmOn\":");settings_text(&w,p->alarm_on?"true":"false");
    settings_text(&w,",\"countdownOn\":");settings_text(&w,p->countdown_on?"true":"false");
    settings_text(&w,"}");settings_bytes(&w,s_json_buf+(start?end:close),c.len-(start?end:close));
    if(w.full)return -28;
    int fd=((int (*)(const char *,int,...))(uintptr_t)FW_OPEN)(temp,2|4|32,0666);
    if(fd<0)return -1;
    uint32_t at=0;int rc=0;
    while(at<w.at){int n=((int (*)(int,const void *,uint32_t))(uintptr_t)FW_WRITE)(fd,s_settings_json+at,w.at-at);if(n<=0){rc=-1;break;}at+=(uint32_t)n;}
    if(!rc && ((int (*)(int))(uintptr_t)FW_FSYNC)(fd))rc=-1;
    if(((int (*)(int))(uintptr_t)FW_CLOSE)(fd))rc=-1;
    if(!rc)rc=((int (*)(const char *,const char *))(uintptr_t)FW_RENAME)(temp,TT_COURSE_JSON_PATH);
    if(rc)((int (*)(const char *))(uintptr_t)FW_UNLINK)(temp);
    return rc;
}

/* ---- 日期/周次计算与系统日程同步 ---- */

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

static void civil_from_days(int32_t z, uint16_t *y, uint8_t *m, uint8_t *d)
{
    int32_t era, doe, yoe, yr, doy, mp, dy, mo;
    z += 719468;
    era = (z >= 0 ? z : z - 146096) / 146097;
    doe = z - era * 146097;
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    yr = yoe + era * 400;
    doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    mp = (5 * doy + 2) / 153;
    dy = doy - (153 * mp + 2) / 5 + 1;
    mo = (mp < 10) ? mp + 3 : mp - 9;
    *y = (uint16_t)(yr + (mo <= 2 ? 1 : 0));
    *m = (uint8_t)mo;
    *d = (uint8_t)dy;
}

int tt_course_week_of(const tt_course_table *tbl, uint16_t y, uint8_t m, uint8_t d)
{
    int32_t d_cur, d_start, diff;
    if (tbl == 0 || tbl->start_year == 0u) return 0;
    d_cur = days_from_civil((int32_t)y, (int32_t)m, (int32_t)d);
    d_start = days_from_civil((int32_t)tbl->start_year, (int32_t)tbl->start_month, (int32_t)tbl->start_day);
    diff = d_cur - d_start;
    if (diff < 0) return 0;
    return (diff / 7) + 1;
}

int tt_course_period_time(const tt_course_table *tbl, uint8_t period,
                          uint8_t *sh, uint8_t *sm, uint8_t *eh, uint8_t *em)
{
    uint8_t i;
    if (tbl == 0) return -1;
    for (i = 0; i < tbl->period_count; i++) {
        if (tbl->periods[i].period == period) {
            if (sh) *sh = tbl->periods[i].start_hour;
            if (sm) *sm = tbl->periods[i].start_min;
            if (eh) *eh = tbl->periods[i].end_hour;
            if (em) *em = tbl->periods[i].end_min;
            return 0;
        }
    }
    return -1;
}

int tt_course_sync_to_calendar(const tt_course_table *tbl)
{
    static cal_item batch[20];
    int count = 0;
    uint16_t ty;
    uint8_t tm, td;
    int32_t d_today, d_start, scan_start;
    int day_off;

    if (tbl == 0) return -1;
    tt_clock_today(&ty, &tm, &td);
    d_today = days_from_civil((int32_t)ty, (int32_t)tm, (int32_t)td);
    d_start = days_from_civil((int32_t)tbl->start_year, (int32_t)tbl->start_month, (int32_t)tbl->start_day);
    scan_start = (d_today < d_start) ? d_start : d_today;

    for (day_off = 0; day_off < 7 && count < 20; day_off++) {
        int32_t d_cur = scan_start + day_off;
        int32_t diff = d_cur - d_start;
        int week = (diff / 7) + 1;
        int dow = (diff % 7) + 1; /* startDate 为周一 */
        uint16_t y;
        uint8_t m, d;
        uint8_t i;

        if (week < 1 || week > (int)tbl->total_weeks) continue;
        civil_from_days(d_cur, &y, &m, &d);

        for (i = 0; i < tbl->course_count && count < 20; i++) {
            const tt_course *cr = &tbl->courses[i];
            uint8_t sh = 8, sm = 0, eh = 9, em = 0;
            uint8_t dummy_h, dummy_m;
            if ((int)cr->day != dow) continue;
            if (week <= 32 && (cr->weeks_mask & (UINT32_C(1) << (week - 1))) == 0u) continue;
            if (tt_course_period_time(tbl, cr->from, &sh, &sm, &dummy_h, &dummy_m) != 0) continue;
            if (tt_course_period_time(tbl, cr->to, &dummy_h, &dummy_m, &eh, &em) != 0) continue;

            zero_mem(&batch[count], sizeof(cal_item));
            c_strcpy(batch[count].title, CAL_TITLE_MAX, cr->name);
            c_strcpy(batch[count].field2, CAL_TEXT_MAX, cr->room);
            c_strcpy(batch[count].field3, CAL_TEXT_MAX, cr->teacher);
            batch[count].start = cal_at(y, m, d, sh, sm);
            batch[count].end = cal_at(y, m, d, eh, em);
            batch[count].field6 = 0u;
            batch[count].options=tbl->settings;
            batch[count].has_options=1;
            batch[count].field7 = tbl->settings.reminder_on && tbl->settings.count ? tbl->settings.times[0] : 0u;
            count++;
        }
    }

    /* The native calendar prepends decoded entries, displaying the last
     * stored item first. Publish latest first so its list reads earliest
     * first. Sort actual timestamps: imported courses need not be ordered. */
    for (int i = 1; i < count; i++) {
        cal_item item = batch[i];
        int j = i;
        while (j > 0 && batch[j - 1].start < item.start) {
            batch[j] = batch[j - 1];
            j--;
        }
        batch[j] = item;
    }

    if (cal_sync_batch(batch, count) != 0) return -2;
    return count;
}
