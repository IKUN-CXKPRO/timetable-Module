/*
 * home_page.c — 课程表首页：一个原生页面、一张原生卡片、一个文本组件。
 *
 * 只用固件自带的 lvx 组件（page_title / page_content / list_row / label），
 * 不引入第二套 UI 风格，也不用图片冒充页面。
 *
 * 调用这些函数时所在上下文就是 UI 线程：本页回调由固件在 UI 事件里发出。
 */
#include <stdint.h>

#include "firmware.h"
#include "layout.h"
#include "home_page.h"

typedef void *(*title_create_fn)(void *root, const char *text, uint32_t flags,
                                 void *cb, void *user);
typedef void *(*content_create_fn)(void *root);
typedef void *(*row_create_fn)(void *parent, const char *title, const char *subtitle,
                               uint8_t trailing);
typedef void *(*label_create_fn)(void *parent);
typedef void (*label_set_text_fn)(void *label, const char *text);
typedef void (*set_size_fn)(void *obj, int32_t w, int32_t h);
typedef void (*align_fn)(void *obj, uint32_t align, int32_t x, int32_t y);
typedef void (*align_to_fn)(void *obj, void *base, uint32_t align, int32_t x, int32_t y);

static void *s_root;

int32_t tt_home_on_signal(uint32_t page, uint32_t event, uint32_t payload)
{
    (void)page;
    (void)event;
    (void)payload;
    return 0;
}

int32_t tt_home_on_create(uint32_t page, uint32_t root, uint32_t start_data)
{
    title_create_fn title_create = (title_create_fn)(uintptr_t)FW_LVX_PAGE_TITLE_CREATE;
    content_create_fn content_create = (content_create_fn)(uintptr_t)FW_LVX_PAGE_CONTENT_CREATE;
    row_create_fn row_create = (row_create_fn)(uintptr_t)FW_LVX_LIST_ROW_CREATE;
    label_create_fn label_create = (label_create_fn)(uintptr_t)FW_LVX_LABEL_CREATE;
    label_set_text_fn label_set_text = (label_set_text_fn)(uintptr_t)FW_LVX_LABEL_SET_TEXT;
    set_size_fn set_size = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    align_to_fn align_to = (align_to_fn)(uintptr_t)FW_LV_OBJ_ALIGN_TO;
    void *content;
    void *card;
    void *label;

    (void)page;
    (void)start_data;

    s_root = (void *)(uintptr_t)root;
    if (root == 0) {
        return -1;
    }

    (void)title_create(s_root, TT_PAGE_TITLE, 0u, 0, 0);

    content = content_create(s_root);
    if (content == 0) {
        return -1;
    }
    set_size(content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);

    /* 原生卡片：系统列表行样式，标题 + 副标题 */
    card = row_create(content, TT_PAGE_TITLE, "HelloWorld", 0u);
    if (card != 0) {
        align_to(card, content, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);
    }

    /* 独立文本组件 */
    label = label_create(content);
    if (label != 0) {
        label_set_text(label, "HelloWorld");
        if (card != 0) {
            align_to(label, card, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_LABEL_GAP);
        } else {
            align_to(label, content, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);
        }
    }
    return 0;
}

int32_t tt_home_on_resume(uint32_t page)
{
    (void)page;
    return 0;
}

int32_t tt_home_on_pause(uint32_t page)
{
    (void)page;
    return 0;
}

int32_t tt_home_on_destroy(uint32_t page)
{
    (void)page;
    return 0;
}

int32_t tt_home_on_ui_destroy(uint32_t page)
{
    (void)page;
    s_root = 0;
    return 0;
}
