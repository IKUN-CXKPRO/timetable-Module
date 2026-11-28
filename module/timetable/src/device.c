/*
 * device.c — /dev/timetable 的 fops 与命令处理
 *
 * 为什么要有这个设备节点：应用登记（app_install / launcher_add）以及页面对象
 * 创建都必须发生在 UI 线程。Lua 安装器本身跑在 UI 线程，它写本节点时，下面的
 * write 回调就在同一线程执行 —— 这是唯一安全的上行通道。
 */
#include <stdint.h>

#include "firmware.h"
#include "timetable.h"
#include "sync.h"
#include "notification.h"
#include "ui.h"

static volatile tt_status s_status;
static volatile uint8_t s_busy;

void tt_status_reset(void)
{
    s_status.magic = TT_STATUS_MAGIC;
    s_status.result = 0;
    s_status.app_id = 0;
    s_status.phase = 0;
}

void tt_status_set(int32_t result, uint32_t phase)
{
    s_status.magic = TT_STATUS_MAGIC;
    s_status.result = result;
    s_status.phase = phase;
}

void tt_status_mark_app(uint32_t app_id)
{
    s_status.app_id = app_id;
}

const volatile tt_status *tt_status_view(void)
{
    return &s_status;
}

static int tt_open(void *file)
{
    (void)file;
    return 0;
}

static int tt_close(void *file)
{
    (void)file;
    return 0;
}

static int tt_read(void *file, void *buf, uint32_t len)
{
    const volatile uint8_t *src = (const volatile uint8_t *)&s_status;
    uint8_t *dst = (uint8_t *)buf;
    uint32_t i;
    uint32_t size = sizeof(s_status);

    (void)file;
    if (buf == 0 || len == 0u) {
        return 0;
    }
    if (len < size) {
        size = len;
    }
    for (i = 0; i < size; i++) {
        dst[i] = src[i];
    }
    return (int)size;
}

static int tt_write(void *file, const void *buf, uint32_t len)
{
    const uint8_t *cmd = (const uint8_t *)buf;

    (void)file;
    if (buf == 0 || len == 0u) {
        return 0;
    }
    /* 重入保护：launcher_add 期间固件可能再次触发写入，静默丢弃 */
    if (s_busy != 0u) {
        return 0;
    }
    s_busy = 1;

    switch (cmd[0]) {
    case TT_CMD_PREPARE_UNLOAD:
        tt_notify_stop();
        tt_ui_stop_timers();
        tt_status_set(tt_sync_prepare_unload(), 0x55u);
        break;
    case TT_CMD_REGISTER:
        (void)tt_register_app();
        break;
    case TT_CMD_PING:
        tt_status_set(0, 1u);
        break;
    default:
        tt_status_set(-4, 2u); /* 未知命令 */
        break;
    }

    s_busy = 0;
    return (int)len;
}

/* fops 表：48B，前 6 槽依次为 open/close/read/write/lseek/ioctl */
struct fw_file_operations g_tt_fops = {
    .open = (void *)tt_open,
    .close = (void *)tt_close,
    .read = (void *)tt_read,
    .write = (void *)tt_write,
    .lseek = 0,
    .ioctl = 0,
};
