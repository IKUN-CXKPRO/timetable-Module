/*
 * form_page.c — 创建 / 编辑日程页面（对齐截图设置项与逻辑）
 *
 * 设置项：类型 / 标题 / 全天事件 / 开始 / 结束 / 重复 / 提醒 / 闹钟提醒 /
 *         倒计时提醒 / 地点 / 备注 / 保存 / 删除（编辑态）
 */
#include <stdint.h>

#include "firmware.h"
#include "calendar_store.h"
#include "layout.h"
#include "schedule_store.h"
#include "ui.h"

#define ROW_TYPE      0u
#define ROW_NAME      1u
#define ROW_ALLDAY    2u
#define ROW_START     3u
#define ROW_END       4u
#define ROW_REPEAT    5u
#define ROW_REMIND    6u
#define ROW_ALARM     7u
#define ROW_COUNTDOWN 8u
#define ROW_PLACE     9u
#define ROW_NOTE      10u
#define ROW_SAVE      11u
#define ROW_DELETE    12u

static void *s_root;
static void *s_detail;

static void append_text(char *buf, int *at, const char *text)
{
    while (*text != '\0' && *at < 180) {
        buf[(*at)++] = *text++;
    }
}

static void build_cal_item(const tt_schedule *d, cal_item *it)
{
    uint32_t i;
    it->title[0] = '\0';
    it->field2[0] = '\0';
    it->field3[0] = '\0';
    it->field9[0] = '\0';
    it->start = 0;
    it->end = 0;
    it->field6 = d->all_day ? 1u : 0u;
    it->field7 = d->remind_enabled ? (uint32_t)d->remind_min : 0u;
    it->field8 = 0;
    it->has_field8 = 0;

    for (i = 0; i + 1u < CAL_TITLE_MAX && d->name[i] != '\0'; i++) it->title[i] = d->name[i];
    it->title[i] = '\0';
    for (i = 0; i + 1u < CAL_TEXT_MAX && d->place[i] != '\0'; i++) it->field2[i] = d->place[i];
    it->field2[i] = '\0';
    for (i = 0; i + 1u < CAL_TEXT_MAX && d->note[i] != '\0'; i++) it->field3[i] = d->note[i];
    it->field3[i] = '\0';

    if (d->all_day) {
        it->start = cal_at(d->start_year, d->start_month, d->start_day, 0u, 0u);
        it->end = cal_at(d->end_year, d->end_month, d->end_day, 23u, 59u);
    } else {
        it->start = cal_at(d->start_year, d->start_month, d->start_day, d->start_hour, d->start_min);
        it->end = cal_at(d->end_year, d->end_month, d->end_day, d->end_hour, d->end_min);
    }
    if (it->end <= it->start) it->end = it->start + 60u;
}

static void save_schedule(const tt_schedule *d)
{
    static cal_item it;
    int idx = tt_ui_edit_index();
    build_cal_item(d, &it);

    if (idx >= 0) {
        (void)cal_replace(tt_ui_orig_title(), tt_ui_orig_start(), &it);
        (void)tt_store_update(idx, d);
    } else {
        (void)cal_append(&it);
        (void)tt_store_append(d);
    }
}

static void delete_schedule(void)
{
    int idx = tt_ui_edit_index();
    if (idx < 0) return;
    (void)cal_replace(tt_ui_orig_title(), tt_ui_orig_start(), 0);
    (void)tt_store_delete(idx);
}

static void refresh_detail(void)
{
    tt_schedule *d = tt_ui_draft();
    char buf[192];
    int at = 0;

    if (s_detail == 0) return;
    append_text(buf, &at, "[");
    append_text(buf, &at, tt_ui_event_type_text(d->event_type));
    append_text(buf, &at, "] ");
    append_text(buf, &at, d->name[0] ? d->name : "(未命名)");
    append_text(buf, &at, "\n全天: ");
    append_text(buf, &at, tt_ui_switch_text(d->all_day));
    append_text(buf, &at, "\n开始: ");
    append_text(buf, &at, tt_ui_datetime_text(d->start_year, d->start_month, d->start_day,
                                              d->start_hour, d->start_min, d->all_day));
    append_text(buf, &at, "\n结束: ");
    append_text(buf, &at, tt_ui_datetime_text(d->end_year, d->end_month, d->end_day,
                                              d->end_hour, d->end_min, d->all_day));
    append_text(buf, &at, "\n重复: ");
    append_text(buf, &at, tt_ui_repeat_summary(d));
    append_text(buf, &at, "  提醒: ");
    append_text(buf, &at, tt_ui_remind_summary(d));
    append_text(buf, &at, "\n闹钟: ");
    append_text(buf, &at, tt_ui_switch_text(d->alarm));
    append_text(buf, &at, "  倒计时: ");
    append_text(buf, &at, tt_ui_switch_text(d->countdown));
    if (d->place[0] != '\0') {
        append_text(buf, &at, "\n地点: ");
        append_text(buf, &at, d->place);
    }
    if (d->note[0] != '\0') {
        append_text(buf, &at, "\n备注: ");
        append_text(buf, &at, d->note);
    }
    buf[at] = '\0';
    tt_ui_label_set(s_detail, buf);
}

