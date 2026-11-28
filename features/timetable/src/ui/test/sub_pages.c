/*
 * sub_pages.c — 表单二级设置页：
 *   - TT_PAGE_DATETIME：Chaos 同款 zoom_picker 时/分滚轮（开始时间 / 结束时间）
 *   - TT_PAGE_DATE：Chaos 同款 zoom_picker 月/日滚轮（开始日期 / 结束日期）
 *   - TT_PAGE_REPEAT：重复规则（顶部卡片显示当前值 + 选项列表）
 *   - TT_PAGE_REMIND：提醒设置（顶部卡片显示当前值 + 预设与自定义）
 */
#include <stdint.h>

#include "firmware.h"
#include "layout.h"
#include "schedule_store.h"
#include "ui.h"

typedef void *(*title_create_fn)(void *root, const char *text, uint32_t flags, void *cb, void *user);
typedef void (*obj_delete_fn)(void *obj);
typedef void (*set_size_fn)(void *obj, int32_t w, int32_t h);
typedef void (*set_width_fn)(void *obj, int32_t w);
typedef void (*align_fn)(void *obj, uint32_t align, int32_t x, int32_t y);
typedef void (*align_to_fn)(void *obj, void *base, uint32_t align, int32_t x, int32_t y);
typedef void *(*label_create_fn)(void *parent);
typedef void (*label_set_fn)(void *label, const char *text);
typedef void *(*style_get_font_fn)(uint32_t style);
typedef void (*set_text_font_fn)(void *obj, void *face, uint32_t sel);
typedef void (*style_4c8da0_fn)(void *obj, uint32_t v, uint32_t sel);
typedef void (*style_4c8248_fn)(void *obj, uint32_t v, uint32_t sel);
typedef int32_t (*style_apply_fn)(void *obj, uint32_t style, uint32_t part, uint32_t state);
typedef void (*clear_state_fn)(void *obj, uint32_t state);
typedef void *(*picker_create_fn)(void *parent);
typedef void (*picker_i32_fn)(void *p, int32_t v);
typedef void (*picker_range_fn)(void *p, int32_t min, int32_t max, int32_t step);
typedef const char *(*picker_text_fn)(void *p);
typedef void *(*img_create_fn)(void *parent, uint32_t opts);
typedef void (*img_src_fn)(void *img, const char *path);
typedef void (*flag_fn)(void *obj, uint32_t flag);
typedef void *(*confirm_btn_fn)(void *parent);
typedef void (*btn_src_fn)(void *btn, const char *path);
typedef void (*style_color_fn)(void *obj, uint32_t rgb, uint32_t a);
typedef void (*add_event_fn)(void *obj, void *cb, uint32_t code, uint32_t udata);
typedef uint32_t (*event_get_fn)(uint32_t event);
typedef void *(*timer_create_fn)(void *cb, uint32_t period_ms, uint32_t udata);
typedef int32_t (*page_back_fn)(void);

static uint8_t days_in_month(uint16_t y, uint8_t m)
{
    static const uint8_t dm[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m < 1u || m > 12u) return 30u;
    if (m == 2u && ((y % 4u == 0u && y % 100u != 0u) || (y % 400u == 0u))) return 29u;
    return dm[m - 1u];
}

/* ==================== Chaos zoom_picker 公共构建 ==================== */

#if defined(FW_ZOOM_PICKER_CREATE) && FW_ZOOM_PICKER_CREATE != 0

static void create_sep(void *parent, const char *text, int32_t dx)
{
    label_create_fn lc = (label_create_fn)(uintptr_t)FW_LVX_LABEL_CREATE;
    label_set_fn ls = (label_set_fn)(uintptr_t)FW_LVX_LABEL_SET_TEXT;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    style_get_font_fn get_font = (style_get_font_fn)(uintptr_t)FW_STYLE_GET_TEXT_FONT;
    set_text_font_fn set_font = (set_text_font_fn)(uintptr_t)FW_OBJ_SET_STYLE_TEXT_FONT;
    style_4c8da0_fn s_da0 = (style_4c8da0_fn)(uintptr_t)FW_OBJ_SET_STYLE_4C8DA0;
    void *lb = lc(parent);
    void *face;
    if (lb == 0) return;
    ls(lb, text);
    align(lb, FW_ALIGN_X_ANCHOR, dx, 0);
    face = get_font(FW_COLON_FACE_STYLE);
    if (face != 0) set_font(lb, face, 0u);
    s_da0(lb, 0xFFu, 0u);
}

