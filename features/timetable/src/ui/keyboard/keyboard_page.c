/*
 * keyboard_page.c — Chaos 键盘移植（英文/数字 + 拼音候选）
 *
 * 移植自 Chaos-Module `supervisor/src/keyboard.rs`（AGPL-3.0-only）：布局常数、
 * 键位、输入缓冲、大小写、符号页、拼音候选与上屏规则逐条对应，只是把 Rust
 * 改成 C，并去掉 Chaos 自己的页面/NSH/亮度等业务分支。
 *
 * 版式（与 Chaos 一致）：输入框 y=4；键盘视口一屏 336px、整块 640px，字母键 56x50、
 * 间距 8，可横向拖动；候选条在视口上方（y=56，6 个 38x50 格 + 更多键）；动作条在
 * 视口下方，高 44。
 */
#include <stdint.h>

#include "firmware.h"
#include "layout.h"
#include "pinyin_data.h"
#include "ui.h"

#define CAPACITY 31
#define MAX_CAND 32
#define CAND_BAR 6
#define PINYIN_CAPACITY 8
#define GRID_COLS 6
#define GRID_ROWS 5

/* 键码：可打印字符用 ASCII，功能键用 0x100+ */
#define KEY_SHIFT 0x100u
#define KEY_BACKSPACE 0x101u
#define KEY_CLEAR 0x102u
#define KEY_DONE 0x103u
#define KEY_SYMBOLS 0x104u
#define KEY_CHINESE 0x105u
#define KEY_MORE 0x106u
#define KEY_CANDIDATE 0x200u
#define KEY_BOARD 0x300u   /* 键盘格：0x300 + 格序号，字符在事件时按当前页解析 */

/* 版式常数（Chaos 原值） */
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
#define INPUT_TOP 4

/* ---- 函数指针 ---- */
typedef void *(*obj_create_fn)(void *parent, uint32_t options);
typedef void *(*label_create_fn)(void *parent);
typedef void (*label_set_fn)(void *label, const char *text);
typedef void (*size_fn)(void *obj, int32_t w, int32_t h);
typedef void (*align_fn)(void *obj, uint32_t align, int32_t x, int32_t y);
typedef uint32_t (*flag_fn)(void *obj, uint32_t flag);
typedef uint32_t (*add_event_fn)(void *obj, void *cb, uint32_t code, uint32_t user_data);
typedef uint32_t (*event_get_fn)(uint32_t event);
typedef void (*scroll_dir_fn)(void *obj, uint32_t dir);
typedef void (*scrollbar_fn)(void *obj, uint32_t mode);
typedef int32_t (*page_back_fn)(void);

/* ---- 状态 ---- */
static char s_text[CAPACITY + 1];
static uint32_t s_len;
static uint32_t s_uppercase = 1;
static uint32_t s_chinese;
static uint32_t s_symbols;

static char s_pinyin[PINYIN_CAPACITY];
static uint32_t s_pinyin_len;
static char s_cand[MAX_CAND][4];
static uint32_t s_cand_count;
static uint32_t s_cand_prefix;
static char s_display[CAPACITY + 16];

static void *s_root;
static void *s_input;
static void *s_board;
static void *s_key_labels[36];
static uint32_t s_key_codes[36];
static uint32_t s_key_count;
static void *s_cand_labels[CAND_BAR];
static void *s_action_labels[5];
static void *s_cand_bar;
static void *s_action_keys[5];
static void *s_panel;
static void *s_panel_labels[GRID_COLS * GRID_ROWS];
static void *s_last_label;   /* make_key 里刚创建的标签，供调用方记录句柄 */

static int has_non_ascii(const char *s)
{
    while (*s != '\0') {
        if ((uint8_t)*s >= 0x80u) return 1;
        s++;
    }
    return 0;
}
static char *s_target;       /* 键盘写回的目标缓冲（表单字段） */
static uint32_t s_target_cap;

