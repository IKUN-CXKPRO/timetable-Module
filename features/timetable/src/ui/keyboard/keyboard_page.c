/*
 * keyboard_page.c — Chaos 键盘 UI 与输入逻辑完整移植（英文/数字/符号 + 中文拼音）
 *
 * 逐条对应 Research/Chaos-Module/supervisor/src/keyboard.rs（AGPL-3.0-only）：
 *   - 控件样式：obj_clear_box_spacing + obj_style_color + style_apply(FW_STYLE_HR_NAME)
 *   - 视口与滚动：336px 视口 / 640px 整块横滑，屏蔽 SCROLL_CHAIN / GESTURE_BUBBLE / SCROLL_ELASTIC
 *   - 候选条（y=56，6 格 38x50 + 更多）与 6 列纵向滚动候选面板（最多 128 格 + 收）
 *   - 双行动作区（Shift/SPACE/Backspace + CLR/SYM/中/OK）
 *   - 通过 20ms 常驻 lv_timer 异步重建页面，避免事件回调内删对象导致 use-after-free
 */
#include <stdint.h>

#include "firmware.h"
#include "layout.h"
#include "pinyin_data.h"
#include "ui.h"

#define CAPACITY 31
#define MAX_CAND 128
#define CAND_BAR 6
#define PINYIN_CAPACITY 8
#define GRID_COLS 6

/* 键码：可打印字符用 ASCII，功能键用 0x100+ */
#define KEY_SHIFT 0x100u
#define KEY_BACKSPACE 0x101u
#define KEY_CLEAR 0x102u
#define KEY_DONE 0x103u
#define KEY_SYMBOLS 0x104u
#define KEY_CHINESE 0x105u
#define KEY_MORE 0x106u
#define KEY_COLLAPSE 0x107u
#define KEY_CANDIDATE 0x200u
#define KEY_CANDIDATE_END (KEY_CANDIDATE + MAX_CAND - 1u)

/* 版式常数（与 Chaos keyboard.rs 一致） */
#define VIEWPORT_WIDTH 336
#define KEY_WIDTH 56
#define KEY_HEIGHT 50
#define KEY_GAP 8
#define ROW_STEP (KEY_HEIGHT + KEY_GAP)
#define BOARD_WIDTH (10 * (KEY_WIDTH + KEY_GAP))
#define BOARD_HEIGHT_PINYIN (3 * KEY_HEIGHT + 2 * KEY_GAP)
#define BOARD_HEIGHT_FULL (4 * KEY_HEIGHT + 3 * KEY_GAP)

#define VIEWPORT_TOP_PLAIN 56
#define VIEWPORT_TOP_BAR 110
#define VIEWPORT_HEIGHT_PLAIN (BOARD_HEIGHT_FULL + 8)
#define VIEWPORT_HEIGHT_BAR (BOARD_HEIGHT_PINYIN + 8)
#define ACTION_TOP_PLAIN (VIEWPORT_TOP_PLAIN + VIEWPORT_HEIGHT_PLAIN + 8)
#define ACTION_TOP_BAR (VIEWPORT_TOP_BAR + VIEWPORT_HEIGHT_BAR + 8)
#define ACTION_HEIGHT 44
#define BOTTOM_TOP_PLAIN (ACTION_TOP_PLAIN + ACTION_HEIGHT + KEY_GAP)
#define BOTTOM_TOP_BAR (ACTION_TOP_BAR + ACTION_HEIGHT + KEY_GAP)
#define INPUT_TOP 4
#define INPUT_HEIGHT 48

#define CAND_BAR_TOP 56
#define CAND_BAR_HEIGHT 50
#define CAND_BAR_W 38
#define CAND_BAR_STEP (CAND_BAR_W + 4)
#define CAND_BAR_X 2
#define CAND_MORE_W 76

#define GRID_W 52
#define GRID_STEP_X (GRID_W + 2)
#define GRID_X 7
#define GRID_ROW_STEP (KEY_HEIGHT + 4)