static void *create_picker(void *parent, int32_t min, int32_t max, int32_t val, int32_t dx)
{
    picker_create_fn pc = (picker_create_fn)(uintptr_t)FW_ZOOM_PICKER_CREATE;
    style_apply_fn apply = (style_apply_fn)(uintptr_t)FW_LVX_STYLE_APPLY;
    style_4c8248_fn s_248 = (style_4c8248_fn)(uintptr_t)FW_OBJ_SET_STYLE_4C8248;
    set_width_fn sw = (set_width_fn)(uintptr_t)FW_OBJ_SET_WIDTH;
    picker_i32_fn set_vis = (picker_i32_fn)(uintptr_t)FW_ZOOM_PICKER_SET_VISIBLE;
    picker_range_fn set_rng = (picker_range_fn)(uintptr_t)FW_ZOOM_PICKER_SET_RANGE;
    picker_i32_fn set_val = (picker_i32_fn)(uintptr_t)FW_ZOOM_PICKER_SET_VALUE;
    picker_i32_fn set_mode = (picker_i32_fn)(uintptr_t)FW_ZOOM_PICKER_SET_MODE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    void *p = pc(parent);
    int32_t off;
    if (p == 0) return 0;
    (void)apply(p, FW_PICKER_STYLE, 0xFFu, 0u);
    s_248(p, 2u, 0u);
    sw(p, 86);
    set_vis(p, 3);
    set_rng(p, min, max, 1);
    off = (val < min) ? 0 : ((val > max) ? (max - min) : (val - min));
    set_val(p, off);
    set_mode(p, 1);
    align(p, FW_ALIGN_X_ANCHOR, dx, 0);
    return p;
}

static void create_mask(void *parent, const char *path, int top)
{
    img_create_fn ic = (img_create_fn)(uintptr_t)FW_IMG_CREATE;
    img_src_fn is = (img_src_fn)(uintptr_t)FW_IMG_SET_SRC;
    flag_fn add_flag = (flag_fn)(uintptr_t)FW_LV_OBJ_ADD_FLAG;
    set_size_fn ss = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    void *im = ic(parent, 0u);
    if (im == 0) return;
    is(im, path);
    add_flag(im, FW_OBJ_FLAG_FLOATING);
    ss(im, 0x130, 0x20);
    if (top) align(im, TT_ALIGN_TOP_MID, 0, 0x68);
    else align(im, FW_ALIGN_BOTTOM_MID, 0, -0x69);
}

static int32_t read_picker_val(void *p)
{
    picker_text_fn pt = (picker_text_fn)(uintptr_t)FW_ZOOM_PICKER_TEXT;
    const char *s;
    int32_t v = 0;
    int any = 0;
    if (p == 0) return -1;
    s = pt(p);
    if (s == 0) return -1;
    while (*s >= '0' && *s <= '9') {
        v = v * 10 + (*s - '0');
        any = 1;
        s++;
    }
    return any ? v : -1;
}

static void create_confirm_btn(void *parent, void *cb)
{
    confirm_btn_fn cbc = (confirm_btn_fn)(uintptr_t)FW_CONFIRM_BTN_CREATE;
    set_size_fn ss = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    btn_src_fn bsrc = (btn_src_fn)(uintptr_t)FW_BTN_SET_SRC;
    style_color_fn scolor = (style_color_fn)(uintptr_t)FW_LVX_OBJ_STYLE_COLOR;
    add_event_fn aev = (add_event_fn)(uintptr_t)FW_LV_OBJ_ADD_EVENT_CB;
    void *btn = cbc(parent);
    if (btn == 0) return;
    ss(btn, 0xA0, 0x60);
    align(btn, FW_ALIGN_BOTTOM_MID, 0, -16);
    bsrc(btn, "/resource/app/common/icon/confirm.bin");
    scolor(btn, 0x222222u, 0u);
    aev(btn, cb, FW_EVENT_CLICKED, 0u);
}

/* ==================== 1. 时间滚轮页 (TT_PAGE_DATETIME) ==================== */

static void *s_time_w1;
static void *s_time_w2;

static uint32_t on_time_confirm(uint32_t event)
{
    event_get_fn get_code = (event_get_fn)(uintptr_t)FW_LV_EVENT_GET_CODE;
    tt_schedule *d = tt_ui_draft();
    int32_t h, m;
    if (event == 0u || get_code(event) != FW_EVENT_CLICKED) return 0u;
    h = read_picker_val(s_time_w1);
    m = read_picker_val(s_time_w2);
    if (tt_ui_datetime_is_end()) {
        if (h >= 0 && h <= 23) d->end_hour = (uint8_t)h;
        if (m >= 0 && m <= 59) d->end_min = (uint8_t)m;
    } else {
        if (h >= 0 && h <= 23) d->start_hour = (uint8_t)h;
        if (m >= 0 && m <= 59) d->start_min = (uint8_t)m;
    }
    ((page_back_fn)(uintptr_t)FW_PAGE_BACK)();
    return 0u;
}

