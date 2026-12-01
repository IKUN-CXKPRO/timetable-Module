/*
 * ui.c — 页面共用工具
 */
#include <stdint.h>

#include "firmware.h"
#include "layout.h"
#include "timetable.h"
#include "ui.h"

typedef void *(*row_create_fn)(void *parent, const char *title, const char *value, uint8_t trailing);
typedef void *(*label_create_fn)(void *parent);
typedef void (*label_set_text_fn)(void *label, const char *text);
typedef void (*page_goto_fn)(uint32_t key, uint32_t start_data, uint32_t param, uint32_t cb);
typedef uint32_t (*add_event_fn)(void *obj, void *cb, uint32_t code, uint32_t user_data);
typedef uint32_t (*event_get_fn)(uint32_t event);

static tt_row_handler s_handler;
static tt_row_handler s_long_handler;
static uint8_t s_long_fired;

static tt_schedule s_draft;
static int s_edit_index = -1;
static char s_orig_title[TT_NAME_MAX];
static uint32_t s_orig_start;
static int s_dt_is_end;
static uint16_t *s_home_y;
static uint8_t *s_home_m;
static uint8_t *s_home_d;

static char *s_kbd_buffer;
static uint32_t s_kbd_capacity;
static tt_course s_detail_course;
static const tt_course_table *s_detail_tbl;

uint32_t tt_ui_event_code(uint32_t event)
{
    if (event == 0u) return 0u;
#if defined(FW_EVENT_CODE_FN)
    return ((event_get_fn)(uintptr_t)FW_EVENT_CODE_FN)(event);
#elif FW_LV_EVENT_GET_CODE != 0
    return ((event_get_fn)(uintptr_t)FW_LV_EVENT_GET_CODE)(event);
#else
    return *(const uint16_t *)((const uint8_t *)(uintptr_t)event + 8u);
#endif
}

uint32_t tt_ui_event_user_data(uint32_t event)
{
    if (event == 0u) return 0u;
#if defined(FW_EVENT_USER_DATA_FN)
    return ((event_get_fn)(uintptr_t)FW_EVENT_USER_DATA_FN)(event);
#elif FW_LV_EVENT_GET_USER_DATA != 0
    return ((event_get_fn)(uintptr_t)FW_LV_EVENT_GET_USER_DATA)(event);
#else
    return *(const uint32_t *)((const uint8_t *)(uintptr_t)event + 0x0Cu);
#endif
}

