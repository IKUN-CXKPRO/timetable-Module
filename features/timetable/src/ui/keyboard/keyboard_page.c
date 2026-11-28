/*
 * keyboard_page.c — 极简 ASCII 键盘（课程表输入用）
 *
 * 版式参考 Chaos 键盘的分格思路（4 行 × 10 键、右下行放功能键），但只实现
 * 拉丁/数字层：Chaos 完整的拼音候选层需要 IME 解码器与 989 行 Rust 状态机，
 * 尚未移植（见 documentation/research/keyboard-port.md）。
 */
#include <stdint.h>

#include "firmware.h"
#include "layout.h"
#include "ui.h"

#define KEY_W 30
#define KEY_H 32
#define KEY_GAP 2
#define BOARD_X 4
#define BOARD_Y 44

#define K_SPACE 0x100u
#define K_BACK 0x101u
#define K_DONE 0x102u

static void *s_root;
static void *s_text;

static uint32_t text_len(const char *s)
{
    uint32_t n = 0;
    while (s != 0 && s[n] != '\0') n++;
    return n;
}

static void refresh_text(void)
{
    char *buf = tt_ui_keyboard_buffer();
    tt_ui_label_set(s_text, buf != 0 && buf[0] != '\0' ? buf : " ");
}

static uint32_t on_key_event(uint32_t event)
{
    typedef uint32_t (*event_get_fn)(uint32_t event);
    typedef int32_t (*page_back_fn)(void);

    const event_get_fn get_code = (event_get_fn)(uintptr_t)FW_LV_EVENT_GET_CODE;
    const event_get_fn get_user_data = (event_get_fn)(uintptr_t)FW_LV_EVENT_GET_USER_DATA;
    uint32_t key;
    char *buf = tt_ui_keyboard_buffer();
    uint32_t cap = tt_ui_keyboard_capacity();
    uint32_t len;

    if (get_code(event) != FW_EVENT_CLICKED) return 0;
    key = get_user_data(event);

    if (key == K_DONE) {
        const page_back_fn back = (page_back_fn)(uintptr_t)FW_PAGE_BACK;
        (void)back();
        return 0;
    }
    if (buf == 0 || cap == 0u) return 0;

    len = text_len(buf);
    if (key == K_BACK) {
        if (len > 0u) buf[len - 1] = '\0';
    } else if (key == K_SPACE) {
        if (len + 1u < cap) {
            buf[len] = ' ';
            buf[len + 1u] = '\0';
        }
    } else if (key >= 0x20u && key < 0x7Fu) {
        if (len + 1u < cap) {
            buf[len] = (char)key;
            buf[len + 1u] = '\0';
        }
    }
    refresh_text();
    return 0;
}

int32_t tt_kbd_on_signal(uint32_t page, uint32_t event, uint32_t payload)
{
    (void)page;
    (void)event;
    (void)payload;
    return 0;
}

static void make_key(void *parent, const char *text, uint32_t keycode, int x, int y)
{
    typedef void *(*obj_create_fn)(void *parent, uint32_t options);
    typedef void *(*set_size_fn)(void *obj, int32_t w, int32_t h);
    typedef uint32_t (*flag_fn)(void *obj, uint32_t flag);
    typedef void *(*align_fn)(void *obj, uint32_t align, int32_t dx, int32_t dy);
    typedef uint32_t (*add_event_fn)(void *obj, void *cb, uint32_t code, uint32_t user_data);

    obj_create_fn obj_create = (obj_create_fn)(uintptr_t)FW_LV_OBJ_CREATE;
    set_size_fn set_size = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    flag_fn add_flag = (flag_fn)(uintptr_t)FW_LV_OBJ_ADD_FLAG;
    flag_fn clear_flag = (flag_fn)(uintptr_t)FW_LV_OBJ_CLEAR_FLAG;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    add_event_fn add_event = (add_event_fn)(uintptr_t)FW_LV_OBJ_ADD_EVENT_CB;
    void *key = obj_create(parent, 0u);
    void *label;

    if (key == 0) return;
    (void)set_size(key, KEY_W, KEY_H);
    (void)clear_flag(key, FW_OBJ_FLAG_SCROLLABLE);
    (void)add_flag(key, FW_OBJ_FLAG_CLICKABLE);
    (void)align(key, TT_ALIGN_TOP_LEFT, x, y);
    label = tt_ui_label(key, text);
    if (label != 0) {
        (void)align(label, TT_ALIGN_CENTER, 0, 0);
    }
    (void)add_event(key, (void *)on_key_event, FW_EVENT_CLICKED, keycode);
}

int32_t tt_kbd_on_create(uint32_t page, uint32_t root, uint32_t start_data)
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

    static const char *const rows[3] = {
        "1234567890",
        "qwertyuiop",
        "asdfghjkl.",
    };
    static const char row4[7] = { 'z', 'x', 'c', 'v', 'b', 'n', 'm' };
    char tmp[2];
    uint32_t r;
    uint32_t i;

    (void)page;
    (void)start_data;

    s_root = (void *)(uintptr_t)root;
    if (root == 0) return -1;

    (void)title_create(s_root, "输入", 0u, 0, 0);
    content = content_create(s_root);
    if (content == 0) return -1;
    set_size(content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);

    s_text = tt_ui_label(content, " ");
    if (s_text != 0) align_to(s_text, content, TT_ALIGN_TOP_MID, 0, 6);

    for (r = 0; r < 3; r++) {
        for (i = 0; i < 10; i++) {
            tmp[0] = rows[r][i];
            tmp[1] = '\0';
            make_key(content, tmp, (uint32_t)(uint8_t)rows[r][i],
                     BOARD_X + (int)i * (KEY_W + KEY_GAP),
                     BOARD_Y + (int)r * (KEY_H + KEY_GAP));
        }
    }
    for (i = 0; i < 7; i++) {
        tmp[0] = row4[i];
        tmp[1] = '\0';
        make_key(content, tmp, (uint32_t)(uint8_t)row4[i],
                 BOARD_X + (int)i * (KEY_W + KEY_GAP),
                 BOARD_Y + 3 * (KEY_H + KEY_GAP));
    }
    make_key(content, "空格", K_SPACE, BOARD_X + 7 * (KEY_W + KEY_GAP), BOARD_Y + 3 * (KEY_H + KEY_GAP));
    make_key(content, "删除", K_BACK, BOARD_X + 8 * (KEY_W + KEY_GAP), BOARD_Y + 3 * (KEY_H + KEY_GAP));
    make_key(content, "完成", K_DONE, BOARD_X + 9 * (KEY_W + KEY_GAP), BOARD_Y + 3 * (KEY_H + KEY_GAP));

    refresh_text();
    return 0;
}

int32_t tt_kbd_on_resume(uint32_t page)
{
    (void)page;
    refresh_text();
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
    s_text = 0;
    return 0;
}
