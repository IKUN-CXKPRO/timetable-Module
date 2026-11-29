/*
 * schedule_store.h — 日程本地存储接口
 */
#ifndef TIMETABLE_SCHEDULE_STORE_H
#define TIMETABLE_SCHEDULE_STORE_H

#include <stdint.h>

#define TT_NAME_MAX 32
#define TT_PLACE_MAX 32
#define TT_NOTE_MAX 64
#define TT_MAX_SCHEDULES 16

enum {
    TT_EVT_SCHEDULE = 0,
    TT_EVT_BIRTHDAY = 1,
    TT_EVT_ANNIVERSARY = 2,
    TT_EVT_COUNTDOWN = 3,
};

enum {
    TT_RPT_NEVER = 0,
    TT_RPT_DAILY = 1,
    TT_RPT_WEEKLY = 2,
    TT_RPT_MONTHLY = 3,
    TT_RPT_YEARLY = 4,
    TT_RPT_CUSTOM = 5,
};

enum {
    TT_FREQ_DAY = 0,
    TT_FREQ_WEEK = 1,
    TT_FREQ_MONTH = 2,
    TT_FREQ_YEAR = 3,
};

typedef struct {
    char name[TT_NAME_MAX];
    char place[TT_PLACE_MAX];
    char note[TT_NOTE_MAX];
    uint8_t event_type;
    uint8_t all_day;
    uint16_t start_year;
    uint8_t start_month;
    uint8_t start_day;
    uint8_t start_hour;
    uint8_t start_min;
    uint16_t end_year;
    uint8_t end_month;
    uint8_t end_day;
    uint8_t end_hour;
    uint8_t end_min;
    uint8_t repeat_type;
    uint8_t repeat_freq;
    uint8_t repeat_interval;
    uint8_t remind_enabled;
    uint16_t remind_min;
    uint8_t alarm;
    uint8_t countdown;
} tt_schedule;

/* 读取全部日程，返回读取条数（0..capacity）。 */
int tt_store_load(tt_schedule *out, int capacity);

/* 覆盖写入整份日程表；返回 0 成功，负值失败。 */
int tt_store_save(const tt_schedule *items, int count);

/* 追加一条日程（内部先读再写）；返回 0 成功，负值失败。 */
int tt_store_append(const tt_schedule *item);

/* 更新第 index 条日程；返回 0 成功，负值失败。 */
int tt_store_update(int index, const tt_schedule *item);

/* 删除第 index 条日程；返回 0 成功，负值失败。 */
int tt_store_delete(int index);

/* 取当前本地时间（HH:MM）和日期（YYYY-MM-DD），供表单预设默认值。 */
void tt_clock_now(uint8_t *hour, uint8_t *minute);
void tt_clock_today(uint16_t *year, uint8_t *month, uint8_t *day);
int32_t *tt_localtime_r(const void *timep, int32_t *tm);

/* 按当前时间填充一条默认日程（name="test"，开始=+1 分，结束=+2 分）。 */
void tt_schedule_preset(tt_schedule *item);

#endif /* TIMETABLE_SCHEDULE_STORE_H */