/* ---- 固件函数指针 ---- */
typedef void *(*title_create_fn)(void *root, const char *text, uint32_t flags, void *cb, void *user);
typedef void *(*content_create_fn)(void *root);
typedef void *(*obj_create_fn)(void *parent, uint32_t options);
typedef void (*obj_delete_fn)(void *obj);
typedef void *(*label_create_fn)(void *parent);
typedef void (*label_set_fn)(void *label, const char *text);
typedef void (*size_wh_fn)(void *obj, uint32_t w, uint32_t h);
typedef void (*align_fn)(void *obj, uint32_t align, int32_t x, int32_t y);
typedef void (*flag_fn)(void *obj, uint32_t flag);
typedef void (*add_event_fn)(void *obj, void *cb, uint32_t code, uint32_t user_data);
typedef uint32_t (*event_get_fn)(uint32_t event);
typedef void (*scroll_dir_fn)(void *obj, uint32_t dir);
typedef void (*scrollbar_fn)(void *obj, uint32_t mode);
typedef void (*scroll_to_x_fn)(void *obj, int32_t x, uint32_t anim);
typedef int32_t (*style_apply_fn)(void *obj, uint32_t style, uint32_t part, uint32_t state);
typedef void *(*style_color_fn)(void *obj, uint32_t rgb, uint32_t a);
typedef void (*local_style_fn)(void *obj, uint32_t prop, uint32_t val, uint32_t sel);
typedef void *(*timer_create_fn)(void *cb, uint32_t period_ms, uint32_t user_data);
typedef int32_t (*page_back_fn)(void);

/* ---- 状态 ---- */
static char s_text[CAPACITY + 1];
static uint32_t s_len;
static uint32_t s_uppercase = 1;
static uint32_t s_chinese;
static uint32_t s_browsing;
static uint32_t s_symbols;

static char s_pinyin[PINYIN_CAPACITY];
static uint32_t s_pinyin_len;
static char s_cand[MAX_CAND][4];
static uint32_t s_cand_count;
static uint32_t s_cand_prefix;
static char s_display[CAPACITY + 16];

static void *s_root;
static void *s_content;
static void *s_input;
static void *s_letter_labels[26];
static void *s_shift_label;
static void *s_cand_labels[MAX_CAND];

static void *s_timer;
static uint32_t s_render_dirty;

static char *s_target;
static uint32_t s_target_cap;

