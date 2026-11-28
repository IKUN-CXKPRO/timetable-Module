/*
 * firmware.h — Xiaomi Smart Band 10 Pro / 3.101.043（p67tc）固件 ABI 与地址表
 *
 * 地址来源：Chaos-Module 已审计符号包 `symbol/10p-3.101.043/firmware.h`。
 * 全部条目与 Canopus 目标包 `generated/canopus_veneer.h` 交叉核对一致（两套独立
 * 参考实现给出同一地址），因此这里不再重复逆向。
 *
 * 结构体偏移来源：
 *   - file_operations：Canopus 目标包 types/file_operations.json（48B，逐槽取证）
 *   - 页面描述符 / 应用描述符：Chaos supervisor/src/ipc.rs 的 build_structures()
 *     与 app_lookup / app_install 的逐字段分析
 *
 * 换固件 = 换本文件，业务代码与页面代码不动。
 */
#ifndef TIMETABLE_FIRMWARE_H
#define TIMETABLE_FIRMWARE_H

#include <stdint.h>

#define FW_ID "10p-3.101.043"
#define FW_VERSION "3.101.043"
#define FW_AP_SHA256 "519307675665e4866d722a8119a98589c397b614ac3294cb87bfc86de45756ec"

/* ---- 应用注册 / 桌面 ---- */
#define FW_APP_INSTALL UINT32_C(0x0CA6A30D)         /* int(app_meta*, page_desc**, count) */
#define FW_APP_LAUNCHER_ADD UINT32_C(0x0C513A45)    /* void*(app_id) —— 加入/刷新桌面图标 */
#define FW_APP_LAUNCHER_DEL UINT32_C(0x0C513B2D)    /* 摘掉桌面图标（不动注册表） */
#define FW_APP_LOOKUP UINT32_C(0x0CA69935)          /* void*(app_id) —— 0 表示该 id 空闲 */

/* ---- 设备节点 ---- */
#define FW_REGISTER_DRIVER UINT32_C(0x0C1AFF61)     /* u32(path, fops, mode, priv) */
#define FW_UNREGISTER_DRIVER UINT32_C(0x0C1B002D)

/* ---- 页面 / LVGL(lvx) ---- */
#define FW_LVX_PAGE_TITLE_CREATE UINT32_C(0x0C4CA6C5)
#define FW_LVX_PAGE_CONTENT_CREATE UINT32_C(0x0CA67245)
#define FW_LVX_LIST_ROW_CREATE UINT32_C(0x0C54CA3D)
#define FW_LVX_LIST_ROW_TRAILING UINT32_C(0x0C4C8C61)
#define FW_LVX_LABEL_CREATE UINT32_C(0x0C588F31)
#define FW_LVX_LABEL_SET_TEXT UINT32_C(0x0C589491)
#define FW_LVX_OBJECT_SET_SIZE UINT32_C(0x0C588629)
#define FW_LVX_OBJECT_ALIGN UINT32_C(0x0C589189)
#define FW_LV_OBJ_ALIGN_TO UINT32_C(0x0C588EF1)
#define FW_PAGE_GOTO UINT32_C(0x0CA6C359)
#define FW_PAGE_FINISH UINT32_C(0x0CA6B9E9)
#define FW_PAGE_BACK UINT32_C(0x0CA76FB5)

/* ---- 通用 LVGL 原语（第二颗 die 的 LVGL 宿主，Chaos 已在真机使用） ---- */
#define FW_LV_OBJ_CREATE UINT32_C(0x1C028BB5)
#define FW_LV_OBJ_ADD_FLAG UINT32_C(0x1C028BD9)
#define FW_LV_OBJ_CLEAR_FLAG UINT32_C(0x1C028C85)
#define FW_LV_OBJ_ADD_EVENT_CB UINT32_C(0x0C5883F1)
#define FW_LV_EVENT_GET_CODE UINT32_C(0x0C588211)
#define FW_LV_EVENT_GET_USER_DATA UINT32_C(0x0C588311)
#define FW_LVX_OBJECT_DELETE UINT32_C(0x0C588DE9)
#define FW_LVX_STYLE_APPLY UINT32_C(0x0C4BF899)
#define FW_LVX_OBJ_STYLE_COLOR UINT32_C(0x0C588CB9)
#define FW_LV_OBJ_SET_LOCAL_STYLE_PROP UINT32_C(0x0CAC0BB1)
#define FW_LV_TIMER_DELETE UINT32_C(0x0C588129) /* ChaosConnect L2_TIMER_DELETE */
#define FW_LV_TIMER_CREATE UINT32_C(0x0C587ED1)
#define FW_STYLE_HR_NAME UINT32_C(0x2010CE5C)
/* 字体：从中文字体是从系统样式表里取的（固件用 freetype 动态建字体，没有静态 lv_font_t）。
 * style_get_text_font 由 Chaos 在 043 真机上验证过（它用同一路径给冒号标签设字体）。 */
