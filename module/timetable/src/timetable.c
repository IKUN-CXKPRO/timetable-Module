/*
 * timetable.c — 课程表模块入口、生命周期与原生应用注册。
 *
 * 模块在 Canopus Supervisor 下作为 target 模块运行：
 *   - 构造器经 CMR1 把描述符交给 Supervisor（stock modlib 目标，无 ctx 传入）；
 *   - Supervisor 在 UI 事务中调用 publish_native_app_stage(1) 注册原生应用与页面，
 *     随后 stage(2) 发布桌面入口并跳转到本应用。
 *
 * 本项目不自行选择 app id、不直接调用固件的 app_install / launcher_add，
 * 这些由 Supervisor 的 launcher 服务统一完成（ADR-CAN-011）。
 */
#include "canopus_module_entry.h"
#include "canopus_memory.h"

#include "home_page.h"

#define TIMETABLE_MODULE_ID "timetable"
#define TIMETABLE_MODULE_VERSION "1.0.0"
#define TIMETABLE_BUILD_ID "timetable"
#define TIMETABLE_APP_LABEL "课程表"
/* 安装器在注册前把图标落到该路径（LVGL v9 图片 bin）。 */
#define TIMETABLE_APP_ICON "/data/canopus/timetable_icon.bin"
#define TIMETABLE_PROBE_PATH "/data/canopus/timetable.probe"

static const struct canopus_context_v1 *s_ctx;
static uint16_t s_app_id;

/* 极小状态探针：设备侧验证用；不参与业务逻辑。 */
static void probe_write(const char *text)
{
    typedef int (*open_fn)(const char *, int, ...);
    open_fn open_file = (open_fn)(uintptr_t)CANOPUS_SUP_NUTTX_OPEN;
    int fd;
    uint32_t len = 0u;

    fd = open_file(TIMETABLE_PROBE_PATH, 2 | 4, 0666);
    if (fd < 0) return;
    while (text[len] != '\0') len++;
    (void)canopus_fw_write(fd, text, len);
    (void)canopus_fw_close(fd);
}

static int32_t timetable_prepare(const struct canopus_context_v1 *ctx)
{
    s_ctx = ctx;
    return 0;
}

static int32_t timetable_activate(const struct canopus_context_v1 *ctx)
{
    s_ctx = ctx;
    if (ctx->log != 0 && ctx->log->info != 0) {
        ctx->log->info(ctx, "timetable activated");
    }
    probe_write("timetable: active\n");
    return 0;
}

static int32_t timetable_deactivate(const struct canopus_context_v1 *ctx)
{
    (void)ctx;
    return 0;
}

static int32_t timetable_stop(const struct canopus_context_v1 *ctx)
{
    (void)ctx;
    s_ctx = 0;
    return 0;
}

static int32_t timetable_query(struct canopus_status_writer_v1 *writer)
{
    (void)writer;
    return 0;
}

static int32_t timetable_publish_native_app_stage(const struct canopus_context_v1 *ctx,
                                                  uint32_t stage)
{
    if (stage == 1u) {
        void *pages[1];
        struct canopus_app_entry_v1 entry;

        if (!canopus_services_has(ctx, CANOPUS_SVC_LAUNCHER, 1) || ctx->launcher == 0 ||
            ctx->launcher->register_app == 0) {
            return CANOPUS_SVC_ERR_UNSUPPORTED;
        }
        if (s_app_id != 0u) return 0;

        pages[0] = timetable_home_page();

        canopus_memset(&entry, 0, sizeof(entry));
        entry.struct_size = sizeof(entry);
        entry.label = TIMETABLE_APP_LABEL;
        entry.icon = TIMETABLE_APP_ICON;
        entry.pages = pages;
        entry.page_count = 1u;

        {
            int32_t app_id = ctx->launcher->register_app(ctx, &entry);
            if (app_id < 0) return app_id;
            s_app_id = (uint16_t)app_id;
        }
        probe_write("timetable: app registered\n");
        return 0;
    }

    if (stage == 2u) {
        if (s_app_id == 0u) return CANOPUS_SVC_ERR_STATE;
        /* Supervisor 已在 UI tick 内完成 app_install + launcher_add，
         * 此处用分配到的身份跳转到本应用首页。 */
        (void)canopus_fw_page_goto((uint32_t)s_app_id << 16, 0u, 0u, 0u);
        probe_write("timetable: launcher published\n");
        return 0;
    }

    return CANOPUS_SVC_ERR_ARGUMENT;
}

static const struct canopus_module_descriptor_v1 s_descriptor = {
    .struct_size = sizeof(struct canopus_module_descriptor_v1),
    .abi_major = CANOPUS_ABI_MAJOR,
    .abi_minor = CANOPUS_ABI_MINOR,
    .flags = CANOPUS_FLAG_HAS_NATIVE_APP | CANOPUS_FLAG_REGISTERS_LAUNCHER_ENTRY |
             CANOPUS_FLAG_APP_UNREGISTER_REBOOT_REQUIRED,
    .module_id = TIMETABLE_MODULE_ID,
    .module_version = TIMETABLE_MODULE_VERSION,
    .build_id = TIMETABLE_BUILD_ID,
    .target_id = CANOPUS_TARGET_ID,
    .prepare = timetable_prepare,
    .activate = timetable_activate,
    .deactivate = timetable_deactivate,
    .stop = timetable_stop,
    .query = timetable_query,
    .publish_native_app = 0,
    .publish_native_app_stage = timetable_publish_native_app_stage,
};

CANOPUS_MODULE_ENTRY(s_descriptor)