int32_t tt_dt_on_signal(uint32_t p, uint32_t e, uint32_t pl) { (void)p; (void)e; (void)pl; return 0; }
int32_t tt_dt_on_resume(uint32_t p) { (void)p; return 0; }
int32_t tt_dt_on_pause(uint32_t p) { (void)p; return 0; }
int32_t tt_dt_on_destroy(uint32_t p) { (void)p; return 0; }
int32_t tt_dt_on_ui_destroy(uint32_t p) { (void)p; s_time_w1 = 0; s_time_w2 = 0; return 0; }

int32_t tt_dt_on_create(uint32_t page, uint32_t root, uint32_t start_data)
{
    title_create_fn title_create = (title_create_fn)(uintptr_t)FW_LVX_PAGE_TITLE_CREATE;
    set_size_fn set_size = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    clear_state_fn clear_state = (clear_state_fn)(uintptr_t)FW_OBJ_CLEAR_STATE;
    void *sroot = (void *)(uintptr_t)root;
    void *content;
    tt_schedule *d = tt_ui_draft();
    int is_end = tt_ui_datetime_is_end();
    int32_t hh = is_end ? (int32_t)d->end_hour : (int32_t)d->start_hour;
    int32_t mm = is_end ? (int32_t)d->end_min : (int32_t)d->start_min;

    (void)page; (void)start_data;
    if (root == 0u) return -1;
    (void)title_create(sroot, is_end ? "结束时间" : "开始时间", 0u, 0, 0);
    content = tt_ui_content_create(sroot);
    if (content == 0) return -1;
    set_size(content, TT_SCREEN_WIDTH, TT_SCREEN_HEIGHT);
    align(content, TT_ALIGN_TOP_MID, 0, 0);

    create_sep(content, ":", TT_SCREEN_WIDTH / 2 - 8);
    s_time_w1 = create_picker(content, 0, 23, hh, 60);
    s_time_w2 = create_picker(content, 0, 59, mm, 190);
    if (s_time_w1 != 0 && clear_state != 0) clear_state(s_time_w1, FW_STATE_FOCUSED);
    create_mask(content, "/resource/app/settings/icon/time_top2.bin", 1);
    create_mask(content, "/resource/app/settings/icon/time_bottom2.bin", 0);
    create_confirm_btn(content, (void *)on_time_confirm);
    return 0;
}

/* ==================== 2. 日期滚轮页 (TT_PAGE_DATE) ==================== */

static void *s_date_w1;
static void *s_date_w2;

static uint32_t on_date_confirm(uint32_t event)
{
    event_get_fn get_code = (event_get_fn)(uintptr_t)FW_LV_EVENT_GET_CODE;
    uint16_t *py = 0;
    uint8_t *pm = 0;
    uint8_t *pd = 0;
    int32_t mo, da;
    uint8_t maxd;
    if (event == 0u || get_code(event) != FW_EVENT_CLICKED) return 0u;
    (void)tt_ui_date_targets(&py, &pm, &pd);
    mo = read_picker_val(s_date_w1);
    da = read_picker_val(s_date_w2);
    if (mo >= 1 && mo <= 12) *pm = (uint8_t)mo;
    if (da >= 1 && da <= 31) *pd = (uint8_t)da;
    maxd = days_in_month(*py, *pm);
    if (*pd > maxd) *pd = maxd;
    ((page_back_fn)(uintptr_t)FW_PAGE_BACK)();
    return 0u;
}

int32_t tt_date_on_signal(uint32_t p, uint32_t e, uint32_t pl) { (void)p; (void)e; (void)pl; return 0; }
int32_t tt_date_on_resume(uint32_t p) { (void)p; return 0; }
int32_t tt_date_on_pause(uint32_t p) { (void)p; return 0; }
int32_t tt_date_on_destroy(uint32_t p) { (void)p; return 0; }
int32_t tt_date_on_ui_destroy(uint32_t p) { (void)p; s_date_w1 = 0; s_date_w2 = 0; return 0; }

