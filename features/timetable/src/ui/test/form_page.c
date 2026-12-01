/*
 * form_page.c — 创建 / 编辑日程页面
 *
 * - 去掉「类型」，固定为日程
 * - 每项卡片副标题实时显示当前设置值（切换开关或子页返回后自动刷新）
 * - 创建时若未初始化则先读取系统时间作为基准
 */
#include <stdint.h>

#include "firmware.h"
#include "calendar_store.h"
#include "layout.h"
#include "schedule_store.h"
#include "ui.h"
#include "notification.h"

#define ROW_NAME       0u
#define ROW_ALLDAY     1u
#define ROW_START_DATE 2u
#define ROW_START_TIME 3u
#define ROW_END_DATE   4u
#define ROW_END_TIME   5u
#define ROW_REPEAT     6u
#define ROW_REMIND     7u
#define ROW_ALARM      8u
#define ROW_COUNTDOWN  9u
#define ROW_PLACE      10u
#define ROW_NOTE       11u
#define ROW_SAVE       12u
#define ROW_DELETE     13u

typedef void *(*title_create_fn)(void *root, const char *text, uint32_t flags, void *cb, void *user);
typedef void (*obj_delete_fn)(void *obj);
typedef void (*set_size_fn)(void *obj, int32_t w, int32_t h);
typedef void (*align_fn)(void *obj, uint32_t align, int32_t x, int32_t y);
typedef void (*align_to_fn)(void *obj, void *base, uint32_t align, int32_t x, int32_t y);
typedef void *(*timer_create_fn)(void *cb, uint32_t period_ms, uint32_t user_data);
typedef int32_t (*page_back_fn)(void);

static void *s_root;
static void *s_content;
static void *s_timer;
static uint32_t s_dirty;
static uint32_t s_pending_action; /* 1=save, 2=delete */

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
    for(unsigned j=0;j<sizeof(it->options);j++)((uint8_t *)&it->options)[j]=0;
    it->has_options=1;
    it->options.reminder_on=d->remind_enabled;
    it->options.count=1;it->options.times[0]=d->remind_min;
    it->options.alarm_on=d->alarm;it->options.countdown_on=d->countdown;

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

static void on_form_row(uint32_t index)
{
    tt_schedule *d = tt_ui_draft();

    switch (index) {
    case ROW_NAME:
        tt_ui_keyboard_open(d->name, TT_NAME_MAX);
        tt_ui_goto(TT_PAGE_KEYBOARD);
        return;
    case ROW_ALLDAY:
        d->all_day = d->all_day ? 0u : 1u;
        s_dirty = 1u;
        return;
    case ROW_START_DATE:
        tt_ui_datetime_open(0);
        tt_ui_goto(TT_PAGE_DATE);
        return;
    case ROW_START_TIME:
        if (!d->all_day) {
            tt_ui_datetime_open(0);
            tt_ui_goto(TT_PAGE_DATETIME);
        }
        return;
    case ROW_END_DATE:
        tt_ui_datetime_open(1);
        tt_ui_goto(TT_PAGE_DATE);
        return;
    case ROW_END_TIME:
        if (!d->all_day) {
            tt_ui_datetime_open(1);
            tt_ui_goto(TT_PAGE_DATETIME);
        }
        return;
    case ROW_REPEAT:
        tt_ui_goto(TT_PAGE_REPEAT);
        return;
    case ROW_REMIND:
        tt_ui_goto(TT_PAGE_REMIND);
        return;
    case ROW_ALARM:
        d->alarm = d->alarm ? 0u : 1u;
        s_dirty = 1u;
        return;
    case ROW_COUNTDOWN:
        d->countdown = d->countdown ? 0u : 1u;
        s_dirty = 1u;
        return;
    case ROW_PLACE:
        tt_ui_keyboard_open(d->place, TT_PLACE_MAX);
        tt_ui_goto(TT_PAGE_KEYBOARD);
        return;
    case ROW_NOTE:
        tt_ui_keyboard_open(d->note, TT_NOTE_MAX);
        tt_ui_goto(TT_PAGE_KEYBOARD);
        return;
    case ROW_SAVE:
        s_pending_action = 1u;
        return;
    case ROW_DELETE:
        s_pending_action = 2u;
        return;
    default:
        return;
    }
}

