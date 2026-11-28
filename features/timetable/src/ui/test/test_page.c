/*
 * test_page.c — 测试入口页：新增日程 + 已保存条目列表。
 */
#include <stdint.h>

#include "firmware.h"
#include "layout.h"
#include "schedule_store.h"
#include "ui.h"

static void *s_root;

static void on_test_row(uint32_t index)
{
    if (index == 0u) {
        tt_schedule_preset(tt_ui_draft());
        tt_ui_goto(TT_PAGE_FORM);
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
    return 0;
}