int32_t tt_date_on_create(uint32_t page, uint32_t root, uint32_t start_data)
{
    title_create_fn title_create = (title_create_fn)(uintptr_t)FW_LVX_PAGE_TITLE_CREATE;
    set_size_fn set_size = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    clear_state_fn clear_state = (clear_state_fn)(uintptr_t)FW_OBJ_CLEAR_STATE;
    void *sroot = (void *)(uintptr_t)root;
    void *content;
    uint16_t *py = 0;
    uint8_t *pm = 0;
    uint8_t *pd = 0;
    int is_home = tt_ui_date_targets(&py, &pm, &pd);
    int32_t mo = (int32_t)(*pm);
    int32_t da = (int32_t)(*pd);
    const char *title = is_home ? "选择日期" : (tt_ui_datetime_is_end() ? "结束日期" : "开始日期");

    (void)page; (void)start_data;
    if (root == 0u) return -1;
    (void)title_create(sroot, title, 0u, 0, 0);
    content = tt_ui_content_create(sroot);
    if (content == 0) return -1;
    set_size(content, TT_SCREEN_WIDTH, TT_SCREEN_HEIGHT);
    align(content, TT_ALIGN_TOP_MID, 0, 0);

    create_sep(content, "/", TT_SCREEN_WIDTH / 2 - 8);
    s_date_w1 = create_picker(content, 1, 12, mo, 60);
    s_date_w2 = create_picker(content, 1, 31, da, 190);
    if (s_date_w1 != 0 && clear_state != 0) clear_state(s_date_w1, FW_STATE_FOCUSED);
    create_mask(content, "/resource/app/settings/icon/time_top2.bin", 1);
    create_mask(content, "/resource/app/settings/icon/time_bottom2.bin", 0);
    create_confirm_btn(content, (void *)on_date_confirm);
    return 0;
}

#else /* 无 zoom_picker 固件（如 Band 11 q66）：使用原生列表选择时间与日期 */

/* ==================== 1. 时间列表选择页 (TT_PAGE_DATETIME) ==================== */

static void *s_dt_root;
static void *s_dt_content;
static void *s_dt_timer;
static uint32_t s_dt_dirty;
static uint8_t s_dt_hh;
static uint8_t s_dt_mm;

static void on_dt_row(uint32_t index)
{
    tt_schedule *d = tt_ui_draft();
    if (index == 0u) {
        s_dt_hh = (uint8_t)((s_dt_hh + 1u) % 24u);
    } else if (index == 1u) {
        s_dt_hh = (s_dt_hh == 0u) ? 23u : (uint8_t)(s_dt_hh - 1u);
    } else if (index == 2u) {
        s_dt_mm = (uint8_t)((s_dt_mm + 5u) % 60u);
    } else if (index == 3u) {
        s_dt_mm = (s_dt_mm < 5u) ? (uint8_t)(s_dt_mm + 55u) : (uint8_t)(s_dt_mm - 5u);
    } else if (index == 4u) {
        s_dt_mm = (uint8_t)((s_dt_mm + 1u) % 60u);
    } else if (index == 5u) {
        if (tt_ui_datetime_is_end()) {
            d->end_hour = s_dt_hh;
            d->end_min = s_dt_mm;
        } else {
            d->start_hour = s_dt_hh;
            d->start_min = s_dt_mm;
        }
        ((page_back_fn)(uintptr_t)FW_PAGE_BACK)();
        return;
    } else {
        return;
    }
    s_dt_dirty = 1u;
}

static void build_dt_content(void *content)
{
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    align_to_fn align_to = (align_to_fn)(uintptr_t)FW_LV_OBJ_ALIGN_TO;
    char tbuf[8];
    void *prev;
    void *row;
    static const char *const titles[6] = {
        "小时 +1", "小时 -1", "分钟 +5", "分钟 -5", "分钟 +1", "确认"
    };
    static const char *const subs[6] = {
        "0..23", "0..23", "0..59", "0..59", "0..59", "应用并返回"
    };
    uint32_t i;

    tt_ui_time_text(tbuf, s_dt_hh, s_dt_mm);
    tt_ui_set_handler(on_dt_row);
    prev = tt_ui_row(content, "当前时间", tbuf, 0xFFFFu);
    if (prev != 0) align(prev, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);

    for (i = 0u; i < 6u; i++) {
        row = tt_ui_row(content, titles[i], subs[i], i);
        if (row == 0) continue;
        if (i == 5u) tt_ui_highlight_card(row);
        if (prev != 0) align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
        prev = row;
    }
}

