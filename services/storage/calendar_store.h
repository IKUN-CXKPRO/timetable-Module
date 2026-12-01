/*
 * calendar_store.h — 直接读写系统日历库 /data/app/calendar/calendar.db
 *
 * 库是 UnQLite（KV），键 c_data，值是一串 protobuf 编码的日程项。
 * 本层用模块内嵌的 UnQLite 打开它，读出全部条目、追加、再写回，
 * 因此不会破坏已有日程。
 *
 * 已知字段（真实样本反推）：
 *   1 title  2 ?  3 ?  4 start  5 end  6 ?  7 ?  8 ?  9 ?
 * 未定字段在追加时留默认值，读回时原样保留，不做猜测性赋值。
 */
#ifndef TIMETABLE_CALENDAR_STORE_H
#define TIMETABLE_CALENDAR_STORE_H

#include <stdint.h>
#include "course_settings.h"

#define CAL_MAX_ITEMS 64
#define CAL_TITLE_MAX 48
#define CAL_TEXT_MAX 32

typedef struct {
    char title[CAL_TITLE_MAX];
    char field2[CAL_TEXT_MAX];
    char field3[CAL_TEXT_MAX];
    uint32_t start;
    uint32_t end;
    uint32_t field6;
    uint32_t field7;
    uint32_t field8;
    uint8_t has_field8;
    char field9[CAL_TEXT_MAX];
    /* Module extension 100, ignored safely by stock protobuf decoders. */
    tt_course_settings options;
    uint8_t has_options;
} cal_item;

/* 库文件是否存在及其字节数（-1 打不开） */
int cal_file_size(void);

/* 最近一次 cal_append 的返回值（0 成功） */
int cal_last_error(void);

/* 读取全部条目，返回条数（失败返回负值） */
int cal_load(cal_item *out, int max);

/* 追加一条，成功返回 0 */
int cal_append(const cal_item *item);

/* 按 (old_title, old_start) 替换或删除（new_item == NULL 为删除），成功返回 0 */
int cal_replace(const char *old_title, uint32_t old_start, const cal_item *new_item);

/* 批量写入同步条目（覆盖写入最多 20 条并刷新系统日历），成功返回 0 */
int cal_sync_batch(const cal_item *items, int count);

/* 指定本地日期时间对应的 Unix 时间戳（用固件 localtime_r 反推今天零点，
 * 再按日差偏移，不依赖时区设置） */
/* 最近一次 cal_append 的返回值（0 成功，负值是内部错误码），供测试页排错 */
int cal_last_error(void);

uint32_t cal_at(uint32_t year, uint32_t month, uint32_t day,
                uint32_t hour, uint32_t minute);

/* 今天的 hour:minute（兼容旧调用） */
uint32_t cal_today_at(uint32_t hour, uint32_t minute);

/* 库路径（装配期由 build.py 注入宏 TT_CAL_DB_PATH 时以其为准） */
#ifndef TT_CAL_DB_PATH
#define TT_CAL_DB_PATH "/data/app/calendar/calendar.db"
#endif

#endif /* TIMETABLE_CALENDAR_STORE_H */
