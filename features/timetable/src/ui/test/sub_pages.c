/*
 * sub_pages.c — 表单二级设置页（日期时间 / 重复规则 / 提醒设置）
 *
 * 对应手机端日程创建的三个子页面：
 *   - TT_PAGE_DATETIME：开始 / 结束 的年月日时分调节
 *   - TT_PAGE_REPEAT：永不 / 每天 / 每周 / 每月 / 每年 / 自定义（天/周/月/年 + 每N）
 *   - TT_PAGE_REMIND：提醒开关 + 9 档预设 + 自定义分钟/小时/天
 */
#include <stdint.h>

#include "firmware.h"
#include "layout.h"
#include "schedule_store.h"
#include "ui.h"

typedef void *(*title_create_fn)(void *root, const char *text, uint32_t flags, void *cb, void *user);
typedef void *(*content_create_fn)(void *root);
typedef void (*set_size_fn)(void *obj, int32_t w, int32_t h);
typedef void (*align_fn)(void *obj, uint32_t align, int32_t x, int32_t y);
typedef void (*align_to_fn)(void *obj, void *base, uint32_t align, int32_t x, int32_t y);
typedef int32_t (*page_back_fn)(void);

static void *s_dt_label;
static void *s_rpt_label;
static void *s_rmd_label;

static uint8_t days_in_month(uint16_t y, uint8_t m)
{
    static const uint8_t dm[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m < 1u || m > 12u) return 30u;
    if (m == 2u && ((y % 4u == 0u && y % 100u != 0u) || (y % 400u == 0u))) return 29u;
    return dm[m - 1u];
}

/* ==================== 1. 日期时间页 (TT_PAGE_DATETIME) ==================== */

static void refresh_dt(void)
{
    tt_schedule *d = tt_ui_draft();
    int is_end = tt_ui_datetime_is_end();
    if (s_dt_label == 0) return;
    if (is_end) {
        tt_ui_label_set(s_dt_label,
            tt_ui_datetime_text(d->end_year, d->end_month, d->end_day,
                                d->end_hour, d->end_min, d->all_day));
    } else {
        tt_ui_label_set(s_dt_label,
            tt_ui_datetime_text(d->start_year, d->start_month, d->start_day,
                                d->start_hour, d->start_min, d->all_day));
    }
}

static void on_dt_row(uint32_t index)
{
    tt_schedule *d = tt_ui_draft();
    int is_end = tt_ui_datetime_is_end();
    uint16_t *py = is_end ? &d->end_year : &d->start_year;
    uint8_t *pm = is_end ? &d->end_month : &d->start_month;
    uint8_t *pd = is_end ? &d->end_day : &d->start_day;
    uint8_t *ph = is_end ? &d->end_hour : &d->start_hour;
    uint8_t *pmin = is_end ? &d->end_min : &d->start_min;
    uint8_t maxd;

    switch (index) {
    case 0u: *py = (*py >= 2099u) ? 2026u : (uint16_t)(*py + 1u); break;
    case 1u: *py = (*py <= 2024u) ? 2024u : (uint16_t)(*py - 1u); break;
    case 2u: *pm = (*pm >= 12u) ? 1u : (uint8_t)(*pm + 1u); break;
    case 3u: *pm = (*pm <= 1u) ? 12u : (uint8_t)(*pm - 1u); break;
    case 4u:
        maxd = days_in_month(*py, *pm);
        *pd = (*pd >= maxd) ? 1u : (uint8_t)(*pd + 1u);
        break;
    case 5u:
        maxd = days_in_month(*py, *pm);
        *pd = (*pd <= 1u) ? maxd : (uint8_t)(*pd - 1u);
        break;
    case 6u: *ph = (uint8_t)((*ph + 1u) % 24u); break;
    case 7u: *ph = (uint8_t)((*ph + 23u) % 24u); break;
    case 8u: *pmin = (uint8_t)((*pmin + 5u) % 60u); break;
    case 9u: *pmin = (uint8_t)((*pmin + 1u) % 60u); break;
    case 10u:
        ((page_back_fn)(uintptr_t)FW_PAGE_BACK)();
        return;
    default:
        return;
    }
    maxd = days_in_month(*py, *pm);
    if (*pd > maxd) *pd = maxd;
    refresh_dt();
}