static void dt_timer_cb(void *timer)
{
    obj_delete_fn obj_del = (obj_delete_fn)(uintptr_t)FW_LVX_OBJECT_DELETE;
    set_size_fn ss = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    (void)timer;
    if (!s_dt_dirty || s_dt_root == 0) return;
    s_dt_dirty = 0u;
    if (s_dt_content != 0 && obj_del != 0) { obj_del(s_dt_content); s_dt_content = 0; }
    s_dt_content = tt_ui_content_create(s_dt_root);
    if (s_dt_content == 0) return;
    ss(s_dt_content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(s_dt_content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);
    build_dt_content(s_dt_content);
}

int32_t tt_dt_on_signal(uint32_t p, uint32_t e, uint32_t pl) { (void)p; (void)e; (void)pl; return 0; }
int32_t tt_dt_on_resume(uint32_t p) { (void)p; s_dt_dirty = 1u; return 0; }
int32_t tt_dt_on_pause(uint32_t p) { (void)p; return 0; }
int32_t tt_dt_on_destroy(uint32_t p) { (void)p; return 0; }
int32_t tt_dt_on_ui_destroy(uint32_t p) { (void)p; s_dt_root = 0; s_dt_content = 0; s_dt_dirty = 0u; return 0; }

int32_t tt_dt_on_create(uint32_t page, uint32_t root, uint32_t start_data)
{
    title_create_fn tc = (title_create_fn)(uintptr_t)FW_LVX_PAGE_TITLE_CREATE;
    set_size_fn ss = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    timer_create_fn tcr = (timer_create_fn)(uintptr_t)FW_LV_TIMER_CREATE;
    tt_schedule *d = tt_ui_draft();
    int is_end = tt_ui_datetime_is_end();

    (void)page; (void)start_data;
    s_dt_root = (void *)(uintptr_t)root;
    if (root == 0u) return -1;
    s_dt_dirty = 0u;
    s_dt_hh = is_end ? d->end_hour : d->start_hour;
    s_dt_mm = is_end ? d->end_min : d->start_min;
    (void)tc(s_dt_root, is_end ? "结束时间" : "开始时间", 0u, 0, 0);
    s_dt_content = tt_ui_content_create(s_dt_root);
    if (s_dt_content == 0) return -1;
    ss(s_dt_content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(s_dt_content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);
    build_dt_content(s_dt_content);
    if (s_dt_timer == 0 && tcr != 0) s_dt_timer = tcr((void *)dt_timer_cb, 20u, 0u);
    return 0;
}

/* ==================== 2. 日期列表选择页 (TT_PAGE_DATE) ==================== */

static void *s_date_root;
static void *s_date_content;
static void *s_date_timer;
static uint32_t s_date_dirty;
static uint16_t s_date_yr;
static uint8_t s_date_mo;
static uint8_t s_date_da;

static void clamp_date_day(void)
{
    uint8_t maxd = days_in_month(s_date_yr, s_date_mo);
    if (s_date_da < 1u) s_date_da = 1u;
    if (s_date_da > maxd) s_date_da = maxd;
}

static void on_date_row(uint32_t index)
{
    uint16_t *py = 0;
    uint8_t *pm = 0;
    uint8_t *pd = 0;
    uint8_t maxd;

    if (index == 0u) {
        s_date_mo = (s_date_mo >= 12u) ? 1u : (uint8_t)(s_date_mo + 1u);
        clamp_date_day();
    } else if (index == 1u) {
        s_date_mo = (s_date_mo <= 1u) ? 12u : (uint8_t)(s_date_mo - 1u);
        clamp_date_day();
    } else if (index == 2u) {
        maxd = days_in_month(s_date_yr, s_date_mo);
        s_date_da = (s_date_da >= maxd) ? 1u : (uint8_t)(s_date_da + 1u);
    } else if (index == 3u) {
        maxd = days_in_month(s_date_yr, s_date_mo);
        s_date_da = (s_date_da <= 1u) ? maxd : (uint8_t)(s_date_da - 1u);
    } else if (index == 4u) {
        maxd = days_in_month(s_date_yr, s_date_mo);
        s_date_da = (uint8_t)(s_date_da + 7u);
        if (s_date_da > maxd) {
            s_date_da = (uint8_t)(s_date_da - maxd);
            s_date_mo = (s_date_mo >= 12u) ? 1u : (uint8_t)(s_date_mo + 1u);
            clamp_date_day();
        }
    } else if (index == 5u) {
        if (s_date_da > 7u) {
            s_date_da = (uint8_t)(s_date_da - 7u);
        } else {
            uint8_t prev_max;
            s_date_mo = (s_date_mo <= 1u) ? 12u : (uint8_t)(s_date_mo - 1u);
            prev_max = days_in_month(s_date_yr, s_date_mo);
            s_date_da = (uint8_t)(prev_max + s_date_da - 7u);
        }
    } else if (index == 6u) {
        (void)tt_ui_date_targets(&py, &pm, &pd);
        if (pm != 0) *pm = s_date_mo;
        if (pd != 0) *pd = s_date_da;
        ((page_back_fn)(uintptr_t)FW_PAGE_BACK)();
        return;
    } else {
        return;
    }
    s_date_dirty = 1u;
}

static void build_date_content(void *content)
{
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    align_to_fn align_to = (align_to_fn)(uintptr_t)FW_LV_OBJ_ALIGN_TO;
    void *prev;
    void *row;
    static const char *const titles[7] = {
        "月份 +1", "月份 -1", "日期 +1", "日期 -1", "向后一周", "向前一周", "确认"
    };
    static const char *const subs[7] = {
        "1..12", "1..12", "按月循环", "按月循环", "+7 天", "-7 天", "应用并返回"
    };
    uint32_t i;

    tt_ui_set_handler(on_date_row);
    prev = tt_ui_row(content, "当前日期", tt_ui_date_text(s_date_yr, s_date_mo, s_date_da), 0xFFFFu);
    if (prev != 0) align(prev, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);

    for (i = 0u; i < 7u; i++) {
        row = tt_ui_row(content, titles[i], subs[i], i);
        if (row == 0) continue;
        if (i == 6u) tt_ui_highlight_card(row);
        if (prev != 0) align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
        prev = row;
    }
}

static void date_timer_cb(void *timer)
{
    obj_delete_fn obj_del = (obj_delete_fn)(uintptr_t)FW_LVX_OBJECT_DELETE;
    set_size_fn ss = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    (void)timer;
    if (!s_date_dirty || s_date_root == 0) return;
    s_date_dirty = 0u;
    if (s_date_content != 0 && obj_del != 0) { obj_del(s_date_content); s_date_content = 0; }
    s_date_content = tt_ui_content_create(s_date_root);
    if (s_date_content == 0) return;
    ss(s_date_content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(s_date_content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);
    build_date_content(s_date_content);
}

int32_t tt_date_on_signal(uint32_t p, uint32_t e, uint32_t pl) { (void)p; (void)e; (void)pl; return 0; }
int32_t tt_date_on_resume(uint32_t p) { (void)p; s_date_dirty = 1u; return 0; }
int32_t tt_date_on_pause(uint32_t p) { (void)p; return 0; }
int32_t tt_date_on_destroy(uint32_t p) { (void)p; return 0; }
int32_t tt_date_on_ui_destroy(uint32_t p) { (void)p; s_date_root = 0; s_date_content = 0; s_date_dirty = 0u; return 0; }

int32_t tt_date_on_create(uint32_t page, uint32_t root, uint32_t start_data)
{
    title_create_fn tc = (title_create_fn)(uintptr_t)FW_LVX_PAGE_TITLE_CREATE;
    set_size_fn ss = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    timer_create_fn tcr = (timer_create_fn)(uintptr_t)FW_LV_TIMER_CREATE;
    uint16_t *py = 0;
    uint8_t *pm = 0;
    uint8_t *pd = 0;
    int is_home = tt_ui_date_targets(&py, &pm, &pd);
    const char *title = is_home ? "选择日期" : (tt_ui_datetime_is_end() ? "结束日期" : "开始日期");

    (void)page; (void)start_data;
    s_date_root = (void *)(uintptr_t)root;
    if (root == 0u) return -1;
    s_date_dirty = 0u;
    s_date_yr = (py != 0 && *py != 0u) ? *py : 2026u;
    s_date_mo = (pm != 0 && *pm >= 1u && *pm <= 12u) ? *pm : 1u;
    s_date_da = (pd != 0 && *pd >= 1u && *pd <= 31u) ? *pd : 1u;
    clamp_date_day();

    (void)tc(s_date_root, title, 0u, 0, 0);
    s_date_content = tt_ui_content_create(s_date_root);
    if (s_date_content == 0) return -1;
    ss(s_date_content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(s_date_content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);
    build_date_content(s_date_content);
    if (s_date_timer == 0 && tcr != 0) s_date_timer = tcr((void *)date_timer_cb, 20u, 0u);
    return 0;
}

#endif /* FW_ZOOM_PICKER_CREATE */

/* ==================== 3. 重复页 (TT_PAGE_REPEAT) ==================== */

static void *s_rpt_root;
static void *s_rpt_content;
static void *s_rpt_timer;
static uint32_t s_rpt_dirty;

static void on_rpt_row(uint32_t index)
{
    tt_schedule *d = tt_ui_draft();
    if (index <= 5u) {
        d->repeat_type = (uint8_t)index;
        if (index < 5u) {
            ((page_back_fn)(uintptr_t)FW_PAGE_BACK)();
            return;
        }
    } else if (index == 6u) {
        d->repeat_type = TT_RPT_CUSTOM;
        d->repeat_freq = (uint8_t)((d->repeat_freq + 1u) % 4u);
    } else if (index == 7u) {
        d->repeat_type = TT_RPT_CUSTOM;
        d->repeat_interval = (d->repeat_interval >= 99u) ? 1u : (uint8_t)(d->repeat_interval + 1u);
    } else if (index == 8u) {
        d->repeat_type = TT_RPT_CUSTOM;
        d->repeat_interval = (d->repeat_interval <= 1u) ? 99u : (uint8_t)(d->repeat_interval - 1u);
    } else if (index == 9u) {
        ((page_back_fn)(uintptr_t)FW_PAGE_BACK)();
        return;
    } else {
        return;
    }
    s_rpt_dirty = 1u;
}

static void build_rpt_content(void *content)
{
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    align_to_fn align_to = (align_to_fn)(uintptr_t)FW_LV_OBJ_ALIGN_TO;
    tt_schedule *d = tt_ui_draft();
    void *prev;
    void *row;
    static const char *const titles[10] = {
        "永不", "每天", "每周", "每月", "每年",
        "自定义", "频率 (天/周/月/年)", "间隔 +1", "间隔 -1", "完成"
    };
    static const char *const subs[10] = {
        "不重复", "选择", "选择", "选择", "选择",
        "开启自定义", "点击切换单位", "1..99", "1..99", "返回编辑页"
    };
    uint32_t i;

    tt_ui_set_handler(on_rpt_row);
    prev = tt_ui_row(content, "当前重复", tt_ui_repeat_summary(d), 0xFFFFu);
    if (prev != 0) align(prev, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);

    for (i = 0; i < 10u; i++) {
        row = tt_ui_row(content, titles[i], subs[i], i);
        if (row == 0) continue;
        if (prev != 0) align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
        prev = row;
    }
}

static void rpt_timer_cb(void *timer)
{
    obj_delete_fn obj_del = (obj_delete_fn)(uintptr_t)FW_LVX_OBJECT_DELETE;
    set_size_fn ss = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    (void)timer;
    if (!s_rpt_dirty || s_rpt_root == 0) return;
    s_rpt_dirty = 0u;
    if (s_rpt_content != 0 && obj_del != 0) { obj_del(s_rpt_content); s_rpt_content = 0; }
    s_rpt_content = tt_ui_content_create(s_rpt_root);
    if (s_rpt_content == 0) return;
    ss(s_rpt_content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(s_rpt_content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);
    build_rpt_content(s_rpt_content);
}

int32_t tt_rpt_on_signal(uint32_t p, uint32_t e, uint32_t pl) { (void)p; (void)e; (void)pl; return 0; }
int32_t tt_rpt_on_resume(uint32_t p) { (void)p; s_rpt_dirty = 1u; return 0; }
int32_t tt_rpt_on_pause(uint32_t p) { (void)p; return 0; }
int32_t tt_rpt_on_destroy(uint32_t p) { (void)p; return 0; }
int32_t tt_rpt_on_ui_destroy(uint32_t p) { (void)p; s_rpt_root = 0; s_rpt_content = 0; s_rpt_dirty = 0u; return 0; }

int32_t tt_rpt_on_create(uint32_t page, uint32_t root, uint32_t start_data)
{
    title_create_fn tc = (title_create_fn)(uintptr_t)FW_LVX_PAGE_TITLE_CREATE;
    set_size_fn ss = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    timer_create_fn tcr = (timer_create_fn)(uintptr_t)FW_LV_TIMER_CREATE;

    (void)page; (void)start_data;
    s_rpt_root = (void *)(uintptr_t)root;
    if (root == 0u) return -1;
    s_rpt_dirty = 0u;
    (void)tc(s_rpt_root, "重复", 0u, 0, 0);
    s_rpt_content = tt_ui_content_create(s_rpt_root);
    if (s_rpt_content == 0) return -1;
    ss(s_rpt_content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(s_rpt_content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);
    build_rpt_content(s_rpt_content);
    if (s_rpt_timer == 0 && tcr != 0) s_rpt_timer = tcr((void *)rpt_timer_cb, 20u, 0u);
    return 0;
}

/* ==================== 4. 提醒设置页 (TT_PAGE_REMIND) ==================== */

static void *s_rmd_root;
static void *s_rmd_content;
static void *s_rmd_timer;
static uint32_t s_rmd_dirty;

static void on_rmd_row(uint32_t index)
{
    static const uint16_t presets[9] = { 0u, 5u, 10u, 15u, 30u, 60u, 1440u, 2880u, 10080u };
    tt_schedule *d = tt_ui_draft();

    if (index == 0u) {
        d->remind_enabled = d->remind_enabled ? 0u : 1u;
    } else if (index >= 1u && index <= 9u) {
        d->remind_enabled = 1u;
        d->remind_min = presets[index - 1u];
        ((page_back_fn)(uintptr_t)FW_PAGE_BACK)();
        return;
    } else if (index == 10u) {
        d->remind_enabled = 1u;
        d->remind_min = (uint16_t)(d->remind_min + 5u);
    } else if (index == 11u) {
        d->remind_enabled = 1u;
        d->remind_min = (uint16_t)(d->remind_min + 60u);
    } else if (index == 12u) {
        d->remind_enabled = 1u;
        d->remind_min = (uint16_t)(d->remind_min + 1440u);
    } else if (index == 13u) {
        ((page_back_fn)(uintptr_t)FW_PAGE_BACK)();
        return;
    } else {
        return;
    }
    s_rmd_dirty = 1u;
}

static void build_rmd_content(void *content)
{
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    align_to_fn align_to = (align_to_fn)(uintptr_t)FW_LV_OBJ_ALIGN_TO;
    tt_schedule *d = tt_ui_draft();
    void *prev;
    void *row;
    static const char *const titles[14] = {
        "提醒开关", "开始时", "5分钟前", "10分钟前", "15分钟前",
        "30分钟前", "1小时前", "1天前", "2天前", "1周前",
        "自定义 +5分", "自定义 +1小时", "自定义 +1天", "完成"
    };
    uint32_t i;

    tt_ui_set_handler(on_rmd_row);
    prev = tt_ui_row(content, "当前提醒", tt_ui_remind_summary(d), 0xFFFFu);
    if (prev != 0) align(prev, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);

    for (i = 0; i < 14u; i++) {
        const char *sub = (i == 0u) ? tt_ui_switch_text(d->remind_enabled) : (i == 13u ? "返回编辑页" : "选择");
        row = tt_ui_row(content, titles[i], sub, i);
        if (row == 0) continue;
        if (prev != 0) align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
        prev = row;
    }
}

static void rmd_timer_cb(void *timer)
{
    obj_delete_fn obj_del = (obj_delete_fn)(uintptr_t)FW_LVX_OBJECT_DELETE;
    set_size_fn ss = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    (void)timer;
    if (!s_rmd_dirty || s_rmd_root == 0) return;
    s_rmd_dirty = 0u;
    if (s_rmd_content != 0 && obj_del != 0) { obj_del(s_rmd_content); s_rmd_content = 0; }
    s_rmd_content = tt_ui_content_create(s_rmd_root);
    if (s_rmd_content == 0) return;
    ss(s_rmd_content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(s_rmd_content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);
    build_rmd_content(s_rmd_content);
}

int32_t tt_rmd_on_signal(uint32_t p, uint32_t e, uint32_t pl) { (void)p; (void)e; (void)pl; return 0; }
int32_t tt_rmd_on_resume(uint32_t p) { (void)p; s_rmd_dirty = 1u; return 0; }
int32_t tt_rmd_on_pause(uint32_t p) { (void)p; return 0; }
int32_t tt_rmd_on_destroy(uint32_t p) { (void)p; return 0; }
int32_t tt_rmd_on_ui_destroy(uint32_t p) { (void)p; s_rmd_root = 0; s_rmd_content = 0; s_rmd_dirty = 0u; return 0; }

int32_t tt_rmd_on_create(uint32_t page, uint32_t root, uint32_t start_data)
{
    title_create_fn tc = (title_create_fn)(uintptr_t)FW_LVX_PAGE_TITLE_CREATE;
    set_size_fn ss = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    timer_create_fn tcr = (timer_create_fn)(uintptr_t)FW_LV_TIMER_CREATE;

    (void)page; (void)start_data;
    s_rmd_root = (void *)(uintptr_t)root;
    if (root == 0u) return -1;
    s_rmd_dirty = 0u;
    (void)tc(s_rmd_root, "提醒设置", 0u, 0, 0);
    s_rmd_content = tt_ui_content_create(s_rmd_root);
    if (s_rmd_content == 0) return -1;
    ss(s_rmd_content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(s_rmd_content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);
    build_rmd_content(s_rmd_content);
    if (s_rmd_timer == 0 && tcr != 0) s_rmd_timer = tcr((void *)rmd_timer_cb, 20u, 0u);
    return 0;
}