static uint32_t on_row_event(uint32_t event)
{
    uint32_t code = tt_ui_event_code(event);
    uint32_t udata = tt_ui_event_user_data(event);

    if (code == FW_EVENT_LONG_PRESSED) {
        if (s_long_handler != 0) {
            s_long_fired = 1u;
            s_long_handler(udata);
        }
        return 0;
    }
    if (code == FW_EVENT_CLICKED) {
        if (s_long_fired != 0u) {
            s_long_fired = 0u;
            return 0;
        }
        if (s_handler != 0) {
            s_handler(udata);
        }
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

void tt_ui_back(void)
{
#if defined(FW_O66_PAGE_SYSTEM_BACK) && FW_O66_PAGE_SYSTEM_BACK != 0
    typedef int (*sys_back_fn)(void *, void *);
    uint32_t event[4] = { 0u, 0u, 0u, 0x48u };
    ((sys_back_fn)(uintptr_t)FW_O66_PAGE_SYSTEM_BACK)(0, event);
#else
    typedef int32_t (*page_back_fn)(void);
    const page_back_fn back = (page_back_fn)(uintptr_t)FW_PAGE_BACK;
    if (back != 0) back();
#endif
}

void tt_ui_set_handler(tt_row_handler handler)
{
    s_handler = handler;
    s_long_handler = 0;
    s_long_fired = 0u;
}

void tt_ui_set_long_handler(tt_row_handler handler)
{
    s_long_handler = handler;
    s_long_fired = 0u;
}

void *tt_ui_content_create(void *root)
{
    if (root == 0) return 0;
#if defined(FW_USE_OBJ_CONTENT) && FW_USE_OBJ_CONTENT
    {
        typedef void *(*obj_create_fn)(void *parent);
        typedef void (*remove_styles_fn)(void *obj);
        typedef void (*pad_fn)(void *obj, int32_t val, uint32_t sel);
        typedef void (*scrollbar_fn)(void *obj, uint32_t mode);
        obj_create_fn obj_create = (obj_create_fn)(uintptr_t)FW_LV_OBJ_CREATE;
        remove_styles_fn remove_styles = (remove_styles_fn)(uintptr_t)FW_LV_OBJECT_REMOVE_STYLES;
        pad_fn pad_top = (pad_fn)(uintptr_t)FW_LV_OBJECT_PAD_TOP;
        pad_fn pad_bottom = (pad_fn)(uintptr_t)FW_LV_OBJECT_PAD_BOTTOM;
        scrollbar_fn set_bar = (scrollbar_fn)(uintptr_t)FW_LV_OBJ_SET_SCROLLBAR_MODE;
        void *c = obj_create(root);
        if (c == 0) return 0;
        if (remove_styles != 0) remove_styles(c);
        if (pad_top != 0) pad_top(c, TT_CARD_TOP, 0u);
        if (pad_bottom != 0) pad_bottom(c, 32, 0u);
        if (set_bar != 0) set_bar(c, FW_SCROLLBAR_OFF);
#ifdef FW_CONTENT_PREPARE
        FW_CONTENT_PREPARE(c);
#endif
        return c;
    }
#else
    {
        typedef void *(*content_create_fn)(void *root);
        return ((content_create_fn)(uintptr_t)FW_LVX_PAGE_CONTENT_CREATE)(root);
    }
#endif
}

void *tt_ui_row(void *parent, const char *title, const char *value, uint32_t index)
{
    const add_event_fn add_event = (add_event_fn)(uintptr_t)FW_LV_OBJ_ADD_EVENT_CB;
    void *row = 0;

    if (parent == 0) return 0;
#if defined(FW_USE_LIST_ITEM_ROW) && FW_USE_LIST_ITEM_ROW
    {
        typedef void *(*item_create_fn)(void *parent);
        typedef void (*set_size_fn)(void *obj, int32_t w, int32_t h);
        typedef void *(*add_content_fn)(void *item, const void *icon, const char *primary,
                                        const char *secondary, int32_t badge,
                                        uint8_t selected, uint8_t trailing);
        item_create_fn item_create = (item_create_fn)(uintptr_t)FW_LVX_LIST_ITEM_CREATE;
        set_size_fn set_size = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
        add_content_fn add_content = (add_content_fn)(uintptr_t)FW_LVX_LIST_ITEM_ADD_CONTENT;
        row = item_create(parent);
        if (row != 0) {
            set_size(row, TT_ROW_WIDTH, (value != 0) ? TT_ROW_HEIGHT : TT_ROW_HEIGHT_COMPACT);
            (void)add_content(row, 0, title, value, 0, 0u, 0u);
            if (add_event != 0) {
                void *pri = *(void *const *)((const uint8_t *)row + FW_LVX_LIST_PRIMARY_OFFSET);
                void *sec = *(void *const *)((const uint8_t *)row + FW_LVX_LIST_SECONDARY_OFFSET);
                if (pri != 0 && pri != row) {
                    (void)add_event(pri, (void *)on_row_event, FW_EVENT_CLICKED, index);
                    (void)add_event(pri, (void *)on_row_event, FW_EVENT_LONG_PRESSED, index);
                }
                if (sec != 0 && sec != row && sec != pri) {
                    (void)add_event(sec, (void *)on_row_event, FW_EVENT_CLICKED, index);
                    (void)add_event(sec, (void *)on_row_event, FW_EVENT_LONG_PRESSED, index);
                }
            }
        }
    }
#else
    {
        const row_create_fn row_create = (row_create_fn)(uintptr_t)FW_LVX_LIST_ROW_CREATE;
        row = row_create(parent, title, value, 0u);
    }
#endif
#ifdef FW_ROW_PREPARE
    if (row != 0) FW_ROW_PREPARE(row);
#endif
    if (row != 0 && add_event != 0) {
        (void)add_event(row, (void *)on_row_event, FW_EVENT_CLICKED, index);
        (void)add_event(row, (void *)on_row_event, FW_EVENT_LONG_PRESSED, index);
    }
    return row;
}

/* 从系统样式表里按行高挑一个中文字体 */
typedef void *(*style_get_font_fn)(uint32_t style);
typedef void *(*set_text_font_fn)(void *obj, void *face, uint32_t sel);

#define CN_STYLE_BASE UINT32_C(0x2010CD00)
#define CN_STYLE_STEP UINT32_C(0x0C)
#define CN_STYLE_COUNT 130u

static void *s_font_cache[4];
static int s_font_probed;

static int face_line_height(void *face)
{
    const uint8_t *p = (const uint8_t *)face;
    int lh = *(const int16_t *)(const void *)(p + 12);
    if (lh < 6 || lh > 200) {
        lh = *(const int16_t *)(const void *)(p + 8);
    }
    if (lh < 6 || lh > 200) return 0;
    return lh;
}

void *tt_ui_font_for(int want_px)
{
#if defined(FW_FONT_FOR)
    return ((void *(*)(int))(uintptr_t)FW_FONT_FOR)(want_px);
#else
    const style_get_font_fn get_font = (style_get_font_fn)(uintptr_t)FW_STYLE_GET_TEXT_FONT;
    void *best = 0;
    int best_diff = 1000;
    uint32_t i;

    if (want_px <= 0) return 0;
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
#endif
}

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
    if (label != 0 && text != 0 && label_has_cjk(text)) {
        tt_ui_apply_font(label, 20);
    }
    return label;
}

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

void tt_ui_edit_new(void)
{
    s_edit_index = -1;
    s_orig_title[0] = '\0';
    s_orig_start = 0u;
    tt_schedule_preset(&s_draft);
}

void tt_ui_edit_open(int index, const tt_schedule *item, uint32_t orig_cal_start)
{
    uint32_t i = 0;
    s_edit_index = index;
    if (item != 0) {
        s_draft = *item;
        while (i + 1u < TT_NAME_MAX && item->name[i] != '\0') {
            s_orig_title[i] = item->name[i];
            i++;
        }
    }
    s_orig_title[i] = '\0';
    s_orig_start = orig_cal_start;
}

int tt_ui_edit_index(void) { return s_edit_index; }
const char *tt_ui_orig_title(void) { return s_orig_title; }
uint32_t tt_ui_orig_start(void) { return s_orig_start; }

void tt_ui_datetime_open(int is_end) { s_dt_is_end = is_end; s_home_y = 0; s_home_m = 0; s_home_d = 0; }
int tt_ui_datetime_is_end(void) { return s_dt_is_end; }

void tt_ui_home_date_open(uint16_t *py, uint8_t *pm, uint8_t *pd)
{
    s_dt_is_end = 2;
    s_home_y = py;
    s_home_m = pm;
    s_home_d = pd;
}

int tt_ui_date_targets(uint16_t **py, uint8_t **pm, uint8_t **pd)
{
    if (s_dt_is_end == 2 && s_home_y != 0 && s_home_m != 0 && s_home_d != 0) {
        *py = s_home_y; *pm = s_home_m; *pd = s_home_d;
        return 1;
    }
    if (s_dt_is_end == 1) {
        *py = &s_draft.end_year; *pm = &s_draft.end_month; *pd = &s_draft.end_day;
        return 0;
    }
    *py = &s_draft.start_year; *pm = &s_draft.start_month; *pd = &s_draft.start_day;
    return 0;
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

static int append_u(char *buf, int at, uint32_t v, int min_digits)
{
    char tmp[8];
    int k = 0;
    if (v == 0u) tmp[k++] = '0';
    while (v > 0u && k < 7) { tmp[k++] = (char)('0' + v % 10u); v /= 10u; }
    while (k < min_digits && k < 7) tmp[k++] = '0';
    while (k > 0) buf[at++] = tmp[--k];
    return at;
}

static int append_s(char *buf, int at, const char *s)
{
    while (*s != '\0' && at < 30) buf[at++] = *s++;
    return at;
}

const char *tt_ui_date_text(uint32_t year, uint32_t month, uint32_t day)
{
    static char s_buf[14];
    int at = 0;
    at = append_u(s_buf, at, year, 4);
    s_buf[at++] = '/';
    at = append_u(s_buf, at, month, 2);
    s_buf[at++] = '/';
    at = append_u(s_buf, at, day, 2);
    s_buf[at] = '\0';
    return s_buf;
}

const char *tt_ui_datetime_text(uint16_t y, uint8_t m, uint8_t d,
                                uint8_t hh, uint8_t mm, uint8_t all_day)
{
    static char s_buf[24];
    int at = 0;
    at = append_s(s_buf, at, tt_ui_date_text(y, m, d));
    if (all_day == 0u) {
        char hm[8];
        s_buf[at++] = ' ';
        tt_ui_time_text(hm, hh, mm);
        at = append_s(s_buf, at, hm);
    }
    s_buf[at] = '\0';
    return s_buf;
}

const char *tt_ui_event_type_text(uint8_t event_type)
{
    switch (event_type) {
    case TT_EVT_BIRTHDAY: return "生日";
    case TT_EVT_ANNIVERSARY: return "纪念日";
    case TT_EVT_COUNTDOWN: return "倒数日";
    default: return "日程";
    }
}

const char *tt_ui_repeat_summary(const tt_schedule *d)
{
    static char s_buf[24];
    static const char *const units[4] = { "天", "周", "月", "年" };
    int at = 0;
    if (d == 0) return "永不";
    switch (d->repeat_type) {
    case TT_RPT_DAILY: return "每天";
    case TT_RPT_WEEKLY: return "每周";
    case TT_RPT_MONTHLY: return "每月";
    case TT_RPT_YEARLY: return "每年";
    case TT_RPT_CUSTOM:
        at = append_s(s_buf, at, "每");
        at = append_u(s_buf, at, d->repeat_interval ? d->repeat_interval : 1u, 1);
        at = append_s(s_buf, at, units[d->repeat_freq < 4u ? d->repeat_freq : 0u]);
        s_buf[at] = '\0';
        return s_buf;
    default:
        return "永不";
    }
}

const char *tt_ui_remind_summary(const tt_schedule *d)
{
    static char s_buf[24];
    int at = 0;
    uint32_t m;
    if (d == 0 || d->remind_enabled == 0u) return "关闭";
    m = d->remind_min;
    if (m == 0u) return "开始时";
    if (m == 10080u) return "1周前";
    if (m >= 1440u && (m % 1440u) == 0u) {
        at = append_u(s_buf, at, m / 1440u, 1);
        at = append_s(s_buf, at, "天前");
    } else if (m >= 60u && (m % 60u) == 0u) {
        at = append_u(s_buf, at, m / 60u, 1);
        at = append_s(s_buf, at, "小时前");
    } else {
        at = append_u(s_buf, at, m, 1);
        at = append_s(s_buf, at, "分钟前");
    }
    s_buf[at] = '\0';
    return s_buf;
}

const char *tt_ui_switch_text(uint8_t on)
{
    return on != 0u ? "开" : "关";
}

void tt_ui_keyboard_open(char *buffer, uint32_t capacity)
{
    s_kbd_buffer = buffer;
    s_kbd_capacity = capacity;
}

char *tt_ui_keyboard_buffer(void) { return s_kbd_buffer; }
uint32_t tt_ui_keyboard_capacity(void) { return s_kbd_capacity; }

void tt_ui_highlight_card(void *obj)
{
    if (obj == 0) return;
#if defined(FW_USE_LIST_ITEM_ROW) && FW_USE_LIST_ITEM_ROW
    {
        typedef void (*set_prop_fn)(void *obj, uint32_t prop, uint32_t val, uint32_t sel);
        set_prop_fn set_prop = (set_prop_fn)(uintptr_t)FW_LV_OBJ_SET_LOCAL_STYLE_PROP;
        if (set_prop != 0) {
            set_prop(obj, 0x1Cu, UINT32_C(0x1D4ED8), 0u);
            set_prop(obj, 0x1Du, 255u, 0u);
        }
    }
#else
    {
        typedef void *(*style_color_fn)(void *obj, uint32_t rgb, uint32_t a);
        style_color_fn set_color = (style_color_fn)(uintptr_t)FW_LVX_OBJ_STYLE_COLOR;
        if (set_color != 0) {
            (void)set_color(obj, UINT32_C(0x1D4ED8), 0u);
        }
    }
#endif
}

void tt_ui_course_detail_open(const tt_course *cr, const tt_course_table *tbl)
{
    if (cr != 0) s_detail_course = *cr;
    s_detail_tbl = tbl;
}

const tt_course *tt_ui_course_detail_course(void) { return &s_detail_course; }
const tt_course_table *tt_ui_course_detail_table(void) { return s_detail_tbl; }

void tt_ui_stop_timers(void)
{
    extern void tt_home_stop_timer(void),tt_settings_stop_timer(void);
    extern void tt_form_stop_timer(void),tt_kbd_stop_timer(void);
    tt_home_stop_timer();tt_settings_stop_timer();tt_form_stop_timer();tt_kbd_stop_timer();
    tt_sync_ui_stop_timer();
    tt_datetime_stop_timers();
    tt_options_stop_timer();
}