int32_t tt_dt_on_signal(uint32_t p, uint32_t e, uint32_t pl) { (void)p; (void)e; (void)pl; return 0; }
int32_t tt_dt_on_resume(uint32_t p) { (void)p; refresh_dt(); return 0; }
int32_t tt_dt_on_pause(uint32_t p) { (void)p; return 0; }
int32_t tt_dt_on_destroy(uint32_t p) { (void)p; return 0; }
int32_t tt_dt_on_ui_destroy(uint32_t p) { (void)p; s_dt_label = 0; return 0; }

int32_t tt_dt_on_create(uint32_t page, uint32_t root, uint32_t start_data)
{
    title_create_fn title_create = (title_create_fn)(uintptr_t)FW_LVX_PAGE_TITLE_CREATE;
    content_create_fn content_create = (content_create_fn)(uintptr_t)FW_LVX_PAGE_CONTENT_CREATE;
    set_size_fn set_size = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    align_to_fn align_to = (align_to_fn)(uintptr_t)FW_LV_OBJ_ALIGN_TO;
    void *sroot = (void *)(uintptr_t)root;
    void *content;
    void *prev = 0;
    void *row;
    tt_schedule *d = tt_ui_draft();
    static const char *const names[11] = {
        "年 +1", "年 -1", "月 +1", "月 -1", "日 +1", "日 -1",
        "时 +1", "时 -1", "分 +5", "分 +1", "完成"
    };
    uint32_t i;
    uint32_t count = d->all_day ? 6u : 10u;

    (void)page; (void)start_data;
    if (root == 0u) return -1;
    (void)title_create(sroot, tt_ui_datetime_is_end() ? "结束时间" : "开始时间", 0u, 0, 0);
    content = content_create(sroot);
    if (content == 0) return -1;
    set_size(content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);

    s_dt_label = tt_ui_label_cn(content, " ", 24);
    if (s_dt_label != 0) {
        set_size(s_dt_label, TT_CONTENT_WIDTH - 24, 36);
        align(s_dt_label, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);
        prev = s_dt_label;
    }

    tt_ui_set_handler(on_dt_row);
    for (i = 0; i < count; i++) {
        row = tt_ui_row(content, names[i], "点击调整", i);
        if (row == 0) continue;
        if (prev != 0) align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
        prev = row;
    }
    row = tt_ui_row(content, "完成", "返回编辑页", 10u);
    if (row != 0 && prev != 0) align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
    refresh_dt();
    return 0;
}

/* ==================== 2. 重复页 (TT_PAGE_REPEAT) ==================== */

static void refresh_rpt(void)
{
    if (s_rpt_label != 0) tt_ui_label_set(s_rpt_label, tt_ui_repeat_summary(tt_ui_draft()));
}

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
    }
    refresh_rpt();
}

int32_t tt_rpt_on_signal(uint32_t p, uint32_t e, uint32_t pl) { (void)p; (void)e; (void)pl; return 0; }
int32_t tt_rpt_on_resume(uint32_t p) { (void)p; refresh_rpt(); return 0; }
int32_t tt_rpt_on_pause(uint32_t p) { (void)p; return 0; }
int32_t tt_rpt_on_destroy(uint32_t p) { (void)p; return 0; }
int32_t tt_rpt_on_ui_destroy(uint32_t p) { (void)p; s_rpt_label = 0; return 0; }