static const char s_numbers[10] = { '1', '2', '3', '4', '5', '6', '7', '8', '9', '0' };
static const char s_row2[10] = { 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p' };
static const char s_row3[9] = { 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l' };
static const char s_row4[7] = { 'z', 'x', 'c', 'v', 'b', 'n', 'm' };
static const char s_symbols1[10] = { '!', '@', '#', '$', '%', '^', '&', '*', '(', ')' };
static const char s_symbols2[10] = { '_', '-', '+', '=', '[', ']', '{', '}', '\\', '|' };
static const char s_symbols3[9] = { ';', ':', '\'', '"', ',', '.', '<', '>', '/' };
static const char s_symbols4[7] = { '`', '~', ' ', ' ', ' ', ' ', ' ' };

static uint32_t str_len(const char *s)
{
    uint32_t n = 0;
    while (s[n] != '\0') n++;
    return n;
}

static void str_copy_n(char *dst, const char *src, uint32_t cap)
{
    uint32_t i = 0;
    while (i + 1 < cap && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

/* ---- 拼音查表（与 Chaos fill_candidates 同规则）---- */

static void push_chars(const char *bytes, uint32_t bytes_len)
{
    uint32_t i = 0;
    while (i < bytes_len && s_cand_count < MAX_CAND) {
        uint8_t lead = (uint8_t)bytes[i];
        uint32_t width = lead < 0x80 ? 1u
            : ((lead & 0xE0) == 0xC0 ? 2u : ((lead & 0xF0) == 0xE0 ? 3u : 4u));
        uint32_t k;
        int dup = 0;

        if (i + width > bytes_len) break;
        for (k = 0; k < s_cand_count; k++) {
            if (s_cand[k][0] == bytes[i] &&
                s_cand[k][1] == (width > 1 ? bytes[i + 1] : 0) &&
                s_cand[k][2] == (width > 2 ? bytes[i + 2] : 0)) {
                dup = 1;
                break;
            }
        }
        if (!dup) {
            char *slot = s_cand[s_cand_count];
            slot[0] = width > 0 ? bytes[i] : 0;
            slot[1] = width > 1 ? bytes[i + 1] : 0;
            slot[2] = width > 2 ? bytes[i + 2] : 0;
            slot[3] = 0;
            s_cand_count++;
        }
        i += width;
    }
}

static uint32_t prefix_len_of(uint32_t index)
{
    return TT_PINYIN_PREFIX_OFF[index + 1] - TT_PINYIN_PREFIX_OFF[index];
}

static const char *prefix_ptr(uint32_t index)
{
    return TT_PINYIN_PREFIXES + TT_PINYIN_PREFIX_OFF[index];
}

static void fill_candidates(void)
{
    uint32_t i;
    int32_t exact = -1;
    int32_t complete = -1;
    uint32_t prefix_len = 0;

    s_cand_count = 0;
    s_cand_prefix = 0;
    for (i = 0; i < MAX_CAND; i++) {
        s_cand[i][0] = 0;
        s_cand[i][1] = 0;
        s_cand[i][2] = 0;
        s_cand[i][3] = 0;
    }

    if (s_pinyin_len == 0) {
        push_chars(TT_PINYIN_COMMON, str_len(TT_PINYIN_COMMON));
        return;
    }

    for (i = 0; i < TT_PINYIN_COUNT; i++) {
        uint32_t len = prefix_len_of(i);
        const char *prefix = prefix_ptr(i);
        uint32_t k;
        int match = 1;

        if (len > s_pinyin_len) continue;
        for (k = 0; k < len; k++) {
            if (prefix[k] != s_pinyin[k]) { match = 0; break; }
        }
        if (!match) continue;
        if (len == s_pinyin_len) exact = (int32_t)i;
        if (TT_PINYIN_COMPLETE[i] != 0) {
            if (complete < 0 || len > prefix_len_of((uint32_t)complete)) complete = (int32_t)i;
        }
    }

    i = (complete >= 0) ? (uint32_t)complete : (uint32_t)exact;
    if (complete < 0 && exact < 0) return;

    prefix_len = prefix_len_of(i);
    {
        uint32_t a = TT_PINYIN_CANDIDATE_OFF[i];
        uint32_t b = TT_PINYIN_CANDIDATE_OFF[i + 1];
        push_chars(TT_PINYIN_CANDIDATES + a, b - a);
    }
    s_cand_prefix = prefix_len;
}

/* ---- 显示刷新 ---- */

static void refresh_input(void)
{
    uint32_t at = 0;
    uint32_t i;

    for (i = 0; i < s_len && at + 1 < sizeof(s_display); i++) {
        s_display[at++] = s_text[i];
    }
    if (s_chinese && !s_uppercase && s_pinyin_len > 0) {
        s_display[at++] = '|';
        for (i = 0; i < s_pinyin_len && at + 1 < sizeof(s_display); i++) {
            s_display[at++] = s_pinyin[i];
        }
    }
    s_display[at] = '\0';
    if (s_input != 0) {
        const label_set_fn label_set = (label_set_fn)(uintptr_t)FW_LVX_LABEL_SET_TEXT;
        label_set(s_input, at == 0 ? " " : s_display);
    }
}

static void refresh_candidates(void)
{
    const label_set_fn label_set = (label_set_fn)(uintptr_t)FW_LVX_LABEL_SET_TEXT;
    uint32_t i;

    fill_candidates();
    /* 没有候选时整条隐藏，否则一进来就顶着一排空格（真机截图里的第一行） */
    if (s_cand_bar != 0) {
        const flag_fn set_flag = (flag_fn)(uintptr_t)FW_LV_OBJ_ADD_FLAG;
        const flag_fn clear_flag = (flag_fn)(uintptr_t)FW_LV_OBJ_CLEAR_FLAG;
        if (s_cand_count > 0) (void)clear_flag(s_cand_bar, FW_OBJ_FLAG_HIDDEN);
        else (void)set_flag(s_cand_bar, FW_OBJ_FLAG_HIDDEN);
    }
    for (i = 0; i < CAND_BAR; i++) {
        if (s_cand_labels[i] != 0) {
            label_set(s_cand_labels[i], i < s_cand_count ? s_cand[i] : " ");
        }
    }
    for (i = 0; i < GRID_COLS * GRID_ROWS; i++) {
        if (s_panel_labels[i] != 0) {
            label_set(s_panel_labels[i], i < s_cand_count ? s_cand[i] : " ");
        }
    }
    refresh_input();
}

/* ---- 上屏 ---- */

static void commit_candidate(uint32_t index)
{
    uint32_t n = 0;
    uint32_t k;

    if (index >= s_cand_count) return;
    while (n < 4 && s_cand[index][n] != '\0') n++;
    if (n == 0 || s_len + n > CAPACITY) return;
    for (k = 0; k < n; k++) s_text[s_len + k] = s_cand[index][k];
    s_len += n;
    s_text[s_len] = '\0';
    if (s_cand_prefix > 0 && s_cand_prefix <= s_pinyin_len) {
        uint32_t rest = s_pinyin_len - s_cand_prefix;
        for (k = 0; k < rest; k++) s_pinyin[k] = s_pinyin[k + s_cand_prefix];
        s_pinyin_len = rest;
    }
    refresh_candidates();
}

static void commit_raw_pinyin(void)
{
    uint32_t k;
    if (s_pinyin_len == 0) return;
    if (s_len + s_pinyin_len <= CAPACITY) {
        for (k = 0; k < s_pinyin_len; k++) s_text[s_len + k] = s_pinyin[k];
        s_len += s_pinyin_len;
        s_text[s_len] = '\0';
    }
    s_pinyin_len = 0;
    refresh_candidates();
}

static void commit_pending(void)
{
    if (s_pinyin_len == 0) return;
    if (s_cand_count > 0) commit_candidate(0);
    else commit_raw_pinyin();
}

static uint32_t pinyin_active(void)
{
    return s_chinese && !s_uppercase;
}

/* ---- 键位文字刷新（Shift / 符号页）---- */

static char key_char(uint32_t base, uint32_t index)
{
    (void)base;
    if (s_symbols) {
        if (index < 10) return s_symbols1[index];
        if (index < 20) return s_symbols2[index - 10];
        if (index < 29) return s_symbols3[index - 20];
        return s_symbols4[index - 29];
    }
    if (index < 10) return s_numbers[index];
    if (index < 20) {
        char c = s_row2[index - 10];
        return (s_uppercase && !pinyin_active()) ? (char)(c - 32) : c;
    }
    if (index < 29) {
        char c = s_row3[index - 20];
        return (s_uppercase && !pinyin_active()) ? (char)(c - 32) : c;
    }
    {
        char c = s_row4[index - 29];
        return (s_uppercase && !pinyin_active()) ? (char)(c - 32) : c;
    }
}

static void refresh_keys(void)
{
    const label_set_fn label_set = (label_set_fn)(uintptr_t)FW_LVX_LABEL_SET_TEXT;
    char tmp[2];
    uint32_t i;

    for (i = 0; i < s_key_count; i++) {
        if (s_key_labels[i] == 0) continue;
        tmp[0] = key_char(s_key_codes[i], i);
        tmp[1] = '\0';
        label_set(s_key_labels[i], tmp[0] == ' ' ? " " : tmp);
    }
    /* 动作条文案按 Chaos 的规则切换 */
    if (s_action_labels[0] != 0) {
        if (s_chinese) label_set(s_action_labels[0], s_uppercase ? "EN" : "拼");
        else label_set(s_action_labels[0], s_uppercase ? "ABC" : "abc");
    }
    if (s_action_labels[1] != 0) {
        label_set(s_action_labels[1], s_chinese ? "En" : "中");
    }
    if (s_action_labels[2] != 0) {
        label_set(s_action_labels[2], s_symbols ? "abc" : "SYM");
    }
}

/* ---- 事件 ---- */

static uint32_t on_key_event(uint32_t event)
{
    const event_get_fn get_code = (event_get_fn)(uintptr_t)FW_LV_EVENT_GET_CODE;
    const event_get_fn get_user_data = (event_get_fn)(uintptr_t)FW_LV_EVENT_GET_USER_DATA;
    const flag_fn set_flag = (flag_fn)(uintptr_t)FW_LV_OBJ_ADD_FLAG;
    const flag_fn clear_flag = (flag_fn)(uintptr_t)FW_LV_OBJ_CLEAR_FLAG;
    uint32_t key;
    uint32_t i;

    if (get_code(event) != FW_EVENT_CLICKED) return 0;
    key = get_user_data(event);

    if (key >= KEY_CANDIDATE && key < KEY_CANDIDATE + MAX_CAND) {
        commit_candidate(key - KEY_CANDIDATE);
        return 0;
    }
    if (key >= KEY_BOARD && key < KEY_BOARD + 36u) {
        /* 同一格在字母页/符号页是不同字符，所以按格序号现算 */
        key = (uint32_t)(uint8_t)key_char(0u, key - KEY_BOARD);
        if (key == 0u || key == ' ') return 0;
    }

    switch (key) {
    case KEY_DONE:
        commit_pending();
        if (s_target != 0 && s_target_cap > 0) {
            str_copy_n(s_target, s_text, s_target_cap);
        }
        {
            const page_back_fn back = (page_back_fn)(uintptr_t)FW_PAGE_BACK;
            (void)back();
        }
        return 0;
    case KEY_SHIFT:
        s_uppercase = s_uppercase ? 0u : 1u;
        if (s_symbols) s_symbols = 0;
        refresh_keys();
        refresh_candidates();
        return 0;
    case KEY_CHINESE:
        if (s_chinese) {
            /* 中 ↔ EN：中文模式里 UPPERCASE 兼作英文页开关 */
            if (!s_uppercase) s_uppercase = 1;
            else { s_uppercase = 1; s_chinese = 0; }
        } else {
            s_chinese = 1;
            s_uppercase = 0;
        }
        refresh_keys();
        refresh_candidates();
        return 0;
    case KEY_SYMBOLS:
        s_symbols = s_symbols ? 0u : 1u;
        if (s_symbols) { s_chinese = 0; s_uppercase = 1; }
        refresh_keys();
        refresh_candidates();
        return 0;
    case KEY_BACKSPACE:
        if (pinyin_active() && s_pinyin_len > 0) {
            s_pinyin_len--;
            s_pinyin[s_pinyin_len] = '\0';
            refresh_candidates();
            return 0;
        }
        if (s_len > 0) {
            /* 按 UTF-8 字符整体回退 */
            s_len--;
            while (s_len > 0 && ((uint8_t)s_text[s_len] & 0xC0) == 0x80) s_len--;
            s_text[s_len] = '\0';
            refresh_input();
        }
        return 0;
    case KEY_CLEAR:
        s_len = 0;
        s_text[0] = '\0';
        s_pinyin_len = 0;
        refresh_candidates();
        return 0;
    case KEY_MORE:
        if (s_panel != 0) {
            (void)clear_flag(s_panel, FW_OBJ_FLAG_HIDDEN);
        }
        return 0;
    default:
        break;
    }

    if (key >= 0x20u && key < 0x7Fu) {
        char ch = (char)key;
        if (pinyin_active()) {
            char lower = (ch >= 'A' && ch <= 'Z') ? (char)(ch + 32) : ch;
            if (lower >= 'a' && lower <= 'z') {
                if (s_pinyin_len + 1 < PINYIN_CAPACITY) {
                    s_pinyin[s_pinyin_len++] = lower;
                    s_pinyin[s_pinyin_len] = '\0';
                    refresh_candidates();
                    return 0;
                }
            }
        }
        if (ch == ' ') {
            commit_pending();
            if (s_len + 1 <= CAPACITY) {
                s_text[s_len++] = ' ';
                s_text[s_len] = '\0';
            }
            refresh_candidates();
            return 0;
        }
        if (s_len + 1 <= CAPACITY) {
            s_text[s_len++] = ch;
            s_text[s_len] = '\0';
        }
        (void)set_flag;
        (void)i;
        refresh_input();
        return 0;
    }
    return 0;
}

/* ---- 控件构建 ---- */

static void *make_key(void *parent, int32_t w, int32_t h, int32_t x, int32_t y,
                      const char *text, uint32_t keycode)
{
    const obj_create_fn obj_create = (obj_create_fn)(uintptr_t)FW_LV_OBJ_CREATE;
    const size_fn set_size = (size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    const align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    const flag_fn add_flag = (flag_fn)(uintptr_t)FW_LV_OBJ_ADD_FLAG;
    const flag_fn clear_flag = (flag_fn)(uintptr_t)FW_LV_OBJ_CLEAR_FLAG;
    const add_event_fn add_event = (add_event_fn)(uintptr_t)FW_LV_OBJ_ADD_EVENT_CB;
    void *key = obj_create(parent, 0u);
    void *label;

    if (key == 0) return 0;
    set_size(key, w, h);
    (void)clear_flag(key, FW_OBJ_FLAG_SCROLLABLE);
    (void)add_flag(key, FW_OBJ_FLAG_CLICKABLE);
    align(key, TT_ALIGN_TOP_LEFT, x, y);
    label = has_non_ascii(text) ? tt_ui_label_cn(key, text, 22) : tt_ui_label(key, text);
    if (label != 0) align(label, TT_ALIGN_CENTER, 0, 0);
    s_last_label = label;
    (void)add_event(key, (void *)on_key_event, FW_EVENT_CLICKED, keycode);
    return key;
}

int32_t tt_kbd_on_signal(uint32_t page, uint32_t event, uint32_t payload)
{
    (void)page;
    (void)event;
    (void)payload;
    return 0;
}

int32_t tt_kbd_on_create(uint32_t page, uint32_t root, uint32_t start_data)
{
    typedef void *(*title_create_fn)(void *root, const char *text, uint32_t flags, void *cb, void *user);
    typedef void *(*content_create_fn)(void *root);
    const title_create_fn title_create = (title_create_fn)(uintptr_t)FW_LVX_PAGE_TITLE_CREATE;
    const content_create_fn content_create = (content_create_fn)(uintptr_t)FW_LVX_PAGE_CONTENT_CREATE;
    const obj_create_fn obj_create = (obj_create_fn)(uintptr_t)FW_LV_OBJ_CREATE;
    const size_fn set_size = (size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    const align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    const scroll_dir_fn set_dir = (scroll_dir_fn)(uintptr_t)FW_LV_OBJ_SET_SCROLL_DIR;
    const scrollbar_fn set_bar = (scrollbar_fn)(uintptr_t)FW_LV_OBJ_SET_SCROLLBAR_MODE;
    const flag_fn clear_flag = (flag_fn)(uintptr_t)FW_LV_OBJ_CLEAR_FLAG;
    void *content;
    uint32_t i;

    (void)page;
    (void)start_data;
    s_root = (void *)(uintptr_t)root;
    if (root == 0) return -1;

    (void)title_create(s_root, "输入", 0u, 0, 0);
    content = content_create(s_root);
    if (content == 0) return -1;
    set_size(content, 336, TT_CONTENT_HEIGHT);
    align(content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);

    /* 输入框 */
    s_input = tt_ui_label(content, " ");
    if (s_input != 0) align(s_input, TT_ALIGN_TOP_MID, 0, INPUT_TOP);

    /* 键盘视口：一屏 336、整块 640，横向可拖 */
    s_board = obj_create(content, 0u);
    if (s_board != 0) {
        set_size(s_board, 336, VIEWPORT_HEIGHT_PLAIN);
        align(s_board, TT_ALIGN_TOP_LEFT, 0, VIEWPORT_TOP_PLAIN);
        set_dir(s_board, FW_DIR_HOR);
        set_bar(s_board, FW_SCROLLBAR_OFF);
    }

    {
        void *board = s_board != 0 ? obj_create(s_board, 0u) : 0;
        if (board != 0) {
            set_size(board, BOARD_WIDTH, BOARD_HEIGHT_FULL);
            align(board, TT_ALIGN_TOP_LEFT, 0, 0);
            s_key_count = 0;
            for (i = 0; i < 10; i++) {
                s_key_codes[s_key_count] = (uint32_t)(uint8_t)s_numbers[i];
                s_key_labels[s_key_count] = 0;
                s_key_count++;
            }
            for (i = 0; i < 10; i++) s_key_codes[s_key_count++] = (uint32_t)(uint8_t)s_row2[i];
            for (i = 0; i < 9; i++) s_key_codes[s_key_count++] = (uint32_t)(uint8_t)s_row3[i];
            for (i = 0; i < 7; i++) s_key_codes[s_key_count++] = (uint32_t)(uint8_t)s_row4[i];

            for (i = 0; i < s_key_count; i++) {
                uint32_t row = (i < 10) ? 0u : ((i < 20) ? 1u : ((i < 29) ? 2u : 3u));
                uint32_t col = (i < 10) ? i : ((i < 20) ? (i - 10) : ((i < 29) ? (i - 20) : (i - 29)));
                void *key;
                char text[2];
                text[0] = key_char(s_key_codes[i], i);
                text[1] = '\0';
                key = make_key(board, KEY_WIDTH, KEY_HEIGHT,
                               (int32_t)col * (KEY_WIDTH + KEY_GAP),
                               (int32_t)row * ROW_STEP, text, KEY_BOARD + i);
                s_key_labels[i] = (key != 0) ? s_last_label : 0;
            }
        }
    }

    /* 键盘板初始滚动到最左，否则一进来就停在中间（真机截图里正是这个问题） */
    {
        typedef void (*scroll_to_x_fn)(void *obj, int32_t x, uint32_t anim);
        if (s_panel != 0) {
            ((scroll_to_x_fn)(uintptr_t)FW_LV_OBJ_SCROLL_TO_X)(s_panel, 0, 0u);
        }
    }

    /* 动作条：Shift / 中英 / 符号 / 删除 / 完成 */
    {
        int32_t x = 2;
        s_action_keys[0] = make_key(content, 62, ACTION_HEIGHT, x, ACTION_TOP_PLAIN, "abc", KEY_SHIFT);
        s_action_labels[0] = s_last_label;
        x += 64;
        s_action_keys[1] = make_key(content, 62, ACTION_HEIGHT, x, ACTION_TOP_PLAIN, "中", KEY_CHINESE);
        s_action_labels[1] = s_last_label;
        x += 64;
        s_action_keys[2] = make_key(content, 62, ACTION_HEIGHT, x, ACTION_TOP_PLAIN, "SYM", KEY_SYMBOLS);
        s_action_labels[2] = s_last_label;
        x += 64;
        s_action_keys[3] = make_key(content, 62, ACTION_HEIGHT, x, ACTION_TOP_PLAIN, "<", KEY_BACKSPACE);
        s_action_labels[3] = s_last_label;
        x += 64;
        s_action_keys[4] = make_key(content, 62, ACTION_HEIGHT, x, ACTION_TOP_PLAIN, "OK", KEY_DONE);
        s_action_labels[4] = s_last_label;
        /* 这五个键的文案会在 abc/ABC/拼/中/En 之间切换，统一套中文字体，
         * 否则切到中文时那一个键会变成方框 */
        for (i = 0; i < 5u; i++) tt_ui_apply_font(s_action_labels[i], 20);
    }

    /* 候选条：6 格 + 更多 */
    s_cand_bar = obj_create(content, 0u);
    if (s_cand_bar != 0) {
        set_size(s_cand_bar, 336, CAND_BAR_HEIGHT);
        align(s_cand_bar, TT_ALIGN_TOP_LEFT, 0, CAND_BAR_TOP);
        (void)clear_flag(s_cand_bar, FW_OBJ_FLAG_SCROLLABLE);
        for (i = 0; i < CAND_BAR; i++) {
            void *key = make_key(s_cand_bar, CAND_BAR_W, CAND_BAR_HEIGHT,
                                 CAND_BAR_X + (int32_t)i * CAND_BAR_STEP, 0, " ",
                                 KEY_CANDIDATE + i);
            s_cand_labels[i] = (key != 0) ? s_last_label : 0;
            tt_ui_apply_font(s_cand_labels[i], 22);
        }
        (void)make_key(s_cand_bar, CAND_MORE_W, CAND_BAR_HEIGHT,
                       CAND_BAR_X + (int32_t)CAND_BAR * CAND_BAR_STEP, 0, "更多", KEY_MORE);
    }

    s_target = tt_ui_keyboard_buffer();
    s_target_cap = tt_ui_keyboard_capacity();
    if (s_target != 0 && s_target_cap > 1) {
        str_copy_n(s_text, s_target, sizeof(s_text));
        s_len = (uint32_t)str_len(s_text);
    } else {
        s_target = 0;
        s_len = (uint32_t)str_len(s_text);
    }
    refresh_candidates();
    return 0;
}

int32_t tt_kbd_on_resume(uint32_t page)
{
    (void)page;
    refresh_candidates();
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
    (void)page;
    s_root = 0;
    s_input = 0;
    s_board = 0;
    s_cand_bar = 0;
    s_panel = 0;
    return 0;
}
