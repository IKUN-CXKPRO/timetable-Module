/*
 * firmware.h — Xiaomi Smart Band 11 (q66) / 4.100.188 固件 ABI 与地址表
 *
 * 地址来源：
 *   - Research/Minecraft/targets/symbols/q66-4.100.188.json
 *   - Research/Minecraft/ELF/include/abi/band11_native_v1.h
 *   - 4.100.188 vela_ap.bin (sha256 d8c517e3...) 交叉反汇编核对
 */
#ifndef TIMETABLE_FIRMWARE_H
#define TIMETABLE_FIRMWARE_H

#include <stdint.h>

#define FW_ID "q66-4.100.188"
#define FW_VERSION "4.100.188"
#define FW_AP_SHA256 "d8c517e3e9a7414876492e940e3e9d5b19de35619ceace1c079e3e097499e325"

/* Band 11 使用 lvx_list_item + lv_obj_create 容器，且不依赖 lv_event_get_code 函数指针 */
#define FW_USE_LIST_ITEM_ROW 1
#define FW_USE_OBJ_CONTENT 1

/* ---- 应用注册 / 桌面 ---- */
#define FW_APP_INSTALL UINT32_C(0x0C6B01E1)
#define FW_APP_LAUNCHER_ADD UINT32_C(0x0C54929D)
#define FW_APP_LAUNCHER_DEL UINT32_C(0)
#define FW_APP_LOOKUP UINT32_C(0x0C6B1911)

/* ---- 设备节点：原生包装入口省略 mode 参数 ---- */
#define FW_REGISTER_DRIVER_NO_MODE 1
#define FW_REGISTER_DRIVER UINT32_C(0x0C91DF15)
#define FW_UNREGISTER_DRIVER UINT32_C(0x0C338BDB)

/* ---- 页面 / LVGL(lvx) ---- */
#define FW_LVX_PAGE_TITLE_CREATE UINT32_C(0x0C8AC2DD)
#define FW_LVX_PAGE_CONTENT_CREATE UINT32_C(0)
#define FW_LVX_LIST_ROW_CREATE UINT32_C(0)
#define FW_LVX_LIST_ROW_TRAILING UINT32_C(0)
#define FW_LVX_LIST_ITEM_CREATE UINT32_C(0x0C510AB5)
#define FW_LVX_LIST_ITEM_ADD_CONTENT UINT32_C(0x0C5110A1)
#define FW_LV_OBJECT_REMOVE_STYLES UINT32_C(0x0C386181)
#define FW_LV_OBJECT_PAD_TOP UINT32_C(0x0C38859D)
#define FW_LV_OBJECT_PAD_BOTTOM UINT32_C(0x0C3885B3)
#define FW_LVX_LIST_PRIMARY_OFFSET UINT32_C(0x3C)
#define FW_LVX_LIST_SECONDARY_OFFSET UINT32_C(0x40)
#define FW_LVX_LABEL_CREATE UINT32_C(0x0C3ABCE5)
#define FW_LVX_LABEL_SET_TEXT UINT32_C(0x0C3B4151)
#define FW_LVX_OBJECT_SET_SIZE UINT32_C(0x0C3884ED)
#define FW_LVX_OBJECT_ALIGN UINT32_C(0x0C3880CD)
#define FW_LV_OBJ_ALIGN_TO UINT32_C(0x0C3880F5)
#define FW_PAGE_GOTO UINT32_C(0x0C8F4DC5)
#define FW_PAGE_FINISH UINT32_C(0x0C69FEC1)
#define FW_PAGE_BACK UINT32_C(0x0C6B22D1)

/* ---- 通用 LVGL 原语 ---- */
#define FW_LV_OBJ_CREATE UINT32_C(0x0C385E59) /* one-arg wrapper; 0x0C385E39 requires style-list arg */
#define FW_LV_OBJ_ADD_FLAG UINT32_C(0x0C384965)
#define FW_LV_OBJ_CLEAR_FLAG UINT32_C(0x0C3849F1)
#define FW_LV_OBJ_ADD_EVENT_CB UINT32_C(0x0C380471)
#define FW_LV_EVENT_GET_CODE UINT32_C(0)
#define FW_LV_EVENT_GET_USER_DATA UINT32_C(0)
#define FW_LVX_OBJECT_DELETE UINT32_C(0x0C385785)
#define FW_LVX_STYLE_APPLY UINT32_C(0x0C4FD179)
#define FW_LVX_OBJ_STYLE_COLOR UINT32_C(0x0C3887C9)
#define FW_LV_OBJ_SET_LOCAL_STYLE_PROP UINT32_C(0x0C387BF9)
#define FW_LV_TIMER_CREATE UINT32_C(0x0C3AC7B9)
#define FW_LV_TIMER_DELETE UINT32_C(0x0C3AC909)
#define FW_STYLE_HR_NAME UINT32_C(0)
#define FW_STYLE_GET_TEXT_FONT UINT32_C(0x0C505BF1)
#define FW_OBJ_SET_STYLE_TEXT_FONT UINT32_C(0x0C3887FF)
#define FW_STYLE_CLOCK_FACE UINT32_C(0x200C17D0)
#define FW_LV_OBJ_SET_SCROLL_DIR UINT32_C(0x0C380145)
#define FW_LV_OBJ_SET_SCROLLBAR_MODE UINT32_C(0x0C384AAF)
#define FW_LV_OBJ_SCROLL_TO_X UINT32_C(0x0C385661)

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
#define FW_SCROLLBAR_OFF UINT32_C(0x0003)

