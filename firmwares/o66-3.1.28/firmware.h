/*
 * firmware.h — Xiaomi Smart Band 10 (o66) / 3.1.28 固件 ABI 与地址表
 *
 * 地址来源：精确 3.1.28 AP、Canopus 3.1.28 及 MC 的 3.1.28/3.1.33
 * 全函数匹配记录；疑义入口按本镜像调用点核对，见 symbols/native.json。
 */
#ifndef TIMETABLE_FIRMWARE_H
#define TIMETABLE_FIRMWARE_H

#include <stdint.h>
#include "../../platform/backends/o66/native_ui.h"

#define FW_ID "o66-3.1.28"
#define FW_VERSION "3.1.28"
/* ROM build-property value is newline-terminated, not a standalone C string. */
#define FW_RUNTIME_VERSION_ADDRESS UINT32_C(0x0c64d7ad)
#define FW_AP_SHA256 "fb726472416e99ba11d1c20ce8f0d4f0831a6e9a673d63bb5918e2c3921d8845"

/* Band 10 (o66) 同 Band 11：使用 lvx_list_item + lv_obj_create 容器 */
#define FW_USE_LIST_ITEM_ROW 1
#define FW_USE_OBJ_CONTENT 1
#define FW_FONT_FOR ((uintptr_t)&tt_o66_font)
#define FW_CONTENT_PREPARE tt_o66_content_prepare
#define FW_ROW_PREPARE tt_o66_row_prepare

/* ---- 应用注册 / 桌面 ---- */
#define FW_APP_INSTALL UINT32_C(0x0c4737e9)
#define FW_APP_LOOKUP UINT32_C(0x0c4713dd)
#define FW_APP_LAUNCHER_ADD UINT32_C(0)
#define FW_APP_LAUNCHER_DEL UINT32_C(0)

/* o66 独立桌面图标登记入口（无公开 app_launcher_add） */
#define FW_O66_LAUNCHER 1
#define FW_O66_LAUNCHER_ENTRIES UINT32_C(0x200855f4)
#define FW_O66_LAUNCHER_LOAD_INFO UINT32_C(0x0c29a1f9)
#define FW_O66_LAUNCHER_INSERT_ICON UINT32_C(0x0c29b21d)
#define FW_O66_LAUNCHER_NOTIFY UINT32_C(0x0c4585a5)

/* ---- 设备节点 ---- */
#define FW_REGISTER_DRIVER UINT32_C(0x0c5281d1)
#define FW_REGISTER_DRIVER_NO_MODE 1
#define FW_UNREGISTER_DRIVER UINT32_C(0)

/* ---- 页面 / LVGL(lvx) ---- */
#define FW_LVX_PAGE_TITLE_CREATE UINT32_C(0x0c4f9365)
#define FW_LVX_PAGE_CONTENT_CREATE UINT32_C(0)
#define FW_LVX_LIST_ROW_CREATE UINT32_C(0)
#define FW_LVX_LIST_ROW_TRAILING UINT32_C(0)
#define FW_LVX_LIST_ITEM_CREATE UINT32_C(0x0c372679)
#define FW_LVX_LIST_ITEM_ADD_CONTENT UINT32_C(0x0c3783a5)
#define FW_LV_OBJECT_REMOVE_STYLES UINT32_C(0)
#define FW_LV_OBJECT_PAD_TOP UINT32_C(0x0c2bcc4f)
#define FW_LV_OBJECT_PAD_BOTTOM UINT32_C(0x0c2bcc65)
#define FW_LVX_LIST_PRIMARY_OFFSET UINT32_C(0x5C)
#define FW_LVX_LIST_SECONDARY_OFFSET UINT32_C(0x60)
#define FW_LVX_LABEL_CREATE UINT32_C(0x0c347b8d)
#define FW_LVX_LABEL_SET_TEXT UINT32_C(0x0c34db6d)
#define FW_LVX_OBJECT_SET_SIZE UINT32_C(0x0c2bcc23)
#define FW_LVX_OBJECT_ALIGN UINT32_C(0x0c2bcb6d)
#define FW_LV_OBJ_ALIGN_TO UINT32_C(0x0c2bd39d)
#define FW_PAGE_GOTO UINT32_C(0x0c4e0209)
#define FW_PAGE_FINISH UINT32_C(0x0c44e155)
#define FW_PAGE_BACK UINT32_C(0)
#define FW_O66_PAGE_SYSTEM_BACK UINT32_C(0x0c44e8b1)

