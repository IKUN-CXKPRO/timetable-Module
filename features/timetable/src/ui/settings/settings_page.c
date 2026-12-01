/*
 * settings_page.c — 课程表设置页（含「日程同步」入口）
 */
#include <stdint.h>

#include "calendar_store.h"
#include "course_table.h"
#include "firmware.h"
#include "layout.h"
#include "ui.h"
#include "notification.h"

typedef void *(*title_create_fn)(void *root, const char *text, uint32_t flags, void *cb, void *user);
typedef void (*obj_delete_fn)(void *obj);
typedef void (*set_size_fn)(void *obj, int32_t w, int32_t h);
typedef void (*align_fn)(void *obj, uint32_t align, int32_t x, int32_t y);
typedef void (*align_to_fn)(void *obj, void *base, uint32_t align, int32_t x, int32_t y);
typedef void *(*timer_create_fn)(void *cb, uint32_t period_ms, uint32_t user_data);

static void *s_root;
static void *s_content;
static void *s_timer;
static uint32_t s_dirty;
static uint32_t s_sync_pending;
static int s_sync_result = -999;

static int append_num(char *buf, int at, int v)
{
    char tmp[10];
    int k = 0;
    if (v == 0) tmp[k++] = '0';
    while (v > 0 && k < 9) { tmp[k++] = (char)('0' + v % 10); v /= 10; }
    while (k > 0) buf[at++] = tmp[--k];
    return at;
}

static int append_str(char *buf, int at, const char *s, int cap)
{
    while (*s != '\0' && at + 1 < cap) buf[at++] = *s++;
    return at;
}

static void on_settings_row(uint32_t index)
{
    if (index == 0u) {
        s_sync_pending = 1u;
    } else if(index>=4u && index<=6u) {
        tt_course_options_open(index-4u);tt_ui_goto(TT_PAGE_COURSE_OPTIONS);
    }
}

static void build_settings_content(void *content)
{
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    align_to_fn align_to = (align_to_fn)(uintptr_t)FW_LV_OBJ_ALIGN_TO;
    static tt_course_table tbl;
    char sync_sub[40];
    char stat_sub[40];
    void *prev;
    void *row;
    int at = 0;

    (void)tt_course_table_load(&tbl);
    tt_ui_set_handler(on_settings_row);

    if (s_sync_result == -999) {
        at = append_str(sync_sub, at, "立即同步课程到系统日历", sizeof(sync_sub));
    } else if (s_sync_result >= 0) {
        at = append_str(sync_sub, at, "已同步 ", sizeof(sync_sub));
        at = append_num(sync_sub, at, s_sync_result);
        at = append_str(sync_sub, at, " 节课程", sizeof(sync_sub));
    } else {
        int err = cal_last_error();
        at = append_str(sync_sub, at, "同步失败", sizeof(sync_sub));
        if (err < 0) {
            at = append_str(sync_sub, at, " (-", sizeof(sync_sub));
            at = append_num(sync_sub, at, -err);
            at = append_str(sync_sub, at, ")", sizeof(sync_sub));
        }
    }
    sync_sub[at] = '\0';

    row = tt_ui_row(content, "日程同步", sync_sub, 0u);
    if (row != 0) align(row, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);
    prev = row;

    row = tt_ui_row(content, "当前课表", tbl.name[0] ? tbl.name : "未命名", 1u);
    if (row != 0 && prev != 0) {
        align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
        prev = row;
    }

    at = 0;
    at = append_str(stat_sub, at, "共 ", sizeof(stat_sub));
    at = append_num(stat_sub, at, (int)tbl.course_count);
    at = append_str(stat_sub, at, " 门课程 · ", sizeof(stat_sub));
    at = append_num(stat_sub, at, (int)tbl.total_weeks);
    at = append_str(stat_sub, at, " 周", sizeof(stat_sub));
    stat_sub[at] = '\0';
    row = tt_ui_row(content, "课表统计", stat_sub, 2u);
    if (row != 0 && prev != 0) {
        align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
        prev = row;
    }

    row = tt_ui_row(content, "开学日期",
                    tt_ui_date_text(tbl.start_year, tbl.start_month, tbl.start_day), 3u);
    if (row != 0 && prev != 0) {
        align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
    }
    if(row)prev=row;
    char reminders[48];int n=0;
    if(tbl.settings.reminder_on){n=append_str(reminders,n,"已选 ",sizeof(reminders));n=append_num(reminders,n,tbl.settings.count);n=append_str(reminders,n," 个时间",sizeof(reminders));}
    else n=append_str(reminders,n,"关闭",sizeof(reminders));
    reminders[n]=0;
    const char *titles[]={"提醒时间","闹钟提醒","倒计时提醒"};
    const char *values[]={reminders,tt_ui_switch_text(tbl.settings.alarm_on),tt_ui_switch_text(tbl.settings.countdown_on)};
    for(unsigned i=0;i<3;i++){
        row=tt_ui_row(content,titles[i],values[i],4+i);
        if(row && prev)align_to(row,prev,TT_ALIGN_OUT_BOTTOM_MID,0,TT_ROW_GAP);
        if(row)prev=row;
    }

}

