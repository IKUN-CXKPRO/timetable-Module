/* Exact N67 / 3.1.190. Canopus and MC corrected native v8 ABI; see README.md. */
#ifndef TIMETABLE_FIRMWARE_H
#define TIMETABLE_FIRMWARE_H

#include <stdint.h>
#include "native_ui.h"
#define FW_REGISTER_DRIVER_NO_MODE 1
#define FW_FONT_FOR ((uintptr_t)&tt_n67_font)
#define FW_EVENT_CODE_FN ((uintptr_t)&tt_n67_event_code)
#define FW_EVENT_USER_DATA_FN ((uintptr_t)&tt_n67_event_user_data)

#define FW_ID "n67-3.1.190"
#define FW_VERSION "3.1.190"
#define FW_AP_SHA256 "3e264bc267431ec71843cc7c2e4acd928b9280ea39ee1cd888636adcebabf82f"

#define FW_APP_INSTALL UINT32_C(0x0c4497cd)
#define FW_APP_LAUNCHER_ADD ((uintptr_t)&tt_n67_launcher_add)
#define FW_APP_LAUNCHER_DEL UINT32_C(0x0c2a47ed)
#define FW_APP_LOOKUP UINT32_C(0x0c4467b5)

#define FW_REGISTER_DRIVER UINT32_C(0x0c4f03f1)
#define FW_UNREGISTER_DRIVER UINT32_C(0x0c37ee93)

#define FW_LVX_PAGE_TITLE_CREATE UINT32_C(0x0c275501)
#define FW_LVX_PAGE_CONTENT_CREATE ((uintptr_t)&tt_n67_content)
#define FW_LVX_LIST_ROW_CREATE ((uintptr_t)&tt_n67_row)
#define FW_LVX_LIST_ROW_TRAILING UINT32_C(0)
#define FW_LVX_LABEL_CREATE ((uintptr_t)&tt_n67_label)
#define FW_LVX_LABEL_SET_TEXT UINT32_C(0x0c263e09)
#define FW_LVX_OBJECT_SET_SIZE UINT32_C(0x0c23af59)
#define FW_LVX_OBJECT_ALIGN UINT32_C(0x0c23afe3)
#define FW_LV_OBJ_ALIGN_TO UINT32_C(0x0c23c8b9)
#define FW_PAGE_GOTO UINT32_C(0x0c49e275)
#define FW_PAGE_FINISH UINT32_C(0x0c44d685)
#define FW_PAGE_BACK ((uintptr_t)&tt_n67_back)

#define FW_LV_OBJ_CREATE UINT32_C(0x0c23f09d)
#define FW_LV_OBJ_ADD_FLAG UINT32_C(0x0c23ba45)
#define FW_LV_OBJ_CLEAR_FLAG UINT32_C(0x0c23babb)
#define FW_LV_OBJ_ADD_EVENT_CB UINT32_C(0x0c241159)
#define FW_LV_EVENT_GET_CODE UINT32_C(0x00000000)
#define FW_LV_EVENT_GET_USER_DATA UINT32_C(0x00000000)
#define FW_LVX_OBJECT_DELETE UINT32_C(0x0c242785)
#define FW_LVX_STYLE_APPLY ((uintptr_t)&tt_n67_style_apply)
#define FW_LVX_OBJ_STYLE_COLOR ((uintptr_t)&tt_n67_bg_color)
#define FW_LV_OBJ_SET_LOCAL_STYLE_PROP ((uintptr_t)&tt_n67_style_prop)
#define FW_LV_TIMER_DELETE UINT32_C(0x0c258699)
#define FW_LV_TIMER_CREATE UINT32_C(0x0c25a289)
#define FW_STYLE_HR_NAME UINT32_C(0x00000000)

#define FW_STYLE_GET_TEXT_FONT ((uintptr_t)&tt_n67_style_font)
#define FW_OBJ_SET_STYLE_TEXT_FONT ((uintptr_t)&tt_n67_text_font)
#define FW_STYLE_CLOCK_FACE UINT32_C(0x00000000)
#define FW_LV_OBJ_SET_SCROLL_DIR UINT32_C(0x0c23ea15)
#define FW_LV_OBJ_SET_SCROLLBAR_MODE UINT32_C(0x0c23e9ef)
#define FW_LV_OBJ_SCROLL_TO_X UINT32_C(0x0c2426b5)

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
#define FW_SCROLLBAR_OFF UINT32_C(0)