/* ---- 时间 ---- */
#define FW_CLOCK_GETTIME UINT32_C(0x0C34D58D)
#define FW_LOCALTIME_R UINT32_C(0x0C34FDFD)

/* ---- 系统日历（calendar） ---- */
#define FW_CALENDAR_RELOAD UINT32_C(0)
#define FW_CALENDAR_RELOAD_BUFFERED 1

/* ---- 滚轮选择器与按钮（保留定义，供统一源码编译） ---- */
#define FW_ZOOM_PICKER_CREATE UINT32_C(0)
#define FW_ZOOM_PICKER_SET_VISIBLE UINT32_C(0)
#define FW_ZOOM_PICKER_SET_RANGE UINT32_C(0)
#define FW_ZOOM_PICKER_SET_VALUE UINT32_C(0)
#define FW_ZOOM_PICKER_SET_MODE UINT32_C(0)
#define FW_ZOOM_PICKER_TEXT UINT32_C(0)
#define FW_OBJ_SET_WIDTH UINT32_C(0x0C388473)
#define FW_OBJ_CLEAR_STATE UINT32_C(0)
#define FW_OBJ_SET_STYLE_4C8248 UINT32_C(0)
#define FW_OBJ_SET_STYLE_4C8DA0 UINT32_C(0)
#define FW_CONFIRM_BTN_CREATE UINT32_C(0x0C69ADBD)
#define FW_BTN_SET_SRC UINT32_C(0x0C69ADED)
#define FW_IMG_CREATE UINT32_C(0x0C3AEC8D)
#define FW_IMG_SET_SRC UINT32_C(0x0C3B342D)
#define FW_PICKER_STYLE UINT32_C(0)
#define FW_COLON_FACE_STYLE UINT32_C(0x200C17D0)
#define FW_ALIGN_BOTTOM_MID UINT32_C(5)
#define FW_ALIGN_X_ANCHOR UINT32_C(7)
#define FW_OBJ_FLAG_FLOATING UINT32_C(0x40000)
#define FW_STATE_FOCUSED UINT32_C(2)

/* ---- 系统属性 ---- */
#define FW_PROPERTY_GET UINT32_C(0x0C4B020D)

/* ---- 文件 IO ---- */
#define FW_OPEN UINT32_C(0x0C342C95)
#define FW_CLOSE UINT32_C(0x0C33822D)
#define FW_WRITE UINT32_C(0x0C33DC8F)
#define FW_READ UINT32_C(0x0C33D7C5)
#define FW_LSEEK UINT32_C(0x0C33D551)
#define FW_FSYNC UINT32_C(0x0C33DCA7)
#define FW_UNLINK UINT32_C(0x0C33DC2D)
#define FW_RENAME UINT32_C(0x0C33D7DD)
#define FW_MKDIR UINT32_C(0x0C33D5A5)

/* ---- 堆 / errno ---- */
#define FW_HEAP_MALLOC UINT32_C(0x0C3513E9)
#define FW_HEAP_ZALLOC UINT32_C(0)
#define FW_HEAP_FREE UINT32_C(0x0C34CD2D)
#define FW_ERRNO_LOCATION UINT32_C(0x0C349539)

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
/* 页面描述符：120B (band11_page)                                            */
/* ======================================================================== */
#define FW_PAGE_SIZE 120
#define FW_PAGE_OFF_NAME UINT32_C(0x10)
#define FW_PAGE_OFF_ID UINT32_C(0x14)
#define FW_PAGE_OFF_ON_SIGNAL UINT32_C(0x34)
#define FW_PAGE_OFF_ON_CREATE UINT32_C(0x4C)
#define FW_PAGE_OFF_ON_RESUME UINT32_C(0x50)
#define FW_PAGE_OFF_ON_PAUSE UINT32_C(0x5C)
#define FW_PAGE_OFF_ON_DESTROY UINT32_C(0x60)
#define FW_PAGE_OFF_ON_UI_DESTROY UINT32_C(0x64)

/* ======================================================================== */
/* 应用描述符：80B (band11_app)                                              */
/* ======================================================================== */
#define FW_APP_META_SIZE 80
#define FW_APP_OFF_PKG UINT32_C(0x0C)
#define FW_APP_OFF_ICON UINT32_C(0x10)
#define FW_APP_OFF_ID UINT32_C(0x14)
#define FW_APP_OFF_NAME_CB UINT32_C(0x24)

static inline void fw_put32(void *base, uint32_t offset, uint32_t value)
{
    *(volatile uint32_t *)((uint8_t *)base + offset) = value;
}

static inline void fw_put16(void *base, uint32_t offset, uint16_t value)
{
    *(volatile uint16_t *)((uint8_t *)base + offset) = value;
}

#endif /* TIMETABLE_FIRMWARE_H */
