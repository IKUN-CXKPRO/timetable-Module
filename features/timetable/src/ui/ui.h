/*
 * ui.h — 页面间共用的小工具（跳转、行控件、标签、跨页草稿）
 */
#ifndef TIMETABLE_UI_H
#define TIMETABLE_UI_H

#include <stdint.h>

#include "firmware.h"
#include "course_table.h"
#include "schedule_store.h"

/* 页面索引，必须与 app.c 的描述符顺序一致 */
#define TT_PAGE_HOME 0u
#define TT_PAGE_TEST 1u
#define TT_PAGE_FORM 2u
#define TT_PAGE_KEYBOARD 3u
#define TT_PAGE_DATETIME 4u
#define TT_PAGE_REPEAT 5u
#define TT_PAGE_REMIND 6u
#define TT_PAGE_DATE 7u
#define TT_PAGE_SETTINGS 8u
#define TT_PAGE_COURSE_DETAIL 9u
#define TT_PAGE_ABOUT 10u
#define TT_PAGE_SYNC 11u
#define TT_PAGE_COURSE_OPTIONS 12u
#define TT_PAGE_COUNT 13u

/* LVGL v8/v9 对齐枚举（已按固件取值换算） */
#define TT_ALIGN_TOP_LEFT 1u
#define TT_ALIGN_TOP_MID 2u
#define TT_ALIGN_CENTER 9u
#define TT_ALIGN_OUT_BOTTOM_MID 14u

typedef void (*tt_row_handler)(uint32_t index);

void tt_ui_goto(uint32_t page_index);
void tt_ui_back(void);
void tt_ui_set_handler(tt_row_handler handler);
void tt_ui_set_long_handler(tt_row_handler handler);

void *tt_ui_row(void *parent, const char *title, const char *value, uint32_t index);
void *tt_ui_content_create(void *root);
uint32_t tt_ui_event_code(uint32_t event);
uint32_t tt_ui_event_user_data(uint32_t event);
void *tt_ui_label(void *parent, const char *text);
void *tt_ui_label_cn(void *parent, const char *text, int px);
void tt_ui_apply_font(void *obj, int want_px);
void *tt_ui_font_for(int want_px);
void tt_ui_label_set(void *label, const char *text);
void tt_ui_highlight_card(void *obj);

void tt_ui_course_detail_open(const tt_course *cr, const tt_course_table *tbl);
const tt_course *tt_ui_course_detail_course(void);
const tt_course_table *tt_ui_course_detail_table(void);

/* 草稿与编辑态 */
tt_schedule *tt_ui_draft(void);
void tt_ui_edit_new(void);
void tt_ui_edit_open(int index, const tt_schedule *item, uint32_t orig_cal_start);
int tt_ui_edit_index(void);
const char *tt_ui_orig_title(void);
uint32_t tt_ui_orig_start(void);

void tt_ui_datetime_open(int is_end);
int tt_ui_datetime_is_end(void);
void tt_ui_home_date_open(uint16_t *py, uint8_t *pm, uint8_t *pd);
int tt_ui_date_targets(uint16_t **py, uint8_t **pm, uint8_t **pd);

/* 文本格式化帮手 */
void tt_ui_time_text(char *buf, uint32_t hour, uint32_t minute);
const char *tt_ui_date_text(uint32_t year, uint32_t month, uint32_t day);
const char *tt_ui_datetime_text(uint16_t y, uint8_t m, uint8_t d,
                                uint8_t hh, uint8_t mm, uint8_t all_day);
const char *tt_ui_event_type_text(uint8_t event_type);
const char *tt_ui_repeat_summary(const tt_schedule *d);
const char *tt_ui_remind_summary(const tt_schedule *d);
const char *tt_ui_switch_text(uint8_t on);

/* 打开键盘页 */
void tt_ui_keyboard_open(char *buffer, uint32_t capacity);
char *tt_ui_keyboard_buffer(void);
uint32_t tt_ui_keyboard_capacity(void);

/* 各页生命周期回调 */
int32_t tt_home_on_create(uint32_t page, uint32_t root, uint32_t start_data);
int32_t tt_home_on_resume(uint32_t page);
int32_t tt_home_on_pause(uint32_t page);
int32_t tt_home_on_destroy(uint32_t page);
int32_t tt_home_on_ui_destroy(uint32_t page);
int32_t tt_home_on_signal(uint32_t page, uint32_t event, uint32_t payload);

int32_t tt_test_on_create(uint32_t page, uint32_t root, uint32_t start_data);
int32_t tt_test_on_resume(uint32_t page);
int32_t tt_test_on_pause(uint32_t page);
int32_t tt_test_on_destroy(uint32_t page);
int32_t tt_test_on_ui_destroy(uint32_t page);
int32_t tt_test_on_signal(uint32_t page, uint32_t event, uint32_t payload);