#define FW_CLOCK_GETTIME UINT32_C(0x0c0bb095)
#define FW_LOCALTIME_R UINT32_C(0x0c0f12d5)

#define FW_CALENDAR_RELOAD UINT32_C(0x00000000)
#define FW_CALENDAR_RELOAD_BUFFERED 1

#define FW_ZOOM_PICKER_CREATE UINT32_C(0x0c4349d5)
#define FW_ZOOM_PICKER_SET_VISIBLE ((uintptr_t)&tt_n67_picker_visible)
#define FW_ZOOM_PICKER_SET_RANGE UINT32_C(0x0c434a55)
#define FW_ZOOM_PICKER_SET_VALUE UINT32_C(0x0c4349f1)
#define FW_ZOOM_PICKER_SET_MODE ((uintptr_t)&tt_n67_picker_mode)
#define FW_ZOOM_PICKER_TEXT UINT32_C(0x0c43ba45)
#define FW_OBJ_SET_WIDTH ((uintptr_t)&tt_n67_width)
#define FW_OBJ_CLEAR_STATE UINT32_C(0x00000000)
#define FW_OBJ_SET_STYLE_4C8248 ((uintptr_t)&tt_n67_text_align)
#define FW_OBJ_SET_STYLE_4C8DA0 ((uintptr_t)&tt_n67_text_opacity)
#define FW_CONFIRM_BTN_CREATE UINT32_C(0x0c43da65)
#define FW_BTN_SET_SRC ((uintptr_t)&tt_n67_button_source)
#define FW_IMG_CREATE UINT32_C(0x0c25eba1)
#define FW_IMG_SET_SRC ((uintptr_t)&tt_n67_image_source)
#define FW_PICKER_STYLE UINT32_C(1)
#define FW_COLON_FACE_STYLE UINT32_C(0x00000000)
#define FW_ALIGN_BOTTOM_MID UINT32_C(5)
#define FW_ALIGN_X_ANCHOR UINT32_C(7)
#define FW_OBJ_FLAG_FLOATING UINT32_C(0x40000)
#define FW_STATE_FOCUSED UINT32_C(2)

#define FW_PROPERTY_GET UINT32_C(0x0c49d7c1)

#define FW_OPEN UINT32_C(0x0c37e30d)
#define FW_CLOSE UINT32_C(0x0c37dba5)
#define FW_WRITE UINT32_C(0x0c37f0fd)
#define FW_READ UINT32_C(0x0c37f459)
#define FW_LSEEK UINT32_C(0x0c37e1f5)
#define FW_FSYNC UINT32_C(0x0c37fe21)
#define FW_UNLINK UINT32_C(0x0c37fe01)
#define FW_RENAME UINT32_C(0x0c37f491)
#define FW_MKDIR UINT32_C(0x0c37e249)

#define FW_HEAP_MALLOC UINT32_C(0x0c0f1171)
#define FW_HEAP_ZALLOC UINT32_C(0x00000000)
#define FW_HEAP_FREE UINT32_C(0x0c0f0791)
#define FW_ERRNO_LOCATION UINT32_C(0x0c0e4121)

struct fw_file_operations {
    void *open;
    void *close;
    void *read;
    void *write;
    void *lseek;
    void *ioctl;
    uint32_t reserved[6];
};

#define FW_PAGE_SIZE UINT32_C(0x00000070)
#define FW_PAGE_OFF_NAME UINT32_C(0x10)
#define FW_PAGE_OFF_ID UINT32_C(0x14)
#define FW_PAGE_OFF_ON_SIGNAL UINT32_C(0x00000030)
#define FW_PAGE_OFF_ON_CREATE UINT32_C(0x00000048)
#define FW_PAGE_OFF_ON_RESUME UINT32_C(0x0000004c)
#define FW_PAGE_OFF_ON_PAUSE UINT32_C(0x58)
#define FW_PAGE_OFF_ON_DESTROY UINT32_C(0x5C)
#define FW_PAGE_OFF_ON_UI_DESTROY UINT32_C(0x60)

#define FW_APP_META_SIZE UINT32_C(0x0000003c)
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

#endif
