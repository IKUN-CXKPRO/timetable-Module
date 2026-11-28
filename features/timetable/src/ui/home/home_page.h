/*
 * home_page.h — 课程表首页（原生页面）
 *
 * 页面只描述“显示什么”，固件地址全部来自 platform/abi/firmware.h。
 */
#ifndef TIMETABLE_HOME_PAGE_H
#define TIMETABLE_HOME_PAGE_H

#include <stdint.h>

/* 页面标题（UTF-8） */
#define TT_PAGE_TITLE "课程表"

/* 固件页面回调。page = 本页描述符地址，root = 本页根对象。 */
int32_t tt_home_on_create(uint32_t page, uint32_t root, uint32_t start_data);
int32_t tt_home_on_resume(uint32_t page);
int32_t tt_home_on_pause(uint32_t page);
int32_t tt_home_on_destroy(uint32_t page);
int32_t tt_home_on_ui_destroy(uint32_t page);
int32_t tt_home_on_signal(uint32_t page, uint32_t event, uint32_t payload);

#endif /* TIMETABLE_HOME_PAGE_H */