int32_t tt_form_on_create(uint32_t page, uint32_t root, uint32_t start_data);
int32_t tt_form_on_resume(uint32_t page);
int32_t tt_form_on_pause(uint32_t page);
int32_t tt_form_on_destroy(uint32_t page);
int32_t tt_form_on_ui_destroy(uint32_t page);
int32_t tt_form_on_signal(uint32_t page, uint32_t event, uint32_t payload);

int32_t tt_kbd_on_create(uint32_t page, uint32_t root, uint32_t start_data);
int32_t tt_kbd_on_resume(uint32_t page);
int32_t tt_kbd_on_pause(uint32_t page);
int32_t tt_kbd_on_destroy(uint32_t page);
int32_t tt_kbd_on_ui_destroy(uint32_t page);
int32_t tt_kbd_on_signal(uint32_t page, uint32_t event, uint32_t payload);

int32_t tt_dt_on_create(uint32_t page, uint32_t root, uint32_t start_data);
int32_t tt_dt_on_resume(uint32_t page);
int32_t tt_dt_on_pause(uint32_t page);
int32_t tt_dt_on_destroy(uint32_t page);
int32_t tt_dt_on_ui_destroy(uint32_t page);
int32_t tt_dt_on_signal(uint32_t page, uint32_t event, uint32_t payload);

int32_t tt_rpt_on_create(uint32_t page, uint32_t root, uint32_t start_data);
int32_t tt_rpt_on_resume(uint32_t page);
int32_t tt_rpt_on_pause(uint32_t page);
int32_t tt_rpt_on_destroy(uint32_t page);
int32_t tt_rpt_on_ui_destroy(uint32_t page);
int32_t tt_rpt_on_signal(uint32_t page, uint32_t event, uint32_t payload);

int32_t tt_rmd_on_create(uint32_t page, uint32_t root, uint32_t start_data);
int32_t tt_rmd_on_resume(uint32_t page);
int32_t tt_rmd_on_pause(uint32_t page);
int32_t tt_rmd_on_destroy(uint32_t page);
int32_t tt_rmd_on_ui_destroy(uint32_t page);
int32_t tt_rmd_on_signal(uint32_t page, uint32_t event, uint32_t payload);

int32_t tt_date_on_create(uint32_t page, uint32_t root, uint32_t start_data);
int32_t tt_date_on_resume(uint32_t page);
int32_t tt_date_on_pause(uint32_t page);
int32_t tt_date_on_destroy(uint32_t page);
int32_t tt_date_on_ui_destroy(uint32_t page);
int32_t tt_date_on_signal(uint32_t page, uint32_t event, uint32_t payload);

int32_t tt_settings_on_create(uint32_t page, uint32_t root, uint32_t start_data);
int32_t tt_settings_on_resume(uint32_t page);
int32_t tt_settings_on_pause(uint32_t page);
int32_t tt_settings_on_destroy(uint32_t page);
int32_t tt_settings_on_ui_destroy(uint32_t page);
int32_t tt_settings_on_signal(uint32_t page, uint32_t event, uint32_t payload);

int32_t tt_cd_on_create(uint32_t page, uint32_t root, uint32_t start_data);
int32_t tt_cd_on_resume(uint32_t page);
int32_t tt_cd_on_pause(uint32_t page);
int32_t tt_cd_on_destroy(uint32_t page);
int32_t tt_cd_on_ui_destroy(uint32_t page);
int32_t tt_cd_on_signal(uint32_t page, uint32_t event, uint32_t payload);

int32_t tt_about_on_create(uint32_t page, uint32_t root, uint32_t start_data);
int32_t tt_about_on_resume(uint32_t page);
int32_t tt_about_on_pause(uint32_t page);
int32_t tt_about_on_destroy(uint32_t page);
int32_t tt_about_on_ui_destroy(uint32_t page);
int32_t tt_about_on_signal(uint32_t page, uint32_t event, uint32_t payload);

int32_t tt_sync_on_create(uint32_t page, uint32_t root, uint32_t start_data);
int32_t tt_sync_on_resume(uint32_t page);
int32_t tt_sync_on_pause(uint32_t page);
int32_t tt_sync_on_destroy(uint32_t page);
int32_t tt_sync_on_ui_destroy(uint32_t page);
int32_t tt_sync_on_signal(uint32_t page, uint32_t event, uint32_t payload);
void tt_sync_ui_stop_timer(void);
void tt_course_options_open(unsigned kind);
void tt_options_stop_timer(void);
int32_t tt_options_on_signal(uint32_t,uint32_t,uint32_t);
int32_t tt_options_on_create(uint32_t,uint32_t,uint32_t);
int32_t tt_options_on_resume(uint32_t);
int32_t tt_options_on_pause(uint32_t);
int32_t tt_options_on_destroy(uint32_t);
int32_t tt_options_on_ui_destroy(uint32_t);
void tt_ui_stop_timers(void);
void tt_datetime_stop_timers(void);

#endif /* TIMETABLE_UI_H */
