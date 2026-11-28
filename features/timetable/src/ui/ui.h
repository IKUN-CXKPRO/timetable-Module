/*
 * ui.h — 页面间共用的小工具（跳转、行控件、标签、跨页草稿）
 */
#ifndef TIMETABLE_UI_H
#define TIMETABLE_UI_H

#include <stdint.h>

#include "firmware.h"
#include "schedule_store.h"

/* 页面索引，必须与 app.c 的描述符顺序一致 */
#define TT_PAGE_HOME 0u
#define TT_PAGE_TEST 1u
#define TT_PAGE_FORM 2u
#define TT_PAGE_KEYBOARD 3u
#define TT_PAGE_COUNT 4u

/* LVGL v8 对齐枚举（已按固件取值换算） */
#define TT_ALIGN_TOP_LEFT 1u
#define TT_ALIGN_TOP_MID 2u
#define TT_ALIGN_CENTER 9u
#define TT_ALIGN_OUT_BOTTOM_MID 14u

typedef void (*tt_row_handler)(uint32_t index);

/* 跳转到本模块的某一页（带动画压栈） */
void tt_ui_goto(uint32_t page_index);

/* 设置当前页的行点击处理器；行索引由创建时传入 */
void tt_ui_set_handler(tt_row_handler handler);

/* 创建一行（标题 + 值），index 会作为事件 user_data 回传给处理器 */
void *tt_ui_row(void *parent, const char *title, const char *value, uint32_t index);

/* 创建一个普通标签 */
void *tt_ui_label(void *parent, const char *text);

/* 中文标签：固件默认字体只有 ASCII，中文必须从系统样式表借字体 */
void *tt_ui_label_cn(void *parent, const char *text, int px);
void tt_ui_apply_font(void *obj, int want_px);
void *tt_ui_font_for(int want_px);

/* 更新标签文字 */
void tt_ui_label_set(void *label, const char *text);

/* 全模块共用的日程草稿（各页读写同一份） */
tt_schedule *tt_ui_draft(void);

/* 文本帮手：HH:MM / 提醒 / 重复 / 闹钟 的显示名 */
void tt_ui_time_text(char *buf, uint32_t hour, uint32_t minute);

/* "2026-11-28" */
const char *tt_ui_date_text(uint32_t year, uint32_t month, uint32_t day);
const char *tt_ui_remind_text(uint8_t remind);
const char *tt_ui_repeat_text(uint8_t repeat);
const char *tt_ui_alarm_text(uint8_t alarm);

/* 打开键盘页：把输入写进 buffer（容量含结尾 NUL） */
void tt_ui_keyboard_open(char *buffer, uint32_t capacity);
char *tt_ui_keyboard_buffer(void);
uint32_t tt_ui_keyboard_capacity(void);

/* 各页的固件生命周期回调（签名与固件页面描述符一致） */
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

#endif /* TIMETABLE_UI_H */
