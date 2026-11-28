/*
 * form_page.c — 新增日程表单页。
 *
 * 各字段通过点击行修改；名称/地点进键盘页，时间按 +1 分钟步进，
 * 提醒/重复/闹钟为循环切换。当前值统一显示在底部详情标签里（不依赖改行副标题）。
 */
#include <stdint.h>

#include "firmware.h"
#include "calendar_store.h"
#include "layout.h"
#include "schedule_store.h"
#include "ui.h"

#define ROW_NAME 0u
#define ROW_PLACE 1u
#define ROW_START 2u
#define ROW_END 3u
#define ROW_YEAR 4u
#define ROW_MONTH 5u
#define ROW_DAY 6u
#define ROW_REMIND 7u
#define ROW_REPEAT 8u
#define ROW_ALARM 9u
#define ROW_SAVE 10u

static void *s_root;
static void *s_detail;

static void append_text(char *buf, int *at, const char *text)
{
    while (*text != '\0' && *at < 120) {
        buf[(*at)++] = *text++;
    }
}

static void append_time(char *buf, int *at, uint32_t hour, uint32_t minute)
{
    char tmp[8];
    tt_ui_time_text(tmp, hour, minute);
    append_text(buf, at, tmp);
}

/* 写一条到系统日历库。
 *
 * 只写已经证实的字段：1=标题、4=开始、5=结束。
 * 地点/提醒/重复/闹钟在 calendar.db 里的字段号还没证实（真实样本里全是默认值），
 * 这里不猜，先保留在本模块自己的存储里；拿到一条参数非默认的样本后再接。
 */
/* 探针：证明「保存」回调到底有没有被执行，以及在 UnQLite 前后停在哪。
 * 内容会写成 'S' + 结果字符（'0' 成功，'1'..'9' 是 cal_append 的负返回码）。
 * 完全不经过 UnQLite，用固件 open/write/close 直接落盘。 */
static void save_probe(const char *text, uint32_t len)
{
    typedef int (*open_fn)(const char *, int, ...);
    typedef int32_t (*write_fn)(int, const void *, uint32_t);
    typedef int (*close_fn)(int);
    int fd = ((open_fn)(uintptr_t)FW_OPEN)("/data/timetable/save_probe.txt", 0x0241, 0644);
    if (fd < 0) return;
    (void)((write_fn)(uintptr_t)FW_WRITE)(fd, text, len);
    (void)((close_fn)(uintptr_t)FW_CLOSE)(fd);
}

static void save_schedule(const tt_schedule *d)
{
    char probe[2];
    cal_item it;
    uint32_t i;

    it.title[0] = '\0';
    it.field2[0] = '\0';
    it.field3[0] = '\0';
    it.field9[0] = '\0';
    it.start = 0;
    it.end = 0;
    it.field6 = 0;
    it.field7 = 0;
    it.field8 = 0;
    it.has_field8 = 0;

    for (i = 0; i + 1u < CAL_TITLE_MAX && d->name[i] != '\0'; i++) it.title[i] = d->name[i];
    it.title[i] = '\0';

    it.start = cal_at(d->year, d->month, d->day, d->start_hour, d->start_min);
    it.end = cal_at(d->year, d->month, d->day, d->end_hour, d->end_min);
    if (it.end <= it.start) it.end = it.start + 60u;

    probe[0] = 'S';
    probe[1] = '-';
    save_probe(probe, 2u);

    {
        int rc = cal_append(&it);
        probe[0] = 'S';
        probe[1] = (rc == 0) ? '0' : (char)('0' + (rc < 0 ? -rc : rc) % 10);
        save_probe(probe, 2u);
    }
    (void)tt_store_append(d);
}

static void refresh_detail(void)
{
    tt_schedule *d = tt_ui_draft();
    char buf[128];
    int at = 0;

    append_text(buf, &at, d->name);
    if (d->place[0] != '\0') {
        append_text(buf, &at, " · ");
        append_text(buf, &at, d->place);
    }
    append_text(buf, &at, "\n");
    append_time(buf, &at, d->start_hour, d->start_min);
    append_text(buf, &at, " - ");
    append_time(buf, &at, d->end_hour, d->end_min);
    append_text(buf, &at, "\n");
    append_text(buf, &at, tt_ui_date_text(d->year, d->month, d->day));
    append_text(buf, &at, "\n提醒 ");
    append_text(buf, &at, tt_ui_remind_text(d->remind));
    append_text(buf, &at, "  重复 ");
    append_text(buf, &at, tt_ui_repeat_text(d->repeat));
    append_text(buf, &at, "\n闹钟提醒 ");
    append_text(buf, &at, tt_ui_alarm_text(d->alarm));
    buf[at] = '\0';
    tt_ui_label_set(s_detail, buf);
}