#define FW_STYLE_GET_TEXT_FONT UINT32_C(0x0C4BF87D)
#define FW_OBJ_SET_STYLE_TEXT_FONT UINT32_C(0x0C588E79)
#define FW_STYLE_CLOCK_FACE UINT32_C(0x2010D2E8)
#define FW_LV_OBJ_SET_SCROLL_DIR UINT32_C(0x0C5884C9)
#define FW_LV_OBJ_SET_SCROLLBAR_MODE UINT32_C(0x1C02CBBD)
#define FW_LV_OBJ_SCROLL_TO_X UINT32_C(0x1C02DFED)

/* LVGL 标志位与事件码 */
#define FW_OBJ_FLAG_HIDDEN UINT32_C(0x0001)
#define FW_OBJ_FLAG_CLICKABLE UINT32_C(0x0002)
#define FW_OBJ_FLAG_SCROLLABLE UINT32_C(0x0010)
#define FW_OBJ_FLAG_SCROLL_ELASTIC UINT32_C(0x0020)
#define FW_OBJ_FLAG_SCROLL_CHAIN UINT32_C(0x0300)
#define FW_OBJ_FLAG_GESTURE_BUBBLE UINT32_C(0x8000)
#define FW_EVENT_LONG_PRESSED UINT32_C(0x0005)
#define FW_EVENT_CLICKED UINT32_C(0x0007)

/* 滚动方向 / 滚动条模式（LVGL v8/v9 取值） */
#define FW_DIR_HOR UINT32_C(0x0003)
#define FW_DIR_VER UINT32_C(0x000C)
#define FW_SCROLLBAR_OFF UINT32_C(0x0003)

/* ---- 时间 ---- */
#define FW_CLOCK_GETTIME UINT32_C(0x0C201FE1)   /* int(clockid, {i64 sec, i32 nsec}) */
#define FW_LOCALTIME_R UINT32_C(0x0C1F49AD)     /* tm*(const time_t*, i32 tm[11]) */

/* ---- 系统日历（calendar） ---- */
#define FW_CALENDAR_RELOAD UINT32_C(0x0C4E4719) /* void(void) 重读 calendar.db 到内存链表并注册提醒 */

/* ---- Chaos 滚轮选择器（zoom_picker）与确认按钮 ---- */
#define FW_ZOOM_PICKER_CREATE UINT32_C(0x0CA67835)
#define FW_ZOOM_PICKER_SET_VISIBLE UINT32_C(0x0CA67A09)
#define FW_ZOOM_PICKER_SET_RANGE UINT32_C(0x0CA67A81)
#define FW_ZOOM_PICKER_SET_VALUE UINT32_C(0x0CA67CB9)
#define FW_ZOOM_PICKER_SET_MODE UINT32_C(0x0CA67851)
#define FW_ZOOM_PICKER_TEXT UINT32_C(0x0CA67A19)
#define FW_OBJ_SET_WIDTH UINT32_C(0x0C588421)
#define FW_OBJ_CLEAR_STATE UINT32_C(0x0C588519)
#define FW_OBJ_SET_STYLE_4C8248 UINT32_C(0x0C588249)
#define FW_OBJ_SET_STYLE_4C8DA0 UINT32_C(0x0C588DA1)
#define FW_CONFIRM_BTN_CREATE UINT32_C(0x0CA48475)
#define FW_BTN_SET_SRC UINT32_C(0x0CA484ED)
#define FW_IMG_CREATE UINT32_C(0x0C588D59)
#define FW_IMG_SET_SRC UINT32_C(0x0C587FA1)
#define FW_PICKER_STYLE UINT32_C(0x2010D300)
#define FW_COLON_FACE_STYLE UINT32_C(0x2010D2E8)
#define FW_ALIGN_BOTTOM_MID UINT32_C(5)
#define FW_ALIGN_X_ANCHOR UINT32_C(7)
#define FW_OBJ_FLAG_FLOATING UINT32_C(0x40000)
#define FW_STATE_FOCUSED UINT32_C(2)

