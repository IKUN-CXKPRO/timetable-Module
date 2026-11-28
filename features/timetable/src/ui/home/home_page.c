/*
 * home_page.c — 首页：当前教学周与今日课程列表 + 设置入口 + 测试入口
 */
#include <stdint.h>

#include "course_table.h"
#include "firmware.h"
#include "layout.h"
#include "schedule_store.h"
#include "ui.h"

#define TT_PAGE_TITLE "课程表"
#define ROW_SETTINGS 0xFF01u
#define ROW_TEST     0xFF02u

static void *s_root;
static void *s_content;

static void on_home_row(uint32_t index)
{
    if (index == ROW_SETTINGS) {
        tt_ui_goto(TT_PAGE_SETTINGS);
    } else if (index == ROW_TEST) {
        tt_ui_goto(TT_PAGE_TEST);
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
    return (w == 0) ? 7 : w; /* 1=周一 .. 7=周日 */
}

static void build_home_content(void *content)
{
    typedef void (*align_fn)(void *obj, uint32_t align, int32_t x, int32_t y);
    typedef void (*align_to_fn)(void *obj, void *base, uint32_t align, int32_t x, int32_t y);
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    align_to_fn align_to = (align_to_fn)(uintptr_t)FW_LV_OBJ_ALIGN_TO;
    static tt_course_table tbl;
    static const char *const dow_names[8] = { "", "周一", "周二", "周三", "周四", "周五", "周六", "周日" };
    uint16_t ty;
    uint8_t tm, td;
    int week, dow;
    char head_title[32];
    int at = 0;
    void *prev;
    void *row;
    uint8_t i;
    int shown = 0;

    (void)tt_course_table_load(&tbl);
    tt_clock_today(&ty, &tm, &td);
    week = tt_course_week_of(&tbl, ty, tm, td);
    dow = calc_dow(ty, tm, td);

    if (week >= 1 && week <= (int)tbl.total_weeks) {
        at = append_str(head_title, at, "第", sizeof(head_title));
        at = append_num(head_title, at, week);
        at = append_str(head_title, at, "周 · ", sizeof(head_title));
    } else {
        at = append_str(head_title, at, "假期 · ", sizeof(head_title));
    }
    at = append_str(head_title, at, dow_names[dow], sizeof(head_title));
    head_title[at] = '\0';

    tt_ui_set_handler(on_home_row);
    prev = tt_ui_row(content, head_title, tbl.name[0] ? tbl.name : "课程表", 0u);
    if (prev != 0) align(prev, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);

    if (week >= 1 && week <= (int)tbl.total_weeks) {
        for (i = 0; i < tbl.course_count; i++) {
            const tt_course *cr = &tbl.courses[i];
            uint8_t sh = 8, sm = 0, eh = 9, em = 0, dh, dm;
            char t1[8], t2[8];
            char sub[48];
            int sat = 0;
            if ((int)cr->day != dow) continue;
            if (week <= 32 && (cr->weeks_mask & (UINT32_C(1) << (week - 1))) == 0u) continue;
            if (tt_course_period_time(&tbl, cr->from, &sh, &sm, &dh, &dm) != 0) continue;
            if (tt_course_period_time(&tbl, cr->to, &dh, &dm, &eh, &em) != 0) continue;

            tt_ui_time_text(t1, sh, sm);
            tt_ui_time_text(t2, eh, em);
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
                align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
                prev = row;
                shown++;
            }
        }
    }

    if (shown == 0) {
        row = tt_ui_row(content, "今日无课", "点击下方设置同步系统日程", 0u);
        if (row != 0 && prev != 0) {
            align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
            prev = row;
        }
    }

    row = tt_ui_row(content, "设置", "日程同步与课表信息", ROW_SETTINGS);
    if (row != 0 && prev != 0) {
        align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP + 6);
        prev = row;
    }

    row = tt_ui_row(content, "测试入口", "日程增删改与键盘", ROW_TEST);
    if (row != 0 && prev != 0) {
        align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
    }
}

int32_t tt_home_on_signal(uint32_t page, uint32_t event, uint32_t payload)
{
    (void)page; (void)event; (void)payload;
    return 0;
}

int32_t tt_home_on_create(uint32_t page, uint32_t root, uint32_t start_data)
{
    typedef void *(*title_create_fn)(void *root, const char *text, uint32_t flags, void *cb, void *user);
    typedef void *(*content_create_fn)(void *root);
    typedef void (*set_size_fn)(void *obj, int32_t w, int32_t h);
    typedef void (*align_fn)(void *obj, uint32_t align, int32_t x, int32_t y);

    title_create_fn title_create = (title_create_fn)(uintptr_t)FW_LVX_PAGE_TITLE_CREATE;
    content_create_fn content_create = (content_create_fn)(uintptr_t)FW_LVX_PAGE_CONTENT_CREATE;
    set_size_fn set_size = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;

    (void)page; (void)start_data;
    s_root = (void *)(uintptr_t)root;
    if (root == 0u) return -1;

    (void)title_create(s_root, TT_PAGE_TITLE, 0u, 0, 0);
    s_content = content_create(s_root);
    if (s_content == 0) return -1;
    set_size(s_content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(s_content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);
    build_home_content(s_content);
    return 0;
}

int32_t tt_home_on_resume(uint32_t page)
{
    typedef void (*obj_del_fn)(void *obj);
    typedef void *(*content_create_fn)(void *root);
    typedef void (*set_size_fn)(void *obj, int32_t w, int32_t h);
    typedef void (*align_fn)(void *obj, uint32_t align, int32_t x, int32_t y);
    obj_del_fn obj_del = (obj_del_fn)(uintptr_t)FW_LVX_OBJECT_DELETE;
    content_create_fn content_create = (content_create_fn)(uintptr_t)FW_LVX_PAGE_CONTENT_CREATE;
    set_size_fn set_size = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;

    (void)page;
    if (s_root == 0) return 0;
    if (s_content != 0 && obj_del != 0) {
        obj_del(s_content);
        s_content = 0;
    }
    s_content = content_create(s_root);
    if (s_content == 0) return 0;
    set_size(s_content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(s_content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);
    build_home_content(s_content);
    return 0;
}

int32_t tt_home_on_pause(uint32_t page) { (void)page; return 0; }
int32_t tt_home_on_destroy(uint32_t page) { (void)page; return 0; }

int32_t tt_home_on_ui_destroy(uint32_t page)
{
    (void)page;
    s_root = 0;
    s_content = 0;
    return 0;
}
