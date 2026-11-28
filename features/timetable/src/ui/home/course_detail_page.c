/*
 * course_detail_page.c — 课程详情页
 */
#include <stdint.h>

#include "course_table.h"
#include "firmware.h"
#include "layout.h"
#include "ui.h"

static void *s_root;

static int append_s(char *buf, int at, const char *s, int cap)
{
    while (*s != '\0' && at + 1 < cap) buf[at++] = *s++;
    return at;
}

static int append_u(char *buf, int at, int v)
{
    char tmp[8];
    int k = 0;
    if (v == 0) tmp[k++] = '0';
    while (v > 0 && k < 7) { tmp[k++] = (char)('0' + v % 10); v /= 10; }
    while (k > 0) buf[at++] = tmp[--k];
    return at;
}

static void format_weeks(char *buf, int cap, uint32_t mask, uint8_t total)
{
    int at = 0;
    int first = 1;
    int w = 1;
    int max_w = (total > 0u && total <= 32u) ? (int)total : 32;

    while (w <= max_w) {
        if ((mask & (UINT32_C(1) << (w - 1))) == 0u) {
            w++;
            continue;
        }
        int start = w;
        while (w + 1 <= max_w && (mask & (UINT32_C(1) << w)) != 0u) w++;
        if (!first) at = append_s(buf, at, ",", cap);
        first = 0;
        at = append_u(buf, at, start);
        if (w > start) {
            at = append_s(buf, at, "-", cap);
            at = append_u(buf, at, w);
        }
        w++;
    }
    if (first) at = append_s(buf, at, "无", cap);
    else at = append_s(buf, at, "周", cap);
    buf[at] = '\0';
}

int32_t tt_cd_on_signal(uint32_t p, uint32_t e, uint32_t pl) { (void)p; (void)e; (void)pl; return 0; }
int32_t tt_cd_on_resume(uint32_t p) { (void)p; return 0; }
int32_t tt_cd_on_pause(uint32_t p) { (void)p; return 0; }
int32_t tt_cd_on_destroy(uint32_t p) { (void)p; return 0; }
int32_t tt_cd_on_ui_destroy(uint32_t p) { (void)p; s_root = 0; return 0; }

int32_t tt_cd_on_create(uint32_t page, uint32_t root, uint32_t start_data)
{
    typedef void *(*title_create_fn)(void *root, const char *text, uint32_t flags, void *cb, void *user);
    typedef void *(*content_create_fn)(void *root);
    typedef void (*set_size_fn)(void *obj, int32_t w, int32_t h);
    typedef void (*align_fn)(void *obj, uint32_t align, int32_t x, int32_t y);
    typedef void (*align_to_fn)(void *obj, void *base, uint32_t align, int32_t x, int32_t y);

    title_create_fn title_create = (title_create_fn)(uintptr_t)FW_LVX_PAGE_TITLE_CREATE;
    content_create_fn content_create = (content_create_fn)(uintptr_t)FW_LVX_PAGE_CONTENT_CREATE;
    set_size_fn set_size = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    align_to_fn align_to = (align_to_fn)(uintptr_t)FW_LV_OBJ_ALIGN_TO;

    static const char *const dow_names[8] = { "", "周一", "周二", "周三", "周四", "周五", "周六", "周日" };
    const tt_course *cr = tt_ui_course_detail_course();
    const tt_course_table *tbl = tt_ui_course_detail_table();
    void *content;
    void *prev = 0;
    void *row;
    char slot_buf[32];
    char time_buf[24];
    char week_buf[48];
    uint8_t sh = 8, sm = 0, eh = 9, em = 0, dh, dm;
    int at;

    (void)page; (void)start_data;
    s_root = (void *)(uintptr_t)root;
    if (root == 0u) return -1;

    (void)title_create(s_root, cr->name[0] ? cr->name : "课程详情", 0u, 0, 0);
    content = content_create(s_root);
    if (content == 0) return -1;
    set_size(content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);

    tt_ui_set_handler(0);

    at = 0;
    at = append_s(slot_buf, at, (cr->day >= 1u && cr->day <= 7u) ? dow_names[cr->day] : "", sizeof(slot_buf));
    at = append_s(slot_buf, at, " 第", sizeof(slot_buf));
    at = append_u(slot_buf, at, (int)cr->from);
    if (cr->to > cr->from) {
        at = append_s(slot_buf, at, "-", sizeof(slot_buf));
        at = append_u(slot_buf, at, (int)cr->to);
    }
    at = append_s(slot_buf, at, "节", sizeof(slot_buf));
    slot_buf[at] = '\0';

    if (tbl != 0
        && tt_course_period_time(tbl, cr->from, &sh, &sm, &dh, &dm) == 0
        && tt_course_period_time(tbl, cr->to, &dh, &dm, &eh, &em) == 0) {
        char t1[8], t2[8];
        tt_ui_time_text(t1, sh, sm);
        tt_ui_time_text(t2, eh, em);
        at = 0;
        at = append_s(time_buf, at, t1, sizeof(time_buf));
        at = append_s(time_buf, at, " - ", sizeof(time_buf));
        at = append_s(time_buf, at, t2, sizeof(time_buf));
        time_buf[at] = '\0';
    } else {
        time_buf[0] = '-'; time_buf[1] = '\0';
    }

    format_weeks(week_buf, sizeof(week_buf), cr->weeks_mask, tbl ? tbl->total_weeks : 18u);

    {
        const char *titles[6] = { "课程", "教室", "教师", "节次", "时间", "周次" };
        const char *vals[6] = {
            cr->name[0] ? cr->name : "-",
            cr->room[0] ? cr->room : "-",
            cr->teacher[0] ? cr->teacher : "-",
            slot_buf,
            time_buf,
            week_buf,
        };
        int i;
        for (i = 0; i < 6; i++) {
            row = tt_ui_row(content, titles[i], vals[i], (uint32_t)i);
            if (row == 0) continue;
            if (prev != 0) align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
            else align(row, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);
            prev = row;
        }
        if (cr->class_name[0] != '\0') {
            row = tt_ui_row(content, "班级", cr->class_name, 6u);
            if (row != 0 && prev != 0) align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
        }
    }
    return 0;
}