static void build_form_content(void *content)
{
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    align_to_fn align_to = (align_to_fn)(uintptr_t)FW_LV_OBJ_ALIGN_TO;
    tt_schedule *d = tt_ui_draft();
    void *prev = 0;
    void *row;
    char stime[8];
    char etime[8];
    const char *sub;
    int is_edit = (tt_ui_edit_index() >= 0);
    uint32_t i;

    static const char *const titles[ROW_SAVE] = {
        "标题", "全天事件", "开始日期", "开始时间", "结束日期", "结束时间",
        "重复", "提醒", "闹钟提醒", "倒计时提醒", "地点", "备注"
    };

    tt_ui_time_text(stime, d->start_hour, d->start_min);
    tt_ui_time_text(etime, d->end_hour, d->end_min);

    tt_ui_set_handler(on_form_row);
    for (i = 0; i < ROW_SAVE; i++) {
        switch (i) {
        case ROW_NAME:       sub = d->name[0] ? d->name : "点击输入"; break;
        case ROW_ALLDAY:     sub = tt_ui_switch_text(d->all_day); break;
        case ROW_START_DATE: sub = tt_ui_date_text(d->start_year, d->start_month, d->start_day); break;
        case ROW_START_TIME: sub = d->all_day ? "全天" : stime; break;
        case ROW_END_DATE:   sub = tt_ui_date_text(d->end_year, d->end_month, d->end_day); break;
        case ROW_END_TIME:   sub = d->all_day ? "全天" : etime; break;
        case ROW_REPEAT:     sub = tt_ui_repeat_summary(d); break;
        case ROW_REMIND:     sub = tt_ui_remind_summary(d); break;
        case ROW_ALARM:      sub = tt_ui_switch_text(d->alarm); break;
        case ROW_COUNTDOWN:  sub = tt_ui_switch_text(d->countdown); break;
        case ROW_PLACE:      sub = d->place[0] ? d->place : "点击输入"; break;
        case ROW_NOTE:       sub = d->note[0] ? d->note : "点击输入"; break;
        default:             sub = ""; break;
        }
        row = tt_ui_row(content, titles[i], sub, i);
        if (row == 0) continue;
        if (prev != 0) align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
        else align(row, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);
        prev = row;
    }

    row = tt_ui_row(content, "保存", is_edit ? "更新日程并同步日历" : "写入本地并同步日历", ROW_SAVE);
    if (row != 0) {
        if (prev != 0) align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP + 6);
        prev = row;
    }

    if (is_edit) {
        row = tt_ui_row(content, "删除", "从本地与系统日历移除", ROW_DELETE);
        if (row != 0 && prev != 0) {
            align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
        }
    }
}

static void rebuild_content(void)
{
    obj_delete_fn obj_del = (obj_delete_fn)(uintptr_t)FW_LVX_OBJECT_DELETE;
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
    build_form_content(s_content);
}

static void form_timer_cb(void *timer)
{
    (void)timer;
    if (s_pending_action == 1u) {
        s_pending_action = 0u;
        save_schedule(tt_ui_draft());
        tt_ui_back();
        return;
    }
    if (s_pending_action == 2u) {
        s_pending_action = 0u;
        delete_schedule();
        tt_ui_back();
        return;
    }
    if (!s_dirty || s_root == 0) return;
    s_dirty = 0u;
    rebuild_content();
}

int32_t tt_form_on_signal(uint32_t page, uint32_t event, uint32_t payload)
{
    (void)page; (void)event; (void)payload;
    return 0;
}

int32_t tt_form_on_create(uint32_t page, uint32_t root, uint32_t start_data)
{
    title_create_fn title_create = (title_create_fn)(uintptr_t)FW_LVX_PAGE_TITLE_CREATE;
    set_size_fn set_size = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    timer_create_fn timer_create = (timer_create_fn)(uintptr_t)FW_LV_TIMER_CREATE;
    tt_schedule *d = tt_ui_draft();
    int is_edit = (tt_ui_edit_index() >= 0);

    (void)page; (void)start_data;
    s_root = (void *)(uintptr_t)root;
    if (root == 0u) return -1;

    /* 兜底：若草稿日期为 0，读取系统当前时间初始化 */
    if (d->start_year == 0u) tt_schedule_preset(d);

    s_dirty = 0u;
    (void)title_create(s_root, is_edit ? "编辑日程" : "创建日程", 0u, 0, 0);
    s_content = tt_ui_content_create(s_root);
    if (s_content == 0) return -1;
    set_size(s_content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(s_content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);
    build_form_content(s_content);

    if (s_timer == 0 && timer_create != 0) {
        s_timer = timer_create((void *)form_timer_cb, 20u, 0u);
    }
    return 0;
}

int32_t tt_form_on_resume(uint32_t page)
{
    (void)page;
    rebuild_content();
    return 0;
}

int32_t tt_form_on_pause(uint32_t page) {
    (void)page;
    if(s_pending_action){s_pending_action=0;tt_notify_calendar_write_cancelled();}
    return 0;
}
int32_t tt_form_on_destroy(uint32_t page) { (void)page; return 0; }

int32_t tt_form_on_ui_destroy(uint32_t page)
{
    (void)tt_form_on_pause(page);
    s_root = 0;
    s_content = 0;
    s_dirty = 0u;
    return 0;
}

void tt_form_stop_timer(void)
{
#ifdef FW_LV_TIMER_DELETE
    if(s_timer)((void (*)(void *))(uintptr_t)FW_LV_TIMER_DELETE)(s_timer);
    s_timer=0;
#endif
}