/* ---- 通用 LVGL 原语 ---- */
/* Stock wrapper supplies the required zero init-flags pointer in r1. */
#define FW_LV_OBJ_CREATE UINT32_C(0x0c22d6ab)
#define FW_LV_OBJ_ADD_FLAG UINT32_C(0x0c2bb827)
#define FW_LV_OBJ_CLEAR_FLAG UINT32_C(0x0c2bb8b3)
#define FW_LV_OBJ_ADD_EVENT_CB UINT32_C(0x0c2b7c41)
#define FW_LV_EVENT_GET_CODE UINT32_C(0)
#define FW_LV_EVENT_GET_USER_DATA UINT32_C(0)
#define FW_LVX_OBJECT_DELETE UINT32_C(0x0c2bdc49)
#define FW_LVX_STYLE_APPLY ((uintptr_t)&tt_o66_style_apply)
#define FW_LVX_OBJ_STYLE_COLOR UINT32_C(0)
#define FW_LV_OBJ_SET_LOCAL_STYLE_PROP UINT32_C(0x0c2bc985)
#define FW_LV_TIMER_CREATE UINT32_C(0x0c327d6d)
#define FW_LV_TIMER_DELETE UINT32_C(0x0c327ecd)
#define FW_STYLE_HR_NAME UINT32_C(0)
#define FW_STYLE_GET_TEXT_FONT ((uintptr_t)&tt_o66_style_font)
#define FW_FONT_CREATE UINT32_C(0x0c355d69)
#define FW_OBJ_SET_STYLE_TEXT_FONT UINT32_C(0x0c2bce65)
#define FW_STYLE_CLOCK_FACE UINT32_C(0)
#define FW_LV_OBJ_SET_SCROLL_DIR UINT32_C(0x0c2b7911)
#define FW_LV_OBJ_SET_SCROLLBAR_MODE UINT32_C(0x0c2bb97d)
#define FW_LV_OBJ_SCROLL_TO_X UINT32_C(0)

/* LVGL 标志位与事件码 */
#define FW_OBJ_FLAG_HIDDEN UINT32_C(0x0001)
#define FW_OBJ_FLAG_CLICKABLE UINT32_C(0x0002)
#define FW_OBJ_FLAG_SCROLLABLE UINT32_C(0x0010)
#define FW_OBJ_FLAG_SCROLL_ELASTIC UINT32_C(0x0020)
#define FW_OBJ_FLAG_SCROLL_CHAIN UINT32_C(0x0300)
#define FW_OBJ_FLAG_GESTURE_BUBBLE UINT32_C(0x8000)
#define FW_EVENT_LONG_PRESSED UINT32_C(0x0005)
#define FW_EVENT_CLICKED UINT32_C(0x0007)

#define FW_DIR_HOR UINT32_C(0x0003)
#define FW_DIR_VER UINT32_C(0x000C)
#define FW_SCROLLBAR_OFF UINT32_C(0x0000)

/* ---- 时间 ---- */
#define FW_CLOCK_GETTIME UINT32_C(0x0c0ea201)
#define FW_LOCALTIME_R UINT32_C(0)

/* ---- 系统日历（calendar） ---- */
#define FW_CALENDAR_RELOAD UINT32_C(0)
#define FW_CALENDAR_RELOAD_BUFFERED 1

