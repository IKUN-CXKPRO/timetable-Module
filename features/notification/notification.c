/* Native notice construction derived from Canopus manager/target/
 * canopus_manager_target.c (AGPL-3.0-only); see third_party/SOURCES.md.
 * Firmware copies strings, but borrows user context. Keep that context in
 * firmware-owned heap so notification records can outlive module unload.
 */
#include <stdint.h>
#include "firmware.h"
#include "notification_abi.h"
#include "notification.h"

_Static_assert(NOTIFY_MESSAGE_SIZE % 8u == 0, "notification alignment");
_Static_assert(NOTIFY_CONTEXT_OFFSET + 4u <= NOTIFY_MESSAGE_SIZE, "notification context slot");
#ifndef NOTIFY_TITLE_OFFSET
#define NOTIFY_TITLE_OFFSET 12u
#define NOTIFY_SOURCE_OFFSET 16u
#endif
_Static_assert(NOTIFY_TITLE_OFFSET + 4u <= NOTIFY_MESSAGE_SIZE, "notification title slot");
_Static_assert(NOTIFY_SOURCE_OFFSET + 4u <= NOTIFY_MESSAGE_SIZE, "notification source slot");
static uint32_t pending[7];
static uint32_t enabled;
static void *ui_timer;
static uint8_t *contexts;
static uint32_t serial;

static void put32(uint8_t *p, uint32_t n)
{
    p[0]=(uint8_t)n; p[1]=(uint8_t)(n>>8);
    p[2]=(uint8_t)(n>>16); p[3]=(uint8_t)(n>>24);
}
static void enqueue(uint32_t kind)
{
    if (__atomic_load_n(&enabled, __ATOMIC_ACQUIRE))
        __atomic_fetch_add(&pending[kind], 1u, __ATOMIC_RELEASE);
}
void tt_notify_plugin_sync_success(void) { enqueue(0); }
void tt_notify_calendar_write_success(void) { enqueue(1); }
void tt_notify_plugin_sync_failed(void) { enqueue(2); }
void tt_notify_plugin_sync_cancelled(void) { enqueue(3); }
void tt_notify_calendar_write_failed(void) { enqueue(4); }
void tt_notify_calendar_write_cancelled(void) { enqueue(5); }
void tt_notify_calendar_refresh_failed(void) { enqueue(6); }

static void deliver(uint32_t kind)
{
    uint64_t aligned[NOTIFY_MESSAGE_SIZE/8u] = {0};
    uint8_t *message = (uint8_t *)(void *)aligned;
    static const char *const titles[] = {"插件同步成功", "日程数据写入成功", "插件同步失败", "插件同步已取消", "日程数据写入失败", "日程写入已取消", "日程刷新失败"};
    static const char *const bodies[] = {
        "课程表已接收并保存，可在环间课程表中查看。",
        "日程数据已保存，系统日程已刷新。",
        "课表传输失败或连接已中断，请重新连接后重试。",
        "已停止接收课表，未提交的数据不会替换原课表。",
        "日程数据写入失败，请检查存储状态后重试。",
        "已取消尚未执行的日程写入，原有数据保持不变。",
        "数据已保存，但系统日程刷新失败，请重试同步。"
    };
    /* Separate from Canopus IDs. Independent event types retain a writable
     * all-zero context; no phone/focus owner or module callback is attached. */
    put32(message, 0x54424c00u + kind);
    put32(message+4, 0x54494d45u);
    put32(message+8, ++serial);
    put32(message+NOTIFY_TITLE_OFFSET, (uint32_t)(uintptr_t)titles[kind]);
    put32(message+NOTIFY_SOURCE_OFFSET, (uint32_t)(uintptr_t)"环间课程表");
    put32(message+20, (uint32_t)(uintptr_t)bodies[kind]);
    put32(message+28, (uint32_t)(uintptr_t)"/data/timetable/timetable_icon.bin");
    put32(message+32, (uint32_t)(uintptr_t)"/data/timetable/timetable_icon.bin");
    message[NOTIFY_REMINDER_OFFSET] = 1;
    put32(message+NOTIFY_CONTEXT_OFFSET, (uint32_t)(uintptr_t)(contexts+kind*NOTIFY_CONTEXT_SIZE));
    /* q66 returns free() residue; insertion's result is not a receipt. */
    if (NOTIFY_INSERT != 0u) {
        ((void (*)(const void *))(uintptr_t)NOTIFY_INSERT)(message);
    }
}
static void tick(void *unused)
{
    (void)unused;
    if (!__atomic_load_n(&enabled, __ATOMIC_ACQUIRE)) return;
    for (uint32_t kind=0; kind<7; kind++) {
        uint32_t count=__atomic_exchange_n(&pending[kind],0,__ATOMIC_ACQ_REL);
        /* Coalesce bursts of identical results into one native notice. */
        if (count) deliver(kind);
    }
}
int tt_notify_start(void)
{
    if (ui_timer) return 0;
    if (!contexts) {
        contexts=((void *(*)(uint32_t))(uintptr_t)FW_HEAP_MALLOC)(7u*NOTIFY_CONTEXT_SIZE);
        if (!contexts) return -1;
        for (uint32_t i=0; i<7u*NOTIFY_CONTEXT_SIZE; i++) contexts[i]=0;
    }
    ui_timer=((void *(*)(void (*)(void *),uint32_t,void *))(uintptr_t)FW_LV_TIMER_CREATE)(tick,250u,0);
    if (!ui_timer) return -1;
    __atomic_store_n(&enabled,1,__ATOMIC_RELEASE);
    return 0;
}
void tt_notify_stop(void)
{
    __atomic_store_n(&enabled,0,__ATOMIC_RELEASE);
    if (ui_timer) {
        ((void (*)(void *))(uintptr_t)FW_LV_TIMER_DELETE)(ui_timer);
        ui_timer=0;
    }
    for (uint32_t kind=0; kind<7; kind++)
        (void)__atomic_exchange_n(&pending[kind],0,__ATOMIC_ACQ_REL);
    /* Borrowed context must remain valid while stock notifications exist. */
}
