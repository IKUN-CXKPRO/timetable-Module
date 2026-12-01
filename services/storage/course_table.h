/*
 * course_table.h — 净室实现的课程表 JSON 解析、内置示例与系统日程同步
 */
#ifndef TIMETABLE_COURSE_TABLE_H
#define TIMETABLE_COURSE_TABLE_H

#include <stdint.h>
#include "course_settings.h"

#define TT_MAX_PERIODS 16
#define TT_MAX_COURSES 48
#define TT_COURSE_JSON_PATH "/data/timetable/courses.json"

typedef struct {
    uint8_t period;
    uint8_t start_hour;
    uint8_t start_min;
    uint8_t end_hour;
    uint8_t end_min;
} tt_period_time;

typedef struct {
    char name[32];
    char teacher[24];
    char room[32];
    char class_name[24];
    uint8_t day;          /* 1=周一 .. 7=周日 */
    uint8_t from;         /* 起始节次 (1-based) */
    uint8_t to;           /* 结束节次 (1-based) */
    uint32_t weeks_mask;  /* bit (w-1) 表示第 w 周有课 */
} tt_course;

typedef struct {
    char name[48];
    uint16_t start_year;
    uint8_t start_month;
    uint8_t start_day;
    uint8_t total_weeks;
    uint8_t period_count;
    tt_period_time periods[TT_MAX_PERIODS];
    uint8_t course_count;
    tt_course courses[TT_MAX_COURSES];
    tt_course_settings settings;
} tt_course_table;

/* 从 /data/timetable/courses.json 读取课表；若文件不存在则写入内置示例 JSON 并解析。 */
int tt_course_table_load(tt_course_table *out);

/* 计算指定公历日期对应的教学周（1..total_weeks，学期外返回 0 或 >total_weeks）。 */
int tt_course_week_of(const tt_course_table *tbl, uint16_t y, uint8_t m, uint8_t d);

/* 查询第 period 节次的起止时间；找到返回 0，未找到返回 -1。 */
int tt_course_period_time(const tt_course_table *tbl, uint8_t period,
                          uint8_t *sh, uint8_t *sm, uint8_t *eh, uint8_t *em);

/* 将未来 7 天内的课程按开始时间从晚到早写入系统日历，使原生列表从早到晚显示。
 * 返回同步条数或负错误码。 */
int tt_course_sync_to_calendar(const tt_course_table *tbl);

#endif /* TIMETABLE_COURSE_TABLE_H */
