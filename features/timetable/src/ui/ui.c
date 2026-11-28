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

/* 从系统样式表里按行高挑一个中文字体。
 *
 * 固件的中文字体是 freetype 在开机时按字号建好、挂在 lv_style_t 上的，
 * 没有静态 lv_font_t 可直接用。这里遍历 0x2010CD00 起、步长 0x0C 的样式数组
 * （Chaos 在同一固件上确认过这是可读样式区），用 style_get_text_font 取 face，
 * 再按 lv_font_t.line_height 挑最接近目标字号的一个。
 */
typedef void *(*style_get_font_fn)(uint32_t style);
typedef void *(*set_text_font_fn)(void *obj, void *face, uint32_t sel);

#define CN_STYLE_BASE UINT32_C(0x2010CD00)
#define CN_STYLE_STEP UINT32_C(0x0C)
#define CN_STYLE_COUNT 130u

static void *s_font_cache[4];   /* 0: 小 1: 中 2: 大 3: 已探测标记 */
static int s_font_probed;

static int face_line_height(void *face)
{
    const uint8_t *p = (const uint8_t *)face;
    int lh = *(const int16_t *)(const void *)(p + 12);   /* LVGL v9: dsc 之后 */
    if (lh < 6 || lh > 200) {
        lh = *(const int16_t *)(const void *)(p + 8);    /* v8 布局兜底 */
    }
    if (lh < 6 || lh > 200) return 0;
    return lh;
}

void *tt_ui_font_for(int want_px)
{
    const style_get_font_fn get_font = (style_get_font_fn)(uintptr_t)FW_STYLE_GET_TEXT_FONT;
    void *best = 0;
    int best_diff = 1000;
    uint32_t i;

    if (want_px <= 0) return 0;
    /* 先读一个 Chaos 在 043 真机上验证过的样式。取不到说明固件不匹配，
     * 这时直接放弃，绝不盲遍历 130 条样式（踩到野指针就是崩）。 */
    if (get_font(FW_STYLE_CLOCK_FACE) == 0) return 0;
    for (i = 0; i < CN_STYLE_COUNT; i++) {
        void *face = get_font(CN_STYLE_BASE + i * CN_STYLE_STEP);
        int lh;
        int diff;
        if (face == 0) continue;
        lh = face_line_height(face);
        if (lh == 0) continue;
        diff = (lh > want_px) ? (lh - want_px) : (want_px - lh);
        if (diff < best_diff) {
            best_diff = diff;
            best = face;
        }
    }
    return best;
}

/* 给对象套上中文（含字形）的字体；拿不到就保持原样，不写野指针 */
void tt_ui_apply_font(void *obj, int want_px)
{
    const set_text_font_fn set_font = (set_text_font_fn)(uintptr_t)FW_OBJ_SET_STYLE_TEXT_FONT;
    void *face;

    if (obj == 0 || want_px <= 0) return;
    if (!s_font_probed) {
        s_font_probed = 1;
        s_font_cache[0] = tt_ui_font_for(18);
        s_font_cache[1] = tt_ui_font_for(22);
        s_font_cache[2] = tt_ui_font_for(32);
    }
    face = s_font_cache[want_px <= 20 ? 0 : (want_px <= 26 ? 1 : 2)];
    if (face == 0) face = tt_ui_font_for(want_px);
    if (face != 0 && set_font != 0) (void)set_font(obj, face, 0u);
}

static int label_has_cjk(const char *s)
{
    while (*s != '\0') {
        if ((uint8_t)*s >= 0x80u) return 1;
        s++;
    }
    return 0;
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
    /* 固件默认字体只有 ASCII（MONTSERRAT_14），中文必须换成系统样式里的字体，
     * 否则整串变成方框。 */
    if (label != 0 && text != 0 && label_has_cjk(text)) {
        tt_ui_apply_font(label, 20);
    }
    return label;
}

/* 建一个带中文字形的标签 */
void *tt_ui_label_cn(void *parent, const char *text, int px)
{
    void *label = tt_ui_label(parent, text);
    if (label != 0) tt_ui_apply_font(label, px);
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

const char *tt_ui_date_text(uint32_t year, uint32_t month, uint32_t day)
{
    static char s_buf[12];
    int at = 0;
    uint32_t v[3];
    int i;

    v[0] = year; v[1] = month; v[2] = day;
    for (i = 0; i < 3; i++) {
        uint32_t n = v[i];
        char tmp[6];
        int k = 0;
        if (n == 0) tmp[k++] = '0';
        while (n > 0) { tmp[k++] = (char)('0' + n % 10u); n /= 10u; }
        if (i > 0 && k < 2) tmp[k++] = '0';
        while (k > 0) s_buf[at++] = tmp[--k];
        if (i < 2) s_buf[at++] = '-';
    }
    s_buf[at] = '\0';
    return s_buf;
}