/* ---- 滚轮选择器与按钮（o66 无 zoom_picker，走列表选择器） ---- */
#define FW_ZOOM_PICKER_CREATE UINT32_C(0)
#define FW_ZOOM_PICKER_SET_VISIBLE UINT32_C(0)
#define FW_ZOOM_PICKER_SET_RANGE UINT32_C(0)
#define FW_ZOOM_PICKER_SET_VALUE UINT32_C(0)
#define FW_ZOOM_PICKER_SET_MODE UINT32_C(0)
#define FW_ZOOM_PICKER_TEXT UINT32_C(0)
#define FW_OBJ_SET_WIDTH UINT32_C(0x0c2bcba9)
#define FW_OBJ_CLEAR_STATE UINT32_C(0)
#define FW_OBJ_SET_STYLE_4C8248 UINT32_C(0)
#define FW_OBJ_SET_STYLE_4C8DA0 UINT32_C(0)
#define FW_CONFIRM_BTN_CREATE UINT32_C(0)
#define FW_BTN_SET_SRC UINT32_C(0)
#define FW_IMG_CREATE UINT32_C(0x0c349b1d)
#define FW_IMG_SET_SRC UINT32_C(0x0c34ce11)
#define FW_PICKER_STYLE UINT32_C(0)
#define FW_COLON_FACE_STYLE UINT32_C(0)
#define FW_ALIGN_BOTTOM_MID UINT32_C(5)
#define FW_ALIGN_X_ANCHOR UINT32_C(7)
#define FW_OBJ_FLAG_FLOATING UINT32_C(0x40000)
#define FW_STATE_FOCUSED UINT32_C(2)

/* ---- 系统属性 ---- */
#define FW_PROPERTY_GET UINT32_C(0)

/* ---- 文件 IO ---- */
#define FW_OPEN UINT32_C(0x0c390e1d)
#define FW_CLOSE UINT32_C(0x0c38de05)
#define FW_WRITE UINT32_C(0x0c38f911)
#define FW_READ UINT32_C(0x0c38f8d1)
#define FW_LSEEK UINT32_C(0x0c38f273)
#define FW_FSYNC UINT32_C(0x0c38f959)
#define FW_UNLINK UINT32_C(0x0c391819)
#define FW_RENAME UINT32_C(0x0c390409)
/* Native mkdir(path, mode); never bind statfs here. */
#define FW_MKDIR UINT32_C(0x0c39034d)

/* ---- 堆 / errno ---- */
#define FW_HEAP_MALLOC UINT32_C(0x0c121dc9)
#define FW_HEAP_ZALLOC UINT32_C(0x0c121d75)
#define FW_HEAP_FREE UINT32_C(0x0c11eee9)
#define FW_ERRNO_LOCATION UINT32_C(0x0c112e01)

struct fw_file_operations {
    void *open;
    void *close;
    void *read;
    void *write;
    void *lseek;
    void *ioctl;
    uint32_t reserved[6];
};

/* ======================================================================== */
/* 页面描述符：116B (o66_native_v1.h)                                        */
/* ======================================================================== */
#define FW_PAGE_SIZE 116
#define FW_PAGE_OFF_NAME UINT32_C(0x10)
#define FW_PAGE_OFF_ID UINT32_C(0x14)
#define FW_PAGE_OFF_ON_SIGNAL UINT32_C(0x34)
#define FW_PAGE_OFF_ON_CREATE UINT32_C(0x4C)
#define FW_PAGE_OFF_ON_RESUME UINT32_C(0x50)
#define FW_PAGE_OFF_ON_PAUSE UINT32_C(0x5C)
#define FW_PAGE_OFF_ON_DESTROY UINT32_C(0x60)
#define FW_PAGE_OFF_ON_UI_DESTROY UINT32_C(0x64)

/* ======================================================================== */
/* 应用描述符：64B (o66_native_v1.h)                                         */
/* ======================================================================== */
#define FW_APP_META_SIZE 64
#define FW_APP_OFF_PKG UINT32_C(0x08)
#define FW_APP_OFF_ICON UINT32_C(0x0C)
#define FW_APP_OFF_ID UINT32_C(0x10)
#define FW_APP_OFF_NAME_CB UINT32_C(0x1C)

static inline void fw_put32(void *base, uint32_t offset, uint32_t value)
{
    *(volatile uint32_t *)((uint8_t *)base + offset) = value;
}

static inline void fw_put16(void *base, uint32_t offset, uint16_t value)
{
    *(volatile uint16_t *)((uint8_t *)base + offset) = value;
}

#endif /* TIMETABLE_FIRMWARE_H */