static const uint32_t s_number_keys[10] = { '1', '2', '3', '4', '5', '6', '7', '8', '9', '0' };
static const uint32_t s_qwerty_keys[10] = { 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p' };
static const uint32_t s_home_keys[9] = { 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l' };
static const uint32_t s_bottom_keys[7] = { 'z', 'x', 'c', 'v', 'b', 'n', 'm' };

static const char *const s_symbol_rows[4] = {
    "!@#$%^&*()",
    "_-+=[]{}\\|",
    ";:'\",.<>/?",
    "`~",
};

static uint32_t str_len(const char *s)
{
    uint32_t n = 0;
    while (s[n] != '\0') n++;
    return n;
}

static void str_copy_n(char *dst, const char *src, uint32_t cap)
{
    uint32_t i = 0;
    while (i + 1u < cap && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static int pinyin_active(void)
{
    return s_chinese != 0u && s_uppercase == 0u;
}

/* ---- LVGL 样式包装（与 Chaos fw_api/gfx.rs 一致） ---- */

static void obj_clear_box_spacing(void *obj)
{
    const local_style_fn set_prop = (local_style_fn)(uintptr_t)FW_LV_OBJ_SET_LOCAL_STYLE_PROP;
    static const uint32_t props[5] = { 0x10u, 0x11u, 0x12u, 0x13u, 0x30u };
    uint32_t i;
    if (obj == 0 || set_prop == 0) return;
    for (i = 0; i < 5u; i++) {
        set_prop(obj, props[i], 0u, 0u);
    }
}

static void obj_clear_scrollable(void *obj)
{
    const flag_fn clear_flag = (flag_fn)(uintptr_t)FW_LV_OBJ_CLEAR_FLAG;
    if (obj != 0 && clear_flag != 0) clear_flag(obj, FW_OBJ_FLAG_SCROLLABLE);
}

static void obj_style_color(void *obj, uint32_t rgb, uint32_t a)
{
    const style_color_fn set_color = (style_color_fn)(uintptr_t)FW_LVX_OBJ_STYLE_COLOR;
    if (obj != 0 && set_color != 0) (void)set_color(obj, rgb, a);
}

static void style_apply_hr_name(void *obj)
{
    const style_apply_fn apply = (style_apply_fn)(uintptr_t)FW_LVX_STYLE_APPLY;
    if (obj != 0 && apply != 0) (void)apply(obj, FW_STYLE_HR_NAME, 255u, 0u);
}

/* ---- 拼音查表（与 Chaos fill_candidates 同规则） ---- */

static void push_chars(const char *bytes, uint32_t bytes_len)
{
    uint32_t i = 0;
    while (i < bytes_len && s_cand_count < MAX_CAND) {
        uint8_t lead = (uint8_t)bytes[i];
        uint32_t width = (lead < 0x80u) ? 1u
            : (((lead & 0xE0u) == 0xC0u) ? 2u : (((lead & 0xF0u) == 0xE0u) ? 3u : 4u));
        uint32_t j;
        int dup = 0;
        if (i + width > bytes_len) break;
        char unit[4];
        unit[0] = (char)lead;
        unit[1] = (width > 1u) ? bytes[i + 1] : '\0';
        unit[2] = (width > 2u) ? bytes[i + 2] : '\0';
        unit[3] = '\0';
        for (j = 0; j < s_cand_count; j++) {
            if (s_cand[j][0] == unit[0] && s_cand[j][1] == unit[1] && s_cand[j][2] == unit[2]) {
                dup = 1;
                break;
            }
        }
        if (!dup) {
            s_cand[s_cand_count][0] = unit[0];
            s_cand[s_cand_count][1] = unit[1];
            s_cand[s_cand_count][2] = unit[2];
            s_cand[s_cand_count][3] = '\0';
            s_cand_count++;
        }
        i += width;
    }
}

static void fill_candidates(void)
{
    uint32_t i;
    int32_t exact = -1;
    int32_t complete = -1;
    uint32_t complete_len = 0;

    for (i = 0; i < MAX_CAND; i++) {
        s_cand[i][0] = '\0';
        s_cand[i][1] = '\0';
        s_cand[i][2] = '\0';
        s_cand[i][3] = '\0';
    }
    s_cand_count = 0;
    s_cand_prefix = 0;

    if (s_pinyin_len == 0u) {
        push_chars(TT_PINYIN_COMMON, str_len(TT_PINYIN_COMMON));
        return;
    }

    for (i = 0; i < TT_PINYIN_COUNT; i++) {
        uint32_t a = TT_PINYIN_PREFIX_OFF[i];
        uint32_t b = TT_PINYIN_PREFIX_OFF[i + 1u];
        uint32_t plen = b - a;
        uint32_t k;
        int match = 1;
        if (plen > s_pinyin_len) continue;
        for (k = 0; k < plen; k++) {
            if (TT_PINYIN_PREFIXES[a + k] != s_pinyin[k]) {
                match = 0;
                break;
            }
        }
        if (!match) continue;
        if (plen == s_pinyin_len) exact = (int32_t)i;
        if (TT_PINYIN_COMPLETE[i] != 0u && (complete < 0 || plen > complete_len)) {
            complete = (int32_t)i;
            complete_len = plen;
        }
    }

    {
        int32_t picked = (complete >= 0) ? complete : exact;
        if (picked >= 0) {
            uint32_t ca = TT_PINYIN_CANDIDATE_OFF[(uint32_t)picked];
            uint32_t cb = TT_PINYIN_CANDIDATE_OFF[(uint32_t)picked + 1u];
            uint32_t pa = TT_PINYIN_PREFIX_OFF[(uint32_t)picked];
            uint32_t pb = TT_PINYIN_PREFIX_OFF[(uint32_t)picked + 1u];
            push_chars(TT_PINYIN_CANDIDATES + ca, cb - ca);
            s_cand_prefix = pb - pa;
        }
    }
}

static void refresh_candidates(void)
{
    const label_set_fn label_set = (label_set_fn)(uintptr_t)FW_LVX_LABEL_SET_TEXT;
    uint32_t i;
    fill_candidates();
    for (i = 0; i < MAX_CAND; i++) {
        if (s_cand_labels[i] != 0 && label_set != 0) {
            label_set(s_cand_labels[i], s_cand[i]);
        }
    }
}

static void clear_pinyin(void)
{
    s_pinyin_len = 0;
    s_pinyin[0] = '\0';
    refresh_candidates();
}

static uint32_t tail_start(const char *bytes, uint32_t len, uint32_t max)
{
    uint32_t i;
    if (len <= max) return 0;
    i = len - max;
    while (i < len && ((uint8_t)bytes[i] & 0xC0u) == 0x80u) i++;
    return i;
}

static void refresh_input(void)
{
    const label_set_fn label_set = (label_set_fn)(uintptr_t)FW_LVX_LABEL_SET_TEXT;
    if (s_input == 0 || label_set == 0) return;

    if (s_chinese) {
        uint32_t start = tail_start(s_text, s_len, 24u);
        uint32_t n = 0;
        uint32_t k;
        for (k = start; k < s_len && n + 1u < sizeof(s_display); k++) {
            s_display[n++] = s_text[k];
        }
        if (n + 1u < sizeof(s_display)) s_display[n++] = '|';
        for (k = 0; k < s_pinyin_len && n + 1u < sizeof(s_display); k++) {
            s_display[n++] = s_pinyin[k];
        }
        s_display[n] = '\0';
        label_set(s_input, s_display);
    } else {
        label_set(s_input, s_text);
    }
}

static void commit_candidate(uint32_t index)
{
    uint32_t n = 0;
    uint32_t k;
    if (index >= s_cand_count) return;
    while (n < 4u && s_cand[index][n] != '\0') n++;
    if (n == 0u || s_len + n > CAPACITY) return;
    for (k = 0; k < n; k++) s_text[s_len + k] = s_cand[index][k];
    s_len += n;
    s_text[s_len] = '\0';
    if (s_cand_prefix > 0u && s_cand_prefix <= s_pinyin_len) {
        uint32_t rest = s_pinyin_len - s_cand_prefix;
        for (k = 0; k < rest; k++) s_pinyin[k] = s_pinyin[k + s_cand_prefix];
        s_pinyin_len = rest;
        s_pinyin[s_pinyin_len] = '\0';
    }
    refresh_candidates();
}

static void commit_raw_pinyin(void)
{
    uint32_t k;
    if (s_pinyin_len == 0u) return;
    if (s_len + s_pinyin_len <= CAPACITY) {
        for (k = 0; k < s_pinyin_len; k++) s_text[s_len + k] = s_pinyin[k];
        s_len += s_pinyin_len;
        s_text[s_len] = '\0';
    }
    s_pinyin_len = 0;
    s_pinyin[0] = '\0';
    refresh_candidates();
}

static void commit_pending_pinyin(void)
{
    if (s_pinyin_len == 0u) return;
    if (s_cand_count > 0u) commit_candidate(0u);
    else commit_raw_pinyin();
}

static void commit_all_pending(void)
{
    uint32_t guard = 0;
    while (s_pinyin_len > 0u && guard < PINYIN_CAPACITY + 2u) {
        uint32_t before = s_pinyin_len;
        guard++;
        commit_pending_pinyin();
        if (s_pinyin_len >= before) break;
    }
    if (s_pinyin_len > 0u) clear_pinyin();
}

static void backspace_char(void)
{
    uint32_t end;
    uint32_t k;
    if (s_len == 0u) return;
    end = s_len;
    s_len--;
    while (s_len > 0u && ((uint8_t)s_text[s_len] & 0xC0u) == 0x80u) s_len--;
    for (k = s_len; k < end; k++) s_text[k] = '\0';
}

static void set_key_text(void *label, uint32_t code)
{
    const label_set_fn label_set = (label_set_fn)(uintptr_t)FW_LVX_LABEL_SET_TEXT;
    if (label == 0 || label_set == 0) return;

    if (code >= KEY_CANDIDATE && code <= KEY_CANDIDATE_END) {
        label_set(label, s_cand[code - KEY_CANDIDATE]);
    } else if (code == ' ') {
        label_set(label, "SPACE");
    } else if (code <= 0xFFu) {
        char buf[2];
        char c = (char)code;
        if (s_uppercase != 0u && c >= 'a' && c <= 'z') c = (char)(c - ('a' - 'A'));
        buf[0] = c;
        buf[1] = '\0';
        label_set(label, buf);
    } else {
        const char *text = "?";
        switch (code) {
        case KEY_SHIFT:
            if (s_chinese) text = s_uppercase ? "EN" : "拼";
            else text = s_uppercase ? "ABC" : "abc";
            break;
        case KEY_BACKSPACE: text = "<"; break;
        case KEY_CLEAR: text = "CLR"; break;
        case KEY_DONE: text = "OK"; break;
        case KEY_SYMBOLS: text = s_symbols ? "abc" : "SYM"; break;
        case KEY_CHINESE: text = s_chinese ? "En" : "中"; break;
        case KEY_MORE: text = "更多"; break;
        case KEY_COLLAPSE: text = "收"; break;
        default: break;
        }
        label_set(label, text);
    }
}

static void refresh_case(void)
{
    uint32_t i;
    for (i = 0; i < 26u; i++) {
        if (s_letter_labels[i] != 0) set_key_text(s_letter_labels[i], (uint32_t)('a' + i));
    }
    if (s_shift_label != 0) set_key_text(s_shift_label, KEY_SHIFT);
}

/* ---- 控件构建（逐条对应 Chaos keyboard.rs） ---- */

static uint32_t on_key_event(uint32_t event);

static int create_key(void *parent, uint32_t code, int32_t x, int32_t y,
                      uint32_t width, uint32_t height, uint32_t color)
{
    const obj_create_fn obj_create = (obj_create_fn)(uintptr_t)FW_LV_OBJ_CREATE;
    const size_wh_fn set_size_wh = (size_wh_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    const align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    const flag_fn add_flag = (flag_fn)(uintptr_t)FW_LV_OBJ_ADD_FLAG;
    const flag_fn clear_flag = (flag_fn)(uintptr_t)FW_LV_OBJ_CLEAR_FLAG;
    const add_event_fn add_event = (add_event_fn)(uintptr_t)FW_LV_OBJ_ADD_EVENT_CB;
    const label_create_fn label_create = (label_create_fn)(uintptr_t)FW_LVX_LABEL_CREATE;
    void *key;
    void *label;

    if (parent == 0) return 0;
    key = obj_create(parent, 0u);
    if (key == 0) return 0;

    obj_clear_box_spacing(key);
    set_size_wh(key, width, height);
    align(key, TT_ALIGN_TOP_LEFT, x, y);
    obj_style_color(key, color, 0u);
    obj_clear_scrollable(key);
    add_flag(key, FW_OBJ_FLAG_CLICKABLE);
    add_event(key, (void *)on_key_event, FW_EVENT_CLICKED, code);

    label = label_create(key);
    if (label == 0) return 0;
    style_apply_hr_name(label);
    obj_clear_scrollable(label);
    clear_flag(label, FW_OBJ_FLAG_CLICKABLE);
    set_key_text(label, code);

    if (code >= 'a' && code <= 'z') {
        s_letter_labels[code - 'a'] = label;
    } else if (code >= KEY_CANDIDATE && code <= KEY_CANDIDATE_END) {
        s_cand_labels[code - KEY_CANDIDATE] = label;
    } else if (code == KEY_SHIFT) {
        s_shift_label = label;
    }
    align(label, TT_ALIGN_CENTER, 0, 0);
    return 1;
}

static void create_candidate_row(void *parent)
{
    uint32_t i;
    for (i = 0; i < CAND_BAR; i++) {
        (void)create_key(parent, KEY_CANDIDATE + i,
                         CAND_BAR_X + (int32_t)i * CAND_BAR_STEP, CAND_BAR_TOP,
                         CAND_BAR_W, CAND_BAR_HEIGHT, 0x404040u);
    }
    (void)create_key(parent, KEY_MORE,
                     CAND_BAR_X + (int32_t)CAND_BAR * CAND_BAR_STEP, CAND_BAR_TOP,
                     CAND_MORE_W, CAND_BAR_HEIGHT, 0x404040u);
}

static void create_candidate_panel(void *viewport)
{
    const obj_create_fn obj_create = (obj_create_fn)(uintptr_t)FW_LV_OBJ_CREATE;
    const size_wh_fn set_size_wh = (size_wh_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    const align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    uint32_t count = (s_cand_count < MAX_CAND) ? s_cand_count : MAX_CAND;
    uint32_t rows = (count + GRID_COLS - 1u) / GRID_COLS;
    void *panel;
    uint32_t i;

    panel = obj_create(viewport, 0u);
    if (panel == 0) return;
    obj_clear_box_spacing(panel);
    obj_clear_scrollable(panel);
    set_size_wh(panel, VIEWPORT_WIDTH, (uint32_t)(rows * GRID_ROW_STEP));
    align(panel, TT_ALIGN_TOP_LEFT, 0, 0);
    obj_style_color(panel, 0u, 0u);

    for (i = 0; i < count; i++) {
        int32_t col = (int32_t)(i % GRID_COLS);
        int32_t row = (int32_t)(i / GRID_COLS);
        (void)create_key(panel, KEY_CANDIDATE + i,
                         GRID_X + col * GRID_STEP_X, row * GRID_ROW_STEP,
                         GRID_W, KEY_HEIGHT, 0x404040u);
    }
}

static int32_t row_start_x(uint32_t n)
{
    int32_t total = (int32_t)n * KEY_WIDTH + ((int32_t)n - 1) * KEY_GAP;
    return (BOARD_WIDTH - total) / 2;
}

static void create_char_row(void *parent, const uint32_t *keys, uint32_t n, int32_t y)
{
    int32_t x = row_start_x(n);
    uint32_t i;
    for (i = 0; i < n; i++) {
        (void)create_key(parent, keys[i], x, y, KEY_WIDTH, KEY_HEIGHT, 0x262626u);
        x += KEY_WIDTH + KEY_GAP;
    }
}

static int render_keyboard(void *parent)
{
    const obj_create_fn obj_create = (obj_create_fn)(uintptr_t)FW_LV_OBJ_CREATE;
    const label_create_fn label_create = (label_create_fn)(uintptr_t)FW_LVX_LABEL_CREATE;
    const label_set_fn label_set = (label_set_fn)(uintptr_t)FW_LVX_LABEL_SET_TEXT;
    const size_wh_fn set_size_wh = (size_wh_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    const align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    const flag_fn add_flag = (flag_fn)(uintptr_t)FW_LV_OBJ_ADD_FLAG;
    const flag_fn clear_flag = (flag_fn)(uintptr_t)FW_LV_OBJ_CLEAR_FLAG;
    const scroll_dir_fn set_scroll_dir = (scroll_dir_fn)(uintptr_t)FW_LV_OBJ_SET_SCROLL_DIR;
    const scrollbar_fn set_bar = (scrollbar_fn)(uintptr_t)FW_LV_OBJ_SET_SCROLLBAR_MODE;
    const scroll_to_x_fn scroll_to_x = (scroll_to_x_fn)(uintptr_t)FW_LV_OBJ_SCROLL_TO_X;
    uint32_t i;
    int bar;
    int32_t viewport_top;
    uint32_t viewport_height;
    int32_t action_top;
    int32_t bottom_top;
    void *viewport;

    s_input = 0;
    s_shift_label = 0;
    for (i = 0; i < 26u; i++) s_letter_labels[i] = 0;
    for (i = 0; i < MAX_CAND; i++) s_cand_labels[i] = 0;

    if (s_browsing && s_cand_count == 0u) s_browsing = 0u;

    obj_clear_scrollable(parent);
    obj_clear_box_spacing(parent);

    s_input = label_create(parent);
    if (s_input == 0) return -1;
    style_apply_hr_name(s_input);
    label_set(s_input, s_text);
    set_size_wh(s_input, 320u, INPUT_HEIGHT);
    align(s_input, TT_ALIGN_TOP_LEFT, 8, INPUT_TOP);

    bar = pinyin_active();
    if (bar) create_candidate_row(parent);

    viewport_top = bar ? VIEWPORT_TOP_BAR : VIEWPORT_TOP_PLAIN;
    viewport_height = bar ? (uint32_t)VIEWPORT_HEIGHT_BAR : (uint32_t)VIEWPORT_HEIGHT_PLAIN;
    action_top = bar ? ACTION_TOP_BAR : ACTION_TOP_PLAIN;
    bottom_top = bar ? BOTTOM_TOP_BAR : BOTTOM_TOP_PLAIN;

    viewport = obj_create(parent, 0u);
    if (viewport == 0) return -1;
    obj_clear_box_spacing(viewport);
    set_size_wh(viewport, VIEWPORT_WIDTH, viewport_height);
    align(viewport, TT_ALIGN_TOP_LEFT, 0, viewport_top);
    obj_style_color(viewport, 0u, 0u);
    set_bar(viewport, FW_SCROLLBAR_OFF);
    add_flag(viewport, FW_OBJ_FLAG_SCROLLABLE | FW_OBJ_FLAG_CLICKABLE);
    clear_flag(viewport, FW_OBJ_FLAG_SCROLL_CHAIN | FW_OBJ_FLAG_GESTURE_BUBBLE | FW_OBJ_FLAG_SCROLL_ELASTIC);

    if (bar && s_browsing) {
        set_scroll_dir(viewport, FW_DIR_VER);
        create_candidate_panel(viewport);
    } else {
        void *board;
        uint32_t board_height = bar ? (uint32_t)BOARD_HEIGHT_PINYIN : (uint32_t)BOARD_HEIGHT_FULL;
        set_scroll_dir(viewport, FW_DIR_HOR);
        board = obj_create(viewport, 0u);
        if (board == 0) return -1;
        obj_clear_box_spacing(board);
        obj_clear_scrollable(board);
        set_size_wh(board, BOARD_WIDTH, board_height);
        align(board, TT_ALIGN_TOP_LEFT, 0, 0);
        obj_style_color(board, 0u, 0u);

        if (s_symbols) {
            uint32_t r;
            for (r = 0; r < 4u; r++) {
                uint32_t keys[10];
                uint32_t len = str_len(s_symbol_rows[r]);
                for (i = 0; i < len && i < 10u; i++) keys[i] = (uint32_t)(uint8_t)s_symbol_rows[r][i];
                create_char_row(board, keys, len, (int32_t)r * ROW_STEP);
            }
        } else if (bar) {
            create_char_row(board, s_qwerty_keys, 10u, 0 * ROW_STEP);
            create_char_row(board, s_home_keys, 9u, 1 * ROW_STEP);
            create_char_row(board, s_bottom_keys, 7u, 2 * ROW_STEP);
        } else {
            create_char_row(board, s_number_keys, 10u, 0 * ROW_STEP);
            create_char_row(board, s_qwerty_keys, 10u, 1 * ROW_STEP);
            create_char_row(board, s_home_keys, 9u, 2 * ROW_STEP);
            create_char_row(board, s_bottom_keys, 7u, 3 * ROW_STEP);
        }
        if (scroll_to_x != 0) scroll_to_x(viewport, 0, 0u);
    }

    (void)create_key(parent, (bar && s_browsing) ? KEY_COLLAPSE : KEY_SHIFT,
                     8, action_top, 80u, ACTION_HEIGHT, 0x404040u);
    (void)create_key(parent, ' ', 96, action_top, 144u, ACTION_HEIGHT, 0x262626u);
    (void)create_key(parent, KEY_BACKSPACE, 248, action_top, 80u, ACTION_HEIGHT, 0x404040u);

    (void)create_key(parent, KEY_CLEAR, 8, bottom_top, 80u, ACTION_HEIGHT, 0x404040u);
    (void)create_key(parent, KEY_SYMBOLS, 96, bottom_top, 56u, ACTION_HEIGHT, 0x262626u);
    (void)create_key(parent, KEY_CHINESE, 160, bottom_top, 56u, ACTION_HEIGHT, 0x404040u);
    (void)create_key(parent, KEY_DONE, 224, bottom_top, 104u, ACTION_HEIGHT, 0x5381FEu);

    refresh_candidates();
    refresh_input();
    return 0;
}

static void kbd_timer_cb(void *timer)
{
    const obj_delete_fn obj_del = (obj_delete_fn)(uintptr_t)FW_LVX_OBJECT_DELETE;
    const content_create_fn content_create = (content_create_fn)(uintptr_t)FW_LVX_PAGE_CONTENT_CREATE;
    const size_wh_fn set_size_wh = (size_wh_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    const align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    (void)timer;

    if (!s_render_dirty || s_root == 0) return;
    s_render_dirty = 0u;

    if (s_content != 0 && obj_del != 0) {
        obj_del(s_content);
        s_content = 0;
    }
    s_content = content_create(s_root);
    if (s_content == 0) return;
    set_size_wh(s_content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(s_content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);
    (void)render_keyboard(s_content);
}

static uint32_t on_key_event(uint32_t event)
{
    const event_get_fn get_code = (event_get_fn)(uintptr_t)FW_LV_EVENT_GET_CODE;
    const event_get_fn get_user_data = (event_get_fn)(uintptr_t)FW_LV_EVENT_GET_USER_DATA;
    uint32_t code;

    if (event == 0u || s_root == 0 || get_code(event) != FW_EVENT_CLICKED) return 0u;
    code = get_user_data(event);

    switch (code) {
    case KEY_SYMBOLS:
        if (s_chinese) {
            commit_all_pending();
            s_chinese = 0u;
            s_uppercase = 0u;
            s_browsing = 0u;
        }
        s_symbols = s_symbols ? 0u : 1u;
        s_render_dirty = 1u;
        return 0u;
    case KEY_CHINESE:
        s_chinese = s_chinese ? 0u : 1u;
        s_pinyin_len = 0u;
        s_pinyin[0] = '\0';
        s_browsing = 0u;
        s_uppercase = s_chinese ? 0u : 1u;
        s_symbols = 0u;
        s_render_dirty = 1u;
        return 0u;
    case KEY_MORE:
        if (pinyin_active() && s_cand_count > CAND_BAR) {
            s_browsing = 1u;
            s_render_dirty = 1u;
        }
        return 0u;
    case KEY_COLLAPSE:
        if (pinyin_active()) {
            s_browsing = 0u;
            s_render_dirty = 1u;
        }
        return 0u;
    case KEY_SHIFT:
        s_uppercase = s_uppercase ? 0u : 1u;
        if (s_chinese) {
            s_pinyin_len = 0u;
            s_pinyin[0] = '\0';
            s_browsing = 0u;
            s_render_dirty = 1u;
        } else {
            refresh_case();
        }
        return 0u;
    case KEY_BACKSPACE:
        if (s_chinese && s_pinyin_len > 0u) {
            s_pinyin_len--;
            s_pinyin[s_pinyin_len] = '\0';
            refresh_candidates();
            if (s_browsing) s_render_dirty = 1u;
        } else {
            backspace_char();
        }
        refresh_input();
        return 0u;
    case KEY_CLEAR:
        s_len = 0u;
        s_text[0] = '\0';
        if (s_chinese) {
            clear_pinyin();
            if (s_browsing) {
                s_browsing = 0u;
                s_render_dirty = 1u;
            }
        }
        refresh_input();
        return 0u;
    case KEY_DONE:
        if (s_chinese && s_pinyin_len > 0u) commit_all_pending();
        if (s_target != 0 && s_target_cap > 0u) str_copy_n(s_target, s_text, s_target_cap);
        {
            const page_back_fn back = (page_back_fn)(uintptr_t)FW_PAGE_BACK;
            (void)back();
        }
        return 0u;
    default:
        break;
    }

    if (code >= KEY_CANDIDATE && code <= KEY_CANDIDATE_END && pinyin_active()) {
        commit_candidate(code - KEY_CANDIDATE);
        if (s_browsing) {
            s_browsing = 0u;
            s_render_dirty = 1u;
        }
        refresh_input();
        return 0u;
    }

    if (code >= 0x20u && code <= 0xFFu) {
        if (pinyin_active() && code >= 'a' && code <= 'z') {
            if (s_pinyin_len + 1u < PINYIN_CAPACITY) {
                s_pinyin[s_pinyin_len++] = (char)code;
                s_pinyin[s_pinyin_len] = '\0';
                refresh_candidates();
            }
        } else if (s_chinese && code == ' ' && s_pinyin_len > 0u) {
            commit_pending_pinyin();
            if (s_browsing) {
                s_browsing = 0u;
                s_render_dirty = 1u;
            }
        } else if (s_len < CAPACITY) {
            if (s_chinese && s_pinyin_len > 0u) commit_pending_pinyin();
            if (s_len < CAPACITY) {
                char c = (char)code;
                if (s_uppercase != 0u && c >= 'a' && c <= 'z') c = (char)(c - ('a' - 'A'));
                s_text[s_len++] = c;
                s_text[s_len] = '\0';
            }
        }
        refresh_input();
    }
    return 0u;
}

/* ---- 生命周期 ---- */

int32_t tt_kbd_on_signal(uint32_t page, uint32_t event, uint32_t payload)
{
    (void)page;
    (void)event;
    (void)payload;
    return 0;
}

int32_t tt_kbd_on_create(uint32_t page, uint32_t root, uint32_t start_data)
{
    const title_create_fn title_create = (title_create_fn)(uintptr_t)FW_LVX_PAGE_TITLE_CREATE;
    const content_create_fn content_create = (content_create_fn)(uintptr_t)FW_LVX_PAGE_CONTENT_CREATE;
    const size_wh_fn set_size_wh = (size_wh_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    const align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    const timer_create_fn timer_create = (timer_create_fn)(uintptr_t)FW_LV_TIMER_CREATE;

    (void)page;
    (void)start_data;
    s_root = (void *)(uintptr_t)root;
    if (root == 0u) return -1;

    s_target = tt_ui_keyboard_buffer();
    s_target_cap = tt_ui_keyboard_capacity();
    if (s_target != 0 && s_target_cap > 1u) {
        str_copy_n(s_text, s_target, sizeof(s_text));
        s_len = str_len(s_text);
    } else {
        s_target = 0;
        s_text[0] = '\0';
        s_len = 0u;
    }
    s_uppercase = 1u;
    s_chinese = 0u;
    s_browsing = 0u;
    s_symbols = 0u;
    s_pinyin_len = 0u;
    s_pinyin[0] = '\0';
    s_render_dirty = 0u;

    (void)title_create(s_root, "输入", 0u, 0, 0);
    s_content = content_create(s_root);
    if (s_content == 0) return -1;
    set_size_wh(s_content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(s_content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);

    if (s_timer == 0 && timer_create != 0) {
        s_timer = timer_create((void *)kbd_timer_cb, 20u, 0u);
    }
    return render_keyboard(s_content);
}

int32_t tt_kbd_on_resume(uint32_t page)
{
    (void)page;
    refresh_input();
    return 0;
}

int32_t tt_kbd_on_pause(uint32_t page)
{
    (void)page;
    return 0;
}

int32_t tt_kbd_on_destroy(uint32_t page)
{
    (void)page;
    return 0;
}

int32_t tt_kbd_on_ui_destroy(uint32_t page)
{
    uint32_t i;
    (void)page;
    s_root = 0;
    s_content = 0;
    s_input = 0;
    s_shift_label = 0;
    s_render_dirty = 0u;
    for (i = 0; i < 26u; i++) s_letter_labels[i] = 0;
    for (i = 0; i < MAX_CAND; i++) s_cand_labels[i] = 0;
    return 0;
}
