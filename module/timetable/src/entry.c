/*
 * entry.c — 模块构造/析构
 *
 * Vela 的 insmod（NuttX modlib）会遍历 .init_array 调一次构造器，卸载时调
 * .fini_array。因此入口不依赖任何固定符号名，构造器本身就够了；另外仍导出
 * module_main 作为兼容入口。
 *
 * 构造器只做一件事：把 /dev/timetable 注册进内核。它**不做**应用登记 ——
 * insmod 不在 UI 线程，登记必须等 Lua 写本节点。
 */
#include <stdint.h>

#include "firmware.h"
#include "timetable.h"

#if defined(FW_REGISTER_DRIVER_NO_MODE) && FW_REGISTER_DRIVER_NO_MODE
typedef uint32_t (*fw_register_driver_fn)(const char *path, const void *fops,
                                          uint32_t priv);
#else
typedef uint32_t (*fw_register_driver_fn)(const char *path, const void *fops,
                                          uint32_t mode, uint32_t priv);
#endif
typedef int32_t (*fw_unregister_driver_fn)(const char *path);
typedef void *(*fw_launcher_del_fn)(uint32_t app_id);

extern struct fw_file_operations g_tt_fops;

static uint8_t s_ctor_done;
static uint8_t s_driver_on;

void tt_register_driver(void)
{
    fw_register_driver_fn register_driver =
        (fw_register_driver_fn)(uintptr_t)FW_REGISTER_DRIVER;

    if (s_ctor_done != 0u) {
        return;
    }
    s_ctor_done = 1u;
    tt_status_reset();

    /* 部分固件的原生包装入口省略 mode；其第三参数是 inode 私有数据。 */
#if defined(FW_REGISTER_DRIVER_NO_MODE) && FW_REGISTER_DRIVER_NO_MODE
    uint32_t result = register_driver(TT_DEV_PATH, &g_tt_fops, 0u);
#else
    uint32_t result = register_driver(TT_DEV_PATH, &g_tt_fops, UINT32_C(0x1B6), 0u);
#endif
    if (result == 0u) {
        s_driver_on = 1u;
        tt_status_set(0, 0u);
    } else {
        tt_status_set(-1, 0u);
    }
}

void tt_unregister_driver(void)
{
    fw_unregister_driver_fn unregister_driver =
        (fw_unregister_driver_fn)(uintptr_t)FW_UNREGISTER_DRIVER;
    fw_launcher_del_fn launcher_del = (fw_launcher_del_fn)(uintptr_t)FW_APP_LAUNCHER_DEL;
    uint32_t app_id = tt_registered_app_id();

    if (s_driver_on == 0u) {
        return;
    }
    /* 卸载后页面回调会指向已释放内存：先把桌面图标摘掉，避免留下能点崩的入口 */
    if (app_id != 0u && FW_APP_LAUNCHER_DEL != 0u) {
        (void)launcher_del(app_id);
    }
    (void)unregister_driver(TT_DEV_PATH);
    s_driver_on = 0u;
}

__attribute__((constructor)) static int tt_ctor(void)
{
    tt_register_driver();
    return 0;
}

__attribute__((destructor)) static void tt_dtor(void)
{
    tt_unregister_driver();
}

int module_main(void)
{
    tt_register_driver();
    return 0;
}