int32_t tt_rpt_on_create(uint32_t page, uint32_t root, uint32_t start_data)
{
    title_create_fn title_create = (title_create_fn)(uintptr_t)FW_LVX_PAGE_TITLE_CREATE;
    content_create_fn content_create = (content_create_fn)(uintptr_t)FW_LVX_PAGE_CONTENT_CREATE;
    set_size_fn set_size = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    align_to_fn align_to = (align_to_fn)(uintptr_t)FW_LV_OBJ_ALIGN_TO;
    void *sroot = (void *)(uintptr_t)root;
    void *content;
    void *prev = 0;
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

    (void)page; (void)start_data;
    if (root == 0u) return -1;
    (void)title_create(sroot, "重复", 0u, 0, 0);
    content = content_create(sroot);
    if (content == 0) return -1;
    set_size(content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);

    s_rpt_label = tt_ui_label_cn(content, " ", 22);
    if (s_rpt_label != 0) {
        set_size(s_rpt_label, TT_CONTENT_WIDTH - 24, 34);
        align(s_rpt_label, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);
        prev = s_rpt_label;
    }

    tt_ui_set_handler(on_rpt_row);
    for (i = 0; i < 10u; i++) {
        row = tt_ui_row(content, titles[i], subs[i], i);
        if (row == 0) continue;
        if (prev != 0) align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
        prev = row;
    }
    refresh_rpt();
    return 0;
}

/* ==================== 3. 提醒设置页 (TT_PAGE_REMIND) ==================== */

static void refresh_rmd(void)
{
    if (s_rmd_label != 0) tt_ui_label_set(s_rmd_label, tt_ui_remind_summary(tt_ui_draft()));
}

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
    }
    refresh_rmd();
}

int32_t tt_rmd_on_signal(uint32_t p, uint32_t e, uint32_t pl) { (void)p; (void)e; (void)pl; return 0; }
int32_t tt_rmd_on_resume(uint32_t p) { (void)p; refresh_rmd(); return 0; }
int32_t tt_rmd_on_pause(uint32_t p) { (void)p; return 0; }
int32_t tt_rmd_on_destroy(uint32_t p) { (void)p; return 0; }
int32_t tt_rmd_on_ui_destroy(uint32_t p) { (void)p; s_rmd_label = 0; return 0; }

int32_t tt_rmd_on_create(uint32_t page, uint32_t root, uint32_t start_data)
{
    title_create_fn title_create = (title_create_fn)(uintptr_t)FW_LVX_PAGE_TITLE_CREATE;
    content_create_fn content_create = (content_create_fn)(uintptr_t)FW_LVX_PAGE_CONTENT_CREATE;
    set_size_fn set_size = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    align_to_fn align_to = (align_to_fn)(uintptr_t)FW_LV_OBJ_ALIGN_TO;
    void *sroot = (void *)(uintptr_t)root;
    void *content;
    void *prev = 0;
    void *row;
    static const char *const titles[14] = {
        "提醒开关", "开始时", "5分钟前", "10分钟前", "15分钟前",
        "30分钟前", "1小时前", "1天前", "2天前", "1周前",
        "自定义 +5分", "自定义 +1小时", "自定义 +1天", "完成"
    };
    uint32_t i;

    (void)page; (void)start_data;
    if (root == 0u) return -1;
    (void)title_create(sroot, "提醒设置", 0u, 0, 0);
    content = content_create(sroot);
    if (content == 0) return -1;
    set_size(content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);

    s_rmd_label = tt_ui_label_cn(content, " ", 22);
    if (s_rmd_label != 0) {
        set_size(s_rmd_label, TT_CONTENT_WIDTH - 24, 34);
        align(s_rmd_label, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);
        prev = s_rmd_label;
    }

    tt_ui_set_handler(on_rmd_row);
    for (i = 0; i < 14u; i++) {
        row = tt_ui_row(content, titles[i], i == 0u ? "开/关" : (i == 13u ? "返回" : "选择"), i);
        if (row == 0) continue;
        if (prev != 0) align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
        prev = row;
    }
    refresh_rmd();
    return 0;
}