static void step_minute(uint8_t *hour, uint8_t *minute)
{
    *minute = (uint8_t)(*minute + 1);
    if (*minute >= 60) {
        *minute = 0;
        *hour = (uint8_t)((*hour + 1) % 24);
    }
}

static void on_form_row(uint32_t index)
{
    tt_schedule *d = tt_ui_draft();

    switch (index) {
    case ROW_NAME:
        tt_ui_keyboard_open(d->name, TT_NAME_MAX);
        tt_ui_goto(TT_PAGE_KEYBOARD);
        return;
    case ROW_PLACE:
        tt_ui_keyboard_open(d->place, TT_PLACE_MAX);
        tt_ui_goto(TT_PAGE_KEYBOARD);
        return;
    case ROW_START:
        step_minute(&d->start_hour, &d->start_min);
        break;
    case ROW_END:
        step_minute(&d->end_hour, &d->end_min);
        break;
    case ROW_YEAR:
        d->year = (uint16_t)((d->year >= 2099u) ? 2026u : d->year + 1u);
        break;
    case ROW_MONTH:
        d->month = (uint8_t)((d->month >= 12u) ? 1u : d->month + 1u);
        break;
    case ROW_DAY:
        d->day = (uint8_t)((d->day >= 28u) ? 1u : d->day + 1u);
        break;
    case ROW_REMIND:
        d->remind = (d->remind == 0u) ? 5u : (d->remind == 5u ? 10u : 0u);
        break;
    case ROW_REPEAT:
        d->repeat = (uint8_t)((d->repeat + 1u) % 3u);
        break;
    case ROW_ALARM:
        d->alarm = d->alarm != 0u ? 0u : 1u;
        break;
    case ROW_SAVE:
        save_schedule(d);
        tt_ui_goto(TT_PAGE_TEST);
        return;
    default:
        return;
    }
    refresh_detail();
}

int32_t tt_form_on_signal(uint32_t page, uint32_t event, uint32_t payload)
{
    (void)page;
    (void)event;
    (void)payload;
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
    void *prev;
    void *row;
    uint32_t i;

    static const char *const titles[ROW_SAVE] = {
        "名称", "地点", "开始", "结束", "年", "月", "日", "提醒", "重复", "闹钟提醒",
    };
    static const char *const values[ROW_SAVE] = {
        "点击输入", "点击输入", "+1 分钟", "+1 分钟",
        "+1 年", "+1 月", "+1 天", "切换", "切换", "切换",
    };

    (void)page;
    (void)start_data;

    s_root = (void *)(uintptr_t)root;
    if (root == 0) return -1;

    (void)title_create(s_root, "新增日程", 0u, 0, 0);
    content = content_create(s_root);
    if (content == 0) return -1;
    set_size(content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);

    tt_ui_set_handler(on_form_row);
    prev = 0;
    for (i = 0; i < ROW_SAVE; i++) {
        row = tt_ui_row(content, titles[i], values[i], i);
        if (row == 0) continue;
        if (prev != 0) align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
        else align_to(row, content, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);
        prev = row;
    }

    row = tt_ui_row(content, "保存", "写入本地存储", ROW_SAVE);
    if (row != 0) {
        if (prev != 0) align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP + 6);
        prev = row;
    }

    s_detail = tt_ui_label(content, "");
    if (s_detail != 0 && prev != 0) {
        align_to(s_detail, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_LABEL_GAP + 6);
    }
    refresh_detail();
    return 0;
}

int32_t tt_form_on_resume(uint32_t page)
{
    (void)page;
    refresh_detail();
    return 0;
}

int32_t tt_form_on_pause(uint32_t page)
{
    (void)page;
    return 0;
}

int32_t tt_form_on_destroy(uint32_t page)
{
    (void)page;
    return 0;
}

int32_t tt_form_on_ui_destroy(uint32_t page)
{
    (void)page;
    s_root = 0;
    s_detail = 0;
    return 0;
}
