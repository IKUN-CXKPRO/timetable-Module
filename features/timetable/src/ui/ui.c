/*
 * ui.c — 页面共用工具
 */
#include <stdint.h>

#include "firmware.h"
#include "timetable.h"
#include "ui.h"

typedef void *(*row_create_fn)(void *parent, const char *title, const char *value, uint8_t trailing);
typedef void *(*label_create_fn)(void *parent);
typedef void (*label_set_text_fn)(void *label, const char *text);
typedef void (*page_goto_fn)(uint32_t key, uint32_t start_data, uint32_t param, uint32_t cb);
typedef uint32_t (*add_event_fn)(void *obj, void *cb, uint32_t code, uint32_t user_data);
typedef uint32_t (*event_get_fn)(uint32_t event);

static tt_row_handler s_handler;
static tt_schedule s_draft;
static char *s_kbd_buffer;
static uint32_t s_kbd_capacity;

static uint32_t on_row_event(uint32_t event)
{
    const event_get_fn get_code = (event_get_fn)(uintptr_t)FW_LV_EVENT_GET_CODE;
    const event_get_fn get_user_data = (event_get_fn)(uintptr_t)FW_LV_EVENT_GET_USER_DATA;
    if (get_code(event) != FW_EVENT_CLICKED) {
        return 0;
    }
    if (s_handler != 0) {
        s_handler(get_user_data(event));
    }
    return 0;
}

void tt_ui_goto(uint32_t page_index)
{
    const page_goto_fn goto_page = (page_goto_fn)(uintptr_t)FW_PAGE_GOTO;
    uint32_t app_id = tt_registered_app_id();
    if (app_id == 0u) return;
    (void)goto_page((app_id << 16) | (page_index & 0xFFFFu), 0u, 0u, 0u);
}

void tt_ui_set_handler(tt_row_handler handler)
{
    s_handler = handler;
}

void *tt_ui_row(void *parent, const char *title, const char *value, uint32_t index)
{
    const row_create_fn row_create = (row_create_fn)(uintptr_t)FW_LVX_LIST_ROW_CREATE;
    const add_event_fn add_event = (add_event_fn)(uintptr_t)FW_LV_OBJ_ADD_EVENT_CB;
    void *row;

    if (parent == 0) return 0;
    row = row_create(parent, title, value, 0u);
    if (row != 0 && add_event != 0) {
        (void)add_event(row, (void *)on_row_event, FW_EVENT_CLICKED, index);
    }
    return row;
}

void *tt_ui_label(void *parent, const char *text)
{
    const label_create_fn label_create = (label_create_fn)(uintptr_t)FW_LVX_LABEL_CREATE;
    const label_set_text_fn label_set = (label_set_text_fn)(uintptr_t)FW_LVX_LABEL_SET_TEXT;
    void *label;

    if (parent == 0) return 0;
    label = label_create(parent);
    if (label != 0 && label_set != 0) {
        label_set(label, text);
    }
    return label;
}

void tt_ui_label_set(void *label, const char *text)
{
    const label_set_text_fn label_set = (label_set_text_fn)(uintptr_t)FW_LVX_LABEL_SET_TEXT;
    if (label != 0 && label_set != 0) {
        label_set(label, text);
    }
}

tt_schedule *tt_ui_draft(void)
{
    return &s_draft;
}

void tt_ui_time_text(char *buf, uint32_t hour, uint32_t minute)
{
    buf[0] = (char)('0' + ((hour / 10u) % 10u));
    buf[1] = (char)('0' + (hour % 10u));
    buf[2] = ':';
    buf[3] = (char)('0' + ((minute / 10u) % 10u));
    buf[4] = (char)('0' + (minute % 10u));
    buf[5] = '\0';
}

const char *tt_ui_remind_text(uint8_t remind)
{
    if (remind == 5u) return "提前5分";
    if (remind == 10u) return "提前10分";
    return "开始时";
}

const char *tt_ui_repeat_text(uint8_t repeat)
{
    if (repeat == 1u) return "每天";
    if (repeat == 2u) return "工作日";
    return "不重复";
}

const char *tt_ui_alarm_text(uint8_t alarm)
{
    return alarm != 0u ? "开" : "关";
}

void tt_ui_keyboard_open(char *buffer, uint32_t capacity)
{
    s_kbd_buffer = buffer;
    s_kbd_capacity = capacity;
}

char *tt_ui_keyboard_buffer(void)
{
    return s_kbd_buffer;
}

uint32_t tt_ui_keyboard_capacity(void)
{
    return s_kbd_capacity;
}
