/*
 * home_page.c — 课程表首页：一个原生页面、一张原生卡片、一个文本组件。
 *
 * 只使用目标固件已恢复的 lvx 原生组件（page_title / page_content /
 * list_row / label），不引入第二套 UI 风格，也不用图片冒充页面。
 */
#include "canopus_module_entry.h"

#include "layout.h"
#include "home_page.h"

static void *s_home_root;

/* 页面信号回调：系统消息进入此处，当前原型不处理业务。 */
static int home_on_signal(struct firmware_page_descriptor *page, uint32_t event,
                          void *payload)
{
    (void)page;
    (void)event;
    (void)payload;
    return 0;
}

static int home_on_create(struct firmware_page_descriptor *page, void *root,
                          void *start_data)
{
    void *title;
    void *content;
    void *card;
    void *label;

    (void)page;
    (void)start_data;

    s_home_root = root;
    if (root == 0) return -1;

    title = canopus_fw_lvx_page_title_create(root, TIMETABLE_PAGE_TITLE, 0u, 0, 0);

    content = canopus_fw_lvx_page_content_create(root);
    if (content != 0) {
        canopus_fw_lvx_object_set_size(content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
        canopus_fw_lvx_object_align(content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);
    }
    if (content == 0) return -1;

    /* 原生卡片：系统列表行样式，标题 + 副标题。 */
    card = canopus_fw_lvx_list_row_create(content, TIMETABLE_PAGE_TITLE, "HelloWorld", 0u);
    if (card != 0) {
        canopus_fw_lv_obj_align_to(card, content, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);
    }

    /* 独立文本组件，与卡片拉开间距。 */
    label = canopus_fw_lvx_label_create(content);
    if (label != 0) {
        canopus_fw_lvx_label_set_text(label, "HelloWorld");
        if (card != 0) {
            canopus_fw_lv_obj_align_to(label, card, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_LABEL_GAP);
        } else {
            canopus_fw_lv_obj_align_to(label, content, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);
        }
    }

    (void)title;
    return 0;
}

static int home_on_resume(struct firmware_page_descriptor *page)
{
    (void)page;
    return 0;
}

static int home_on_pause(struct firmware_page_descriptor *page)
{
    (void)page;
    return 0;
}

static int home_on_destroy(struct firmware_page_descriptor *page)
{
    (void)page;
    s_home_root = 0;
    return 0;
}

/* 页面描述符必须常驻（Supervisor 只拷贝指针数组，不拷贝描述符本体）。 */
static struct firmware_page_descriptor s_home_descriptor;

struct firmware_page_descriptor *timetable_home_page(void)
{
    s_home_descriptor.page_name = (void *)"timetable_home";
    s_home_descriptor.page_id = 0u;
    s_home_descriptor.on_signal = (void *)home_on_signal;
    s_home_descriptor.on_create = (void *)home_on_create;
    s_home_descriptor.on_resume = (void *)home_on_resume;
    s_home_descriptor.on_pause = (void *)home_on_pause;
    s_home_descriptor.on_ui_destroy = (void *)home_on_destroy;
    return &s_home_descriptor;
}