static void settings_timer_cb(void *timer)
{
    obj_delete_fn obj_del = (obj_delete_fn)(uintptr_t)FW_LVX_OBJECT_DELETE;
    set_size_fn ss = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    (void)timer;
    if (s_sync_pending) {
        static tt_course_table tbl;
        s_sync_pending = 0u;
        (void)tt_course_table_load(&tbl);
        s_sync_result = tt_course_sync_to_calendar(&tbl);
        s_dirty = 1u;
    }
    if (!s_dirty || s_root == 0) return;
    s_dirty = 0u;
    if (s_content != 0 && obj_del != 0) { obj_del(s_content); s_content = 0; }
    s_content = tt_ui_content_create(s_root);
    if (s_content == 0) return;
    ss(s_content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(s_content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);
    build_settings_content(s_content);
}

int32_t tt_settings_on_signal(uint32_t p, uint32_t e, uint32_t pl) { (void)p; (void)e; (void)pl; return 0; }
int32_t tt_settings_on_resume(uint32_t p) { (void)p; s_dirty = 1u; return 0; }
int32_t tt_settings_on_pause(uint32_t p) {
    (void)p;
    if(s_sync_pending){s_sync_pending=0;tt_notify_calendar_write_cancelled();}
    return 0;
}
int32_t tt_settings_on_destroy(uint32_t p) { (void)p; return 0; }

int32_t tt_settings_on_ui_destroy(uint32_t p)
{
    (void)tt_settings_on_pause(p);
    s_root = 0;
    s_content = 0;
    s_dirty = 0u;
    return 0;
}

int32_t tt_settings_on_create(uint32_t page, uint32_t root, uint32_t start_data)
{
    title_create_fn tc = (title_create_fn)(uintptr_t)FW_LVX_PAGE_TITLE_CREATE;
    set_size_fn ss = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    timer_create_fn tcr = (timer_create_fn)(uintptr_t)FW_LV_TIMER_CREATE;

    (void)page; (void)start_data;
    s_root = (void *)(uintptr_t)root;
    if (root == 0u) return -1;
    s_dirty = 0u;
    (void)tc(s_root, "设置", 0u, 0, 0);
    s_content = tt_ui_content_create(s_root);
    if (s_content == 0) return -1;
    ss(s_content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(s_content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);
    build_settings_content(s_content);
    if (s_timer == 0 && tcr != 0) s_timer = tcr((void *)settings_timer_cb, 20u, 0u);
    return 0;
}

void tt_settings_stop_timer(void)
{
#ifdef FW_LV_TIMER_DELETE
    if(s_timer)((void (*)(void *))(uintptr_t)FW_LV_TIMER_DELETE)(s_timer);
    s_timer=0;
#endif
}
