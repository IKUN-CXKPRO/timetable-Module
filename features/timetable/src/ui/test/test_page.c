/*
 * test_page.c — 测试入口页：新增日程 + 已保存条目列表。
 */
#include <stdint.h>

#include "firmware.h"
#include "calendar_store.h"
#include "layout.h"
#include "schedule_store.h"
#include "ui.h"

#define ROW_READ_CAL 0xFFFEu   /* 从系统日历库读取，不是普通条目 */

static void *s_root;
static void *s_cal_tip;

/* 读取结果缓存：页面会重建，结果要跨重建保留 */
static int s_cal_count = -1;
static cal_item s_cal_first;

static void format_cal_status(char *line)
{
    int at = 0;
    int sz = cal_file_size();
    int err = cal_last_error();
    const char *n = (s_cal_count > 0) ? s_cal_first.title : "";
    if (s_cal_count < 0) {
        line[at++] = 'N'; line[at++] = '='; line[at++] = '-'; line[at++] = '1';
    } else {
        line[at++] = 'N'; line[at++] = '=';
        if (s_cal_count >= 10) line[at++] = (char)('0' + (s_cal_count / 10) % 10);
        line[at++] = (char)('0' + s_cal_count % 10);
    }
    line[at++] = ' '; line[at++] = 'S'; line[at++] = '=';
    if (sz < 0) {
        line[at++] = 'X';
    } else if (sz == 0) {
        line[at++] = '0';
    } else {
        char tmp[10];
        int k = 0;
        int v = sz;
        while (v > 0 && k < 9) { tmp[k++] = (char)('0' + v % 10); v /= 10; }
        while (k > 0) line[at++] = tmp[--k];
    }
    line[at++] = ' '; line[at++] = 'E'; line[at++] = (char)('0' + (err < 0 ? 1 : 0));
    if (s_cal_count > 0 && s_cal_first.start > 0u) {
        typedef int32_t *(*localtime_r_fn)(const void *, int32_t *);
        int64_t ts = (int64_t)s_cal_first.start;
        int32_t tm[11];
        int k;
        for (k = 0; k < 11; k++) tm[k] = 0;
        if (((localtime_r_fn)(uintptr_t)FW_LOCALTIME_R)(&ts, tm) != 0) {
            char hm[8];
            tt_ui_time_text(hm, (uint32_t)tm[2], (uint32_t)tm[1]);
            line[at++] = ' ';
            for (k = 0; hm[k] != '\0' && at < 60; k++) line[at++] = hm[k];
        }
    }
    line[at++] = ' ';
    while (at < 60 && *n != '\0') line[at++] = *n++;
    line[at] = '\0';
}

static void on_test_row(uint32_t index)
{
    if (index == 0u) {
        tt_schedule_preset(tt_ui_draft());
        tt_ui_goto(TT_PAGE_FORM);
        return;
    }
    if (index == ROW_READ_CAL) {
        static cal_item items[4];
        int n = cal_load(items, 4);
        s_cal_count = n;
        if (n > 0) s_cal_first = items[0];
        if (s_cal_tip != 0) {
            char line[64];
            format_cal_status(line);
            tt_ui_label_set(s_cal_tip, line);
            tt_ui_apply_font(s_cal_tip, 18);
        }
    }
}

int32_t tt_test_on_signal(uint32_t page, uint32_t event, uint32_t payload)
{
    (void)page;
    (void)event;
    (void)payload;
    return 0;
}

int32_t tt_test_on_create(uint32_t page, uint32_t root, uint32_t start_data)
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
    void *content;
    void *prev;
    void *row;
    static tt_schedule items[TT_MAX_SCHEDULES];
    int count;
    int i;
    char time_text[8];

    (void)page;
    (void)start_data;

    s_root = (void *)(uintptr_t)root;
    if (root == 0) return -1;

    (void)title_create(s_root, "测试", 0u, 0, 0);
    content = content_create(s_root);
    if (content == 0) return -1;
    set_size(content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);

    tt_ui_set_handler(on_test_row);
    row = tt_ui_row(content, "新增日程", "点开设置并保存", 0u);
    if (row != 0) align_to(row, content, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);
    prev = row;

    /* 读取系统日历库（/data/app/calendar/calendar.db） */
    row = tt_ui_row(content, "读取系统日历", "从 calendar.db 读", ROW_READ_CAL);
    if (row != 0) {
        if (prev != 0) align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
        prev = row;
    }

    {
        char line[64];
        if (s_cal_count >= 0) {
            format_cal_status(line);
        } else {
            line[0] = '\0';
        }
        s_cal_tip = tt_ui_label_cn(content, line, 18);
        if (s_cal_tip != 0 && prev != 0) {
            align_to(s_cal_tip, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_LABEL_GAP);
            prev = s_cal_tip;
        }
    }

    count = tt_store_load(items, TT_MAX_SCHEDULES);
    for (i = 0; i < count; i++) {
        char value[24];
        int at = 0;
        tt_ui_time_text(time_text, items[i].start_hour, items[i].start_min);
        while (time_text[at] != '\0') { value[at] = time_text[at]; at++; }
        value[at++] = ' ';
        tt_ui_time_text(time_text, items[i].end_hour, items[i].end_min);
        for (int k = 0; time_text[k] != '\0'; k++) value[at++] = time_text[k];
        value[at] = '\0';

        row = tt_ui_row(content, items[i].name, value, (uint32_t)(i + 1));
        if (row == 0) continue;
        if (prev != 0) align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
        else align_to(row, content, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP + 72);
        prev = row;
    }

    if (count == 0 && prev != 0) {
        void *tip = tt_ui_label(content, "还没有日程");
        if (tip != 0) align_to(tip, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_LABEL_GAP);
    }
    return 0;
}

int32_t tt_test_on_resume(uint32_t page)
{
    (void)page;
    return 0;
}

int32_t tt_test_on_pause(uint32_t page)
{
    (void)page;
    return 0;
}

int32_t tt_test_on_destroy(uint32_t page)
{
    (void)page;
    return 0;
}

int32_t tt_test_on_ui_destroy(uint32_t page)
{
    (void)page;
    s_root = 0;
    s_cal_tip = 0;
    return 0;
}
