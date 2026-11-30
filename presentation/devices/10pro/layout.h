/*
 * layout.h — 10pro 原生 UI 布局常量
 *
 * 与同目录 profile.toml 一一对应；设备端 C 代码只引用这里的名字，
 * 不得在页面里散落裸数字。换机型时替换该目录即可。
 */
#ifndef TIMETABLE_PRESENTATION_10PRO_LAYOUT_H
#define TIMETABLE_PRESENTATION_10PRO_LAYOUT_H

/* LVGL 对齐枚举（与固件 lvx 页面 API 一致）。 */
#define TT_ALIGN_TOP_MID 2u
#define TT_ALIGN_OUT_BOTTOM_MID 14u

#define TT_SCREEN_WIDTH 336
#define TT_SCREEN_HEIGHT 480
#define TT_PAGE_TITLE_HEIGHT 56
#define TT_CONTENT_TOP 56
#define TT_CONTENT_WIDTH 336
#define TT_CONTENT_HEIGHT 424

#define TT_ROW_GAP 8
#define TT_LABEL_GAP 10
#define TT_CARD_TOP 8

/* P67 and N67 share the O66/Q66 date and time selection interaction. */
#define TT_USE_LIST_DATETIME_PICKER 1

#endif /* TIMETABLE_PRESENTATION_10PRO_LAYOUT_H */
