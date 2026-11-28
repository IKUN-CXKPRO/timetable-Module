/*
 * home_page.h — 课程表首页（原生页面）
 *
 * 页面只描述“显示什么”，不包含任何固件地址：所有 LVGL 调用都经
 * 目标固件生成的 canopus_fw_lvx_* 封装（firmwares/<target>/canopus/generated）。
 */
#ifndef TIMETABLE_HOME_PAGE_H
#define TIMETABLE_HOME_PAGE_H

#include <stdint.h>

/* 取出当前固件页面描述符（供 launcher 注册使用）。 */
struct firmware_page_descriptor *timetable_home_page(void);

/* 页面标题（UTF-8）。 */
#define TIMETABLE_PAGE_TITLE "课程表"

#endif /* TIMETABLE_HOME_PAGE_H */
