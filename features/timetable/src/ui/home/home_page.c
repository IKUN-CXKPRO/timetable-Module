/*
 * home_page.c — 首页：当前教学周与今日课程列表（点击顶部卡片切下一天，长按选月日）+ 设置/测试入口
 */
#include <stdint.h>

#include "course_table.h"
#include "firmware.h"
#include "layout.h"
#include "schedule_store.h"
#include "ui.h"
#include "sync.h"
#include "timetable.h"

#define TT_PAGE_TITLE TT_APP_NAME
#ifndef TT_HOME_DATE_HINT
#define TT_HOME_DATE_HINT " · 点击下天/长按选日"
#endif
#define ROW_DATE_CARD 0xFF00u
#define ROW_SETTINGS  0xFF01u
#define ROW_SYNC      0xFF03u
#define ROW_ABOUT     0xFF02u

static void *s_root;
static void *s_content;
static void *s_timer;
static uint32_t s_dirty;
static uint32_t s_active,s_sync_revision;

static uint16_t s_view_year;
static uint8_t s_view_month;
static uint8_t s_view_day;

static uint8_t days_in_month(uint16_t y, uint8_t m)
{
    static const uint8_t dm[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m < 1u || m > 12u) return 30u;
    if (m == 2u && ((y % 4u == 0u && y % 100u != 0u) || (y % 400u == 0u))) return 29u;
    return dm[m - 1u];
}

static void step_next_day(void)
{
    uint8_t maxd = days_in_month(s_view_year, s_view_month);
    s_view_day++;
    if (s_view_day > maxd) {
        s_view_day = 1u;
        s_view_month++;
        if (s_view_month > 12u) {
            s_view_month = 1u;
            s_view_year++;
        }
    }
}

static tt_course_table s_tbl;

static void on_home_row(uint32_t index)
{
    if (index == ROW_DATE_CARD) {
        step_next_day();
        s_dirty = 1u;
    } else if (index == ROW_SETTINGS) {
        tt_ui_goto(TT_PAGE_SETTINGS);
    } else if (index == ROW_SYNC) {
        tt_ui_goto(TT_PAGE_SYNC);
    } else if (index == ROW_ABOUT) {
        tt_ui_goto(TT_PAGE_ABOUT);
    } else if (index >= 1u && index <= (uint32_t)s_tbl.course_count) {
        tt_ui_course_detail_open(&s_tbl.courses[index - 1u], &s_tbl);
        tt_ui_goto(TT_PAGE_COURSE_DETAIL);
    }
}

static void on_home_long(uint32_t index)
{
    if (index == ROW_DATE_CARD) {
        tt_ui_home_date_open(&s_view_year, &s_view_month, &s_view_day);
        tt_ui_goto(TT_PAGE_DATE);
    }
}

static int append_str(char *buf, int at, const char *s, int cap)
{
    while (*s != '\0' && at + 1 < cap) buf[at++] = *s++;
    return at;
}

static int append_num(char *buf, int at, int v)
{
    char tmp[8];
    int k = 0;
    if (v == 0) tmp[k++] = '0';
    while (v > 0 && k < 7) { tmp[k++] = (char)('0' + v % 10); v /= 10; }
    while (k > 0) buf[at++] = tmp[--k];
    return at;
}