static void on_form_row(uint32_t index)
{
    typedef int32_t (*page_back_fn)(void);
    tt_schedule *d = tt_ui_draft();

    switch (index) {
    case ROW_TYPE:
        d->event_type = (uint8_t)((d->event_type + 1u) % 4u);
        break;
    case ROW_NAME:
        tt_ui_keyboard_open(d->name, TT_NAME_MAX);
        tt_ui_goto(TT_PAGE_KEYBOARD);
        return;
    case ROW_ALLDAY:
        d->all_day = d->all_day ? 0u : 1u;
        break;
    case ROW_START:
        tt_ui_datetime_open(0);
        tt_ui_goto(TT_PAGE_DATETIME);
        return;
    case ROW_END:
        tt_ui_datetime_open(1);
        tt_ui_goto(TT_PAGE_DATETIME);
        return;
    case ROW_REPEAT:
        tt_ui_goto(TT_PAGE_REPEAT);
        return;
    case ROW_REMIND:
        tt_ui_goto(TT_PAGE_REMIND);
        return;
    case ROW_ALARM:
        d->alarm = d->alarm ? 0u : 1u;
        break;
    case ROW_COUNTDOWN:
        d->countdown = d->countdown ? 0u : 1u;
        break;
    case ROW_PLACE:
        tt_ui_keyboard_open(d->place, TT_PLACE_MAX);
        tt_ui_goto(TT_PAGE_KEYBOARD);
        return;
    case ROW_NOTE:
        tt_ui_keyboard_open(d->note, TT_NOTE_MAX);
        tt_ui_goto(TT_PAGE_KEYBOARD);
        return;
    case ROW_SAVE:
        save_schedule(d);
        ((page_back_fn)(uintptr_t)FW_PAGE_BACK)();
        return;
    case ROW_DELETE:
        delete_schedule();
        ((page_back_fn)(uintptr_t)FW_PAGE_BACK)();
        return;
    default:
        return;
    }
    refresh_detail();
}

int32_t tt_form_on_signal(uint32_t page, uint32_t event, uint32_t payload)
{
    (void)page; (void)event; (void)payload;
    return 0;
}

int32_t tt_form_on_create(uint32_t page, uint32_t root, uint32_t start_data)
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
    void *prev = 0;
    void *row;
    uint32_t i;
    int is_edit = (tt_ui_edit_index() >= 0);

    static const char *const titles[ROW_SAVE] = {
        "类型", "标题", "全天事件", "开始", "结束",
        "重复", "提醒", "闹钟提醒", "倒计时提醒", "地点", "备注"
    };
    static const char *const values[ROW_SAVE] = {
        "日程/生日/纪念/倒数", "点击输入", "切换开/关", "设置开始日期时间", "设置结束日期时间",
        "设置重复规则", "设置提前提醒", "切换开/关", "切换开/关", "点击输入", "点击输入"
    };

    (void)page; (void)start_data;
    s_root = (void *)(uintptr_t)root;
    if (root == 0u) return -1;

    (void)title_create(s_root, is_edit ? "编辑日程" : "创建日程", 0u, 0, 0);
    content = content_create(s_root);
    if (content == 0) return -1;
    set_size(content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);

    tt_ui_set_handler(on_form_row);
    for (i = 0; i < ROW_SAVE; i++) {
        row = tt_ui_row(content, titles[i], values[i], i);
        if (row == 0) continue;
        if (prev != 0) align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
        else align_to(row, content, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);
        prev = row;
    }

    row = tt_ui_row(content, "保存", is_edit ? "更新日程并同步日历" : "写入本地并同步日历", ROW_SAVE);
    if (row != 0) {
        if (prev != 0) align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP + 6);
        prev = row;
    }

    if (is_edit) {
        row = tt_ui_row(content, "删除", "从本地与系统日历移除", ROW_DELETE);
        if (row != 0) {
            if (prev != 0) align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
            prev = row;
        }
    }

    s_detail = tt_ui_label_cn(content, " ", 20);
    if (s_detail != 0) {
        set_size(s_detail, TT_CONTENT_WIDTH - 24, 180);
        if (prev != 0) {
            align_to(s_detail, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_LABEL_GAP + 6);
        }
    }
    refresh_detail();
    return 0;
}

int32_t tt_form_on_resume(uint32_t page)
{
    (void)page;
    tt_ui_set_handler(on_form_row);
    refresh_detail();
    return 0;
}

int32_t tt_form_on_pause(uint32_t page) { (void)page; return 0; }
int32_t tt_form_on_destroy(uint32_t page) { (void)page; return 0; }

int32_t tt_form_on_ui_destroy(uint32_t page)
{
    (void)page;
    s_root = 0;
    s_detail = 0;
    return 0;
}
