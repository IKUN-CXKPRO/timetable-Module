/*
 * schedule_store.h — 课程表/日程条目的本地存储
 *
 * 目前写入本项目自己的存储（/data/timetable/schedules.txt），
 * 不写系统日程库：`/data/app/todolist/todolist.db` 是私有的二进制格式，
 * 写入需要 db_todolist_write 的结构体布局，尚未取证（见 documentation/research）。
 *
 * 文件格式：每行一条，字段用 '|' 分隔
 *   名称|地点|开始时|开始分|结束时|结束分|提醒(0/5/10)|重复(0/1/2)|闹钟(0/1)
 */
#ifndef TIMETABLE_SCHEDULE_STORE_H
#define TIMETABLE_SCHEDULE_STORE_H

#include <stdint.h>

#define TT_MAX_SCHEDULES 16
#define TT_NAME_MAX 24
#define TT_PLACE_MAX 20

typedef struct {
    char name[TT_NAME_MAX];
    char place[TT_PLACE_MAX];
    uint8_t start_hour;
    uint8_t start_min;
    uint8_t end_hour;
    uint8_t end_min;
    uint8_t remind;   /* 0 = 开始时, 5 / 10 = 提前分钟 */
    uint8_t repeat;   /* 0 = 不重复, 1 = 每天, 2 = 工作日 */
    uint8_t alarm;    /* 0 = 关, 1 = 开（闹钟提醒） */
    uint16_t year;    /* 触发日期；为 0 表示老数据，按今天处理 */
    uint8_t month;
    uint8_t day;
} tt_schedule;

/* 读取全部条目，返回条数；文件不存在返回 0。 */
int tt_store_load(tt_schedule *out, int capacity);

/* 覆盖写入全部条目，返回 0 成功。 */
int tt_store_save(const tt_schedule *items, int count);

/* 追加一条，返回 0 成功。 */
int tt_store_append(const tt_schedule *item);

/* 当前本地时间（时/分）。取不到时返回 0 并写 0。 */
void tt_clock_now(uint8_t *hour, uint8_t *minute);
/* 设备本地日期 */
void tt_clock_today(uint16_t *year, uint8_t *month, uint8_t *day);

/* 套用默认预设：名称 test，开始 = 现在 +1 分钟，结束 = 开始 +1 分钟，
 * 提醒 = 开始时，闹钟 = 关。 */
void tt_schedule_preset(tt_schedule *item);

#endif /* TIMETABLE_SCHEDULE_STORE_H */