static int calc_dow(uint16_t y, uint8_t m, uint8_t d)
{
    static const int t[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    int yy = (int)y - (m < 3u ? 1 : 0);
    int w = (yy + yy / 4 - yy / 100 + yy / 400 + t[m - 1u] + (int)d) % 7;
    return (w == 0) ? 7 : w;
}

static void build_home_content(void *content)
{
    typedef void (*align_fn)(void *obj, uint32_t align, int32_t x, int32_t y);
    typedef void (*align_to_fn)(void *obj, void *base, uint32_t align, int32_t x, int32_t y);
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    align_to_fn align_to = (align_to_fn)(uintptr_t)FW_LV_OBJ_ALIGN_TO;
    static const char *const dow_names[8] = { "", "周一", "周二", "周三", "周四", "周五", "周六", "周日" };
    uint16_t ty;
    uint8_t tm, td, nh, nm;
    int is_today;
    int now_mins;
    int week, dow;
    char head_title[40];
    char head_sub[40];
    int at = 0;
    void *prev;
    void *row;
    uint8_t i;
    int shown = 0;

    tt_clock_today(&ty, &tm, &td);
    tt_clock_now(&nh, &nm);
    if (s_view_year == 0u) {
        s_view_year = ty; s_view_month = tm; s_view_day = td;
    }
    is_today = (s_view_year == ty && s_view_month == tm && s_view_day == td);
    now_mins = (int)nh * 60 + (int)nm;

    (void)tt_course_table_load(&s_tbl);
    s_sync_revision=tt_sync_revision();
    week = tt_course_week_of(&s_tbl, s_view_year, s_view_month, s_view_day);
    dow = calc_dow(s_view_year, s_view_month, s_view_day);

    if (week >= 1 && week <= (int)s_tbl.total_weeks) {
        at = append_str(head_title, at, "第", sizeof(head_title));
        at = append_num(head_title, at, week);
        at = append_str(head_title, at, "周 · ", sizeof(head_title));
    } else {
        at = append_str(head_title, at, "假期 · ", sizeof(head_title));
    }
    at = append_str(head_title, at, dow_names[dow], sizeof(head_title));
    head_title[at] = '\0';

    at = 0;
    at = append_str(head_sub, at, tt_ui_date_text(s_view_year, s_view_month, s_view_day), sizeof(head_sub));
    at = append_str(head_sub, at, TT_HOME_DATE_HINT, sizeof(head_sub));
    head_sub[at] = '\0';

    tt_ui_set_handler(on_home_row);
    tt_ui_set_long_handler(on_home_long);
    prev = tt_ui_row(content, head_title, head_sub, ROW_DATE_CARD);
    if (prev != 0) align(prev, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);

    if (week >= 1 && week <= (int)s_tbl.total_weeks) {
        for (i = 0; i < s_tbl.course_count; i++) {
            const tt_course *cr = &s_tbl.courses[i];
            uint8_t sh = 8, sm = 0, eh = 9, em = 0, dh, dm;
            char t1[8], t2[8];
            char sub[56];
            int sat = 0;
            int active;
            if ((int)cr->day != dow) continue;
            if (week <= 32 && (cr->weeks_mask & (UINT32_C(1) << (week - 1))) == 0u) continue;
            if (tt_course_period_time(&s_tbl, cr->from, &sh, &sm, &dh, &dm) != 0) continue;
            if (tt_course_period_time(&s_tbl, cr->to, &dh, &dm, &eh, &em) != 0) continue;

            active = is_today && (now_mins >= ((int)sh * 60 + (int)sm))
                              && (now_mins < ((int)eh * 60 + (int)em));

            tt_ui_time_text(t1, sh, sm);
            tt_ui_time_text(t2, eh, em);
            if (active) sat = append_str(sub, sat, "上课中 · ", sizeof(sub));
            sat = append_str(sub, sat, t1, sizeof(sub));
            sat = append_str(sub, sat, "-", sizeof(sub));
            sat = append_str(sub, sat, t2, sizeof(sub));
            if (cr->room[0] != '\0') {
                sat = append_str(sub, sat, " ", sizeof(sub));
                sat = append_str(sub, sat, cr->room, sizeof(sub));
            }
            sub[sat] = '\0';

            row = tt_ui_row(content, cr->name, sub, (uint32_t)(i + 1u));
            if (row != 0 && prev != 0) {
                if (active) tt_ui_highlight_card(row);
                align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
                prev = row;
                shown++;
            }
        }
    }

    if (shown == 0) {
        row = tt_ui_row(content, "当日无课", "点击顶部卡片切换日期", 0u);
        if (row != 0 && prev != 0) {
            align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
            prev = row;
        }
    }

    row = tt_ui_row(content, "同步", "连接手机插件同步课表", ROW_SYNC);
    if (row != 0 && prev != 0) {
        align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP + 6);
        prev = row;
    }

    row = tt_ui_row(content, "设置", "日程同步与课表信息", ROW_SETTINGS);
    if (row != 0 && prev != 0) {
        align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP + 6);
        prev = row;
    }

    row = tt_ui_row(content, "关于", "版本与设备信息", ROW_ABOUT);
    if (row != 0 && prev != 0) {
        align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
    }
}