/* ---- 系统属性 ---- */
#define FW_PROPERTY_GET UINT32_C(0x0C3DADB1)    /* int(key, val_buf, default_val) */

/* ---- 文件 IO（脚本侧装载用） ---- */
#define FW_OPEN UINT32_C(0x0C1D0A29)
#define FW_CLOSE UINT32_C(0x0C1B9D81)
#define FW_WRITE UINT32_C(0x0C1D2641)
#define FW_READ UINT32_C(0x0C1D129D)
#define FW_LSEEK UINT32_C(0x0C1D0525)
#define FW_FSYNC UINT32_C(0x0C1D2A7D)
#define FW_UNLINK UINT32_C(0x0C1D2355)
#define FW_RENAME UINT32_C(0x0C1D12E9)
#define FW_MKDIR UINT32_C(0x0C1D05E9)

/* ---- 堆 / errno（UnQLite 移植层需要） ---- */
#define FW_HEAP_MALLOC UINT32_C(0x0C1F903D)
#define FW_HEAP_ZALLOC UINT32_C(0x0C1F90BD)
#define FW_HEAP_FREE UINT32_C(0x0C1F8FF9)
#define FW_ERRNO_LOCATION UINT32_C(0x0C1E45BD)

/* ======================================================================== */
/* file_operations：48B，前 6 槽为 open/close/read/write/lseek/ioctl          */
/* ======================================================================== */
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
/* 页面描述符：116B                                                          */
/* 固件在 on_create(page_desc, root, start_data) 里把本页描述符传回。          */
/* +0x14 打包 (app_id << 16 | page_index)，注册时写入。                       */
/* ======================================================================== */
#define FW_PAGE_SIZE 116
#define FW_PAGE_OFF_NAME UINT32_C(0x10)
#define FW_PAGE_OFF_ID UINT32_C(0x14)
#define FW_PAGE_OFF_ON_SIGNAL UINT32_C(0x34)
#define FW_PAGE_OFF_ON_CREATE UINT32_C(0x4C)
#define FW_PAGE_OFF_ON_RESUME UINT32_C(0x50)
#define FW_PAGE_OFF_ON_PAUSE UINT32_C(0x58)
#define FW_PAGE_OFF_ON_DESTROY UINT32_C(0x5C)
#define FW_PAGE_OFF_ON_UI_DESTROY UINT32_C(0x60)

/* ======================================================================== */
/* 应用描述符：64B（固件 app_install 的第一个参数）                            */
/* ======================================================================== */
#define FW_APP_META_SIZE 64
#define FW_APP_OFF_PKG UINT32_C(0x08)       /* 包名 */
#define FW_APP_OFF_ICON UINT32_C(0x0C)      /* 图标路径（LVGL 图片 bin） */
#define FW_APP_OFF_ID UINT32_C(0x10)        /* u16 app_id（低 16 位） */
#define FW_APP_OFF_NAME_CB UINT32_C(0x1C)   /* const char*(void) 显示名回调 */

/* ---- 读写结构体字段的小工具（严格按偏移写，禁止改成结构体强转） ---- */
static inline void fw_put32(void *base, uint32_t offset, uint32_t value)
{
    *(volatile uint32_t *)((uint8_t *)base + offset) = value;
}

static inline void fw_put16(void *base, uint32_t offset, uint16_t value)
{
    *(volatile uint16_t *)((uint8_t *)base + offset) = value;
}

#endif /* TIMETABLE_FIRMWARE_H */
