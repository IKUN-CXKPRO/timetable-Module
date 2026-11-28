/*
 * timetable.h — 课程表模块内部接口
 *
 * 模块结构：
 *   entry.c   构造器注册 /dev/timetable，卸载时反注册
 *   device.c  open/close/read/write；write 在 UI 线程执行应用注册
 *   app.c     页面描述符 + 应用描述符 + app_install + 桌面图标
 */
#ifndef TIMETABLE_H
#define TIMETABLE_H

#include <stdint.h>

#define TT_DATA_DIR "/data/timetable"
#define TT_ICON_PATH TT_DATA_DIR "/timetable_icon.bin"
#define TT_PKG_NAME "com.timetable.app"
#define TT_APP_NAME "环间课程表"
#define TT_DEV_PATH "/dev/timetable"
#define TT_MODULE_NAME "timetable"

/* 状态魔数 'TT01'，脚本侧按词位读取 */
#define TT_STATUS_MAGIC UINT32_C(0x31305454)
#define TT_STATUS_WORDS 4

/* 状态词位：0 魔数 / 1 结果 / 2 app_id / 3 阶段号 */
typedef struct {
    uint32_t magic;
    int32_t result;
    uint32_t app_id;
    uint32_t phase;
} tt_status;

/* 命令字节（写 /dev/timetable 的第一个字节） */
#define TT_CMD_PREPARE_UNLOAD 0x55u /* U: wait for sync owner/BT teardown. */
#define TT_CMD_PING 0x01u    /* 只回报状态，不做动作 */
#define TT_CMD_REGISTER 0x52u /* 注册原生应用并加入桌面 */

void tt_status_reset(void);
void tt_status_set(int32_t result, uint32_t phase);
void tt_status_mark_app(uint32_t app_id);
const volatile tt_status *tt_status_view(void);

/* 注册应用；返回 0 成功。只在 /dev/timetable 的 write 上下文调用。 */
int32_t tt_register_app(void);

/* 已登记的 app_id；0 表示尚未注册。 */
uint32_t tt_registered_app_id(void);

/* 构造/析构（构造器与 module_main 共用，幂等）。 */
void tt_register_driver(void);
void tt_unregister_driver(void);

#endif /* TIMETABLE_H */