static void rebuild_home(void)
{
    typedef void (*obj_del_fn)(void *obj);
    typedef void (*set_size_fn)(void *obj, int32_t w, int32_t h);
    typedef void (*align_fn)(void *obj, uint32_t align, int32_t x, int32_t y);
    obj_del_fn obj_del = (obj_del_fn)(uintptr_t)FW_LVX_OBJECT_DELETE;
    set_size_fn set_size = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;

    if (s_root == 0) return;
    if (s_content != 0 && obj_del != 0) {
        obj_del(s_content);
        s_content = 0;
    }
    s_content = tt_ui_content_create(s_root);
    if (s_content == 0) return;
    set_size(s_content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(s_content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);
    build_home_content(s_content);
}

static void home_timer_cb(void *timer)
{
    (void)timer;
    if (!s_active || s_root == 0) return;
    if (s_sync_revision != tt_sync_revision()) s_dirty = 1u;
    if (!s_dirty) return;
    s_dirty = 0u;
    rebuild_home();
}

int32_t tt_home_on_signal(uint32_t page, uint32_t event, uint32_t payload)
{
    (void)page; (void)event; (void)payload;
    return 0;
}

int32_t tt_home_on_create(uint32_t page, uint32_t root, uint32_t start_data)
{
    typedef void *(*title_create_fn)(void *root, const char *text, uint32_t flags, void *cb, void *user);
    typedef void (*set_size_fn)(void *obj, int32_t w, int32_t h);
    typedef void (*align_fn)(void *obj, uint32_t align, int32_t x, int32_t y);
    typedef void *(*timer_create_fn)(void *cb, uint32_t period_ms, uint32_t user_data);

    title_create_fn title_create = (title_create_fn)(uintptr_t)FW_LVX_PAGE_TITLE_CREATE;
    set_size_fn set_size = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    timer_create_fn timer_create = (timer_create_fn)(uintptr_t)FW_LV_TIMER_CREATE;

    (void)page; (void)start_data;
    s_root = (void *)(uintptr_t)root;
    s_active = 1u;
    if (root == 0u) return -1;
    s_dirty = 0u;

    (void)title_create(s_root, TT_PAGE_TITLE, 0u, 0, 0);
    s_content = tt_ui_content_create(s_root);
    if (s_content == 0) return -1;
    set_size(s_content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(s_content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);
    build_home_content(s_content);

    if (s_timer == 0 && timer_create != 0) {
        s_timer = timer_create((void *)home_timer_cb, 20u, 0u);
    }
    return 0;
}

int32_t tt_home_on_resume(uint32_t page)
{
    (void)page;
    s_active = 1u;
    rebuild_home();
    return 0;
}

int32_t tt_home_on_pause(uint32_t page) { (void)page; s_active=0u; return 0; }
int32_t tt_home_on_destroy(uint32_t page) { (void)page; return 0; }

int32_t tt_home_on_ui_destroy(uint32_t page)
{
    (void)page;
    s_active=0u;
    s_root = 0;
    s_content = 0;
    s_dirty = 0u;
    return 0;
}

void tt_home_stop_timer(void)
{
#ifdef FW_LV_TIMER_DELETE
    if(s_timer)((void (*)(void *))(uintptr_t)FW_LV_TIMER_DELETE)(s_timer);
    s_timer=0;
#endif
}
