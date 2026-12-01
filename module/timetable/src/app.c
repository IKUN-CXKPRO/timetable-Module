/*
 * app.c — 原生应用注册
 *
 * 固件登记流程（取自 Chaos 对 app_install / app_lookup 的逐字段分析）：
 *   1. app_lookup(id) == 0  说明该 app_id 空闲
 *   2. 填页面描述符（116B/页）与应用描述符（64B）
 *   3. app_install(meta, pages, count)
 *   4. app_lookup(id) != 0  证明登记生效
 *   5. app_launcher_add(id) 把图标放到桌面
 *
 * 全程在 /dev/timetable 的 write 回调里执行 —— 该回调由 Lua 触发，落在 UI 线程，
 * 与固件自己的 app_install 同线程。构造函数（insmod 上下文）里不做这些事。
 */
#include <stdint.h>

#include "firmware.h"
#include "notification.h"
#include "timetable.h"
#include "ui.h"
#include "sync.h"

typedef void *(*fw_lookup_fn)(uint32_t app_id);
typedef int32_t (*fw_install_fn)(const void *meta, const uint32_t *pages, uint32_t count);
typedef void *(*fw_launcher_add_fn)(uint32_t app_id);

#if defined(FW_O66_LAUNCHER) && FW_O66_LAUNCHER
static void o66_launcher_add(uint32_t app_id)
{
    typedef void *(*load_info_fn)(void *app);
    typedef void (*insert_icon_fn)(void *info);
    typedef int (*notify_fn)(uint32_t, uint32_t, uint32_t);
    void *app = ((fw_lookup_fn)(uintptr_t)FW_APP_LOOKUP)(app_id);
    uintptr_t *head = (uintptr_t *)(uintptr_t)FW_O66_LAUNCHER_ENTRIES;
    void *info = 0;
    uint32_t offset;
    uint8_t *node;
    uint32_t n;
    uint8_t fresh;

    if (app == 0 || head == 0) return;
    offset = (uint32_t)head[0];
    if (offset > 1024u) return;
    node = (uint8_t *)head[1];
    for (n = 0u; node != 0 && n < 512u; n++) {
        uint8_t *next;
        if (*(uint16_t *)node == (uint16_t)app_id) {
            info = node;
            break;
        }
        next = *(uint8_t **)(node + offset + sizeof(uintptr_t));
        if (next == node) return;
        node = next;
    }
    if (node != 0 && info == 0) return;
    fresh = (info == 0) ? 1u : 0u;
    if (fresh) info = ((load_info_fn)(uintptr_t)FW_O66_LAUNCHER_LOAD_INFO)(app);
    if (info == 0) return;
    if (fresh) ((insert_icon_fn)(uintptr_t)FW_O66_LAUNCHER_INSERT_ICON)(info);
    (void)((notify_fn)(uintptr_t)FW_O66_LAUNCHER_NOTIFY)(0x10000u, 0u, 0u);
}
#endif

/* 描述符必须常驻：固件在页面生命周期里反复回传同一个页面描述符指针。 */
static uint8_t s_pages[TT_PAGE_COUNT][FW_PAGE_SIZE] __attribute__((aligned(4)));
static uint8_t s_meta[FW_APP_META_SIZE] __attribute__((aligned(4)));
static uint32_t s_app_id;

static const char s_pkg_name[] = TT_PKG_NAME;
static const char s_icon_path[] = TT_ICON_PATH;

/* 页面表：索引必须与 ui.h 的 TT_PAGE_* 一致 */
static const char *const s_page_names[TT_PAGE_COUNT] = {
    "timetable_home",
    "timetable_test",
    "timetable_form",
    "timetable_keyboard",
    "timetable_datetime",
    "timetable_repeat",
    "timetable_remind",
    "timetable_date",
    "timetable_settings",
    "timetable_course_detail",
    "timetable_about",
    "timetable_sync",
    "timetable_course_options",
};

typedef struct {
    void *on_signal;
    void *on_create;
    void *on_resume;
    void *on_pause;
    void *on_destroy;
    void *on_ui_destroy;
} page_cbs;

static const page_cbs s_page_cbs[TT_PAGE_COUNT] = {
    { (void *)tt_home_on_signal, (void *)tt_home_on_create, (void *)tt_home_on_resume,
      (void *)tt_home_on_pause, (void *)tt_home_on_destroy, (void *)tt_home_on_ui_destroy },
    { (void *)tt_test_on_signal, (void *)tt_test_on_create, (void *)tt_test_on_resume,
      (void *)tt_test_on_pause, (void *)tt_test_on_destroy, (void *)tt_test_on_ui_destroy },
    { (void *)tt_form_on_signal, (void *)tt_form_on_create, (void *)tt_form_on_resume,
      (void *)tt_form_on_pause, (void *)tt_form_on_destroy, (void *)tt_form_on_ui_destroy },
    { (void *)tt_kbd_on_signal, (void *)tt_kbd_on_create, (void *)tt_kbd_on_resume,
      (void *)tt_kbd_on_pause, (void *)tt_kbd_on_destroy, (void *)tt_kbd_on_ui_destroy },
    { (void *)tt_dt_on_signal, (void *)tt_dt_on_create, (void *)tt_dt_on_resume,
      (void *)tt_dt_on_pause, (void *)tt_dt_on_destroy, (void *)tt_dt_on_ui_destroy },
    { (void *)tt_rpt_on_signal, (void *)tt_rpt_on_create, (void *)tt_rpt_on_resume,
      (void *)tt_rpt_on_pause, (void *)tt_rpt_on_destroy, (void *)tt_rpt_on_ui_destroy },
    { (void *)tt_rmd_on_signal, (void *)tt_rmd_on_create, (void *)tt_rmd_on_resume,
      (void *)tt_rmd_on_pause, (void *)tt_rmd_on_destroy, (void *)tt_rmd_on_ui_destroy },
    { (void *)tt_date_on_signal, (void *)tt_date_on_create, (void *)tt_date_on_resume,
      (void *)tt_date_on_pause, (void *)tt_date_on_destroy, (void *)tt_date_on_ui_destroy },
    { (void *)tt_settings_on_signal, (void *)tt_settings_on_create, (void *)tt_settings_on_resume,
      (void *)tt_settings_on_pause, (void *)tt_settings_on_destroy, (void *)tt_settings_on_ui_destroy },
    { (void *)tt_cd_on_signal, (void *)tt_cd_on_create, (void *)tt_cd_on_resume,
      (void *)tt_cd_on_pause, (void *)tt_cd_on_destroy, (void *)tt_cd_on_ui_destroy },
    { (void *)tt_about_on_signal, (void *)tt_about_on_create, (void *)tt_about_on_resume,
      (void *)tt_about_on_pause, (void *)tt_about_on_destroy, (void *)tt_about_on_ui_destroy },
    { (void *)tt_sync_on_signal, (void *)tt_sync_on_create, (void *)tt_sync_on_resume,
      (void *)tt_sync_on_pause, (void *)tt_sync_on_destroy, (void *)tt_sync_on_ui_destroy },
    { (void *)tt_options_on_signal, (void *)tt_options_on_create, (void *)tt_options_on_resume,
      (void *)tt_options_on_pause, (void *)tt_options_on_destroy, (void *)tt_options_on_ui_destroy },
};

/* 候选 app_id：逐个用 app_lookup 探空，第一个空的就用。
 * 0xC8 已被 Chaos 占用，从 0xC9 起找。 */
static const uint32_t s_id_pool[] = {
    UINT32_C(0xC9), UINT32_C(0xCA), UINT32_C(0xCB), UINT32_C(0xCC),
    UINT32_C(0xCD), UINT32_C(0xCE), UINT32_C(0xCF), UINT32_C(0xD0),
};

/* 固件通过应用描述符 +0x1C 调它取显示名。返回值必须常驻。 */
static const char *tt_display_name(void)
{
    return TT_APP_NAME;
}

uint32_t tt_registered_app_id(void)
{
    return s_app_id;
}

static void zero(void *base, uint32_t size)
{
    uint8_t *p = (uint8_t *)base;
    uint32_t i;
    for (i = 0; i < size; i++) {
        p[i] = 0;
    }
}

static void build_pages(uint32_t app_id)
{
    uint32_t i;

    for (i = 0; i < TT_PAGE_COUNT; i++) {
        uint8_t *page = s_pages[i];
        const page_cbs *cbs = &s_page_cbs[i];

        zero(page, FW_PAGE_SIZE);
        fw_put32(page, FW_PAGE_OFF_NAME, (uint32_t)(uintptr_t)s_page_names[i]);
        /* +0x14 = app_id << 16 | page_index */
        fw_put32(page, FW_PAGE_OFF_ID, (app_id << 16) | i);
        fw_put32(page, FW_PAGE_OFF_ON_SIGNAL, (uint32_t)(uintptr_t)cbs->on_signal);
        fw_put32(page, FW_PAGE_OFF_ON_CREATE, (uint32_t)(uintptr_t)cbs->on_create);
        fw_put32(page, FW_PAGE_OFF_ON_RESUME, (uint32_t)(uintptr_t)cbs->on_resume);
        fw_put32(page, FW_PAGE_OFF_ON_PAUSE, (uint32_t)(uintptr_t)cbs->on_pause);
        fw_put32(page, FW_PAGE_OFF_ON_DESTROY, (uint32_t)(uintptr_t)cbs->on_destroy);
        fw_put32(page, FW_PAGE_OFF_ON_UI_DESTROY, (uint32_t)(uintptr_t)cbs->on_ui_destroy);
    }
}

static void build_meta(uint32_t app_id)
{
    zero(s_meta, FW_APP_META_SIZE);
    fw_put32(s_meta, FW_APP_OFF_PKG, (uint32_t)(uintptr_t)s_pkg_name);
    fw_put32(s_meta, FW_APP_OFF_ICON, (uint32_t)(uintptr_t)s_icon_path);
    fw_put16(s_meta, FW_APP_OFF_ID, (uint16_t)app_id);
    /* +0x1C 是函数指针，不能放字符串指针：固件会 blx 它 */
    fw_put32(s_meta, FW_APP_OFF_NAME_CB, (uint32_t)(uintptr_t)tt_display_name);
}

static uint32_t pick_free_id(fw_lookup_fn lookup)
{
    uint32_t i;
    for (i = 0; i < sizeof(s_id_pool) / sizeof(s_id_pool[0]); i++) {
        if (lookup(s_id_pool[i]) == 0) {
            return s_id_pool[i];
        }
    }
    return 0;
}

int32_t tt_register_app(void)
{
    fw_lookup_fn lookup = (fw_lookup_fn)(uintptr_t)FW_APP_LOOKUP;
    fw_install_fn install = (fw_install_fn)(uintptr_t)FW_APP_INSTALL;
    fw_launcher_add_fn launcher_add = (fw_launcher_add_fn)(uintptr_t)FW_APP_LAUNCHER_ADD;
    uint32_t pages[TT_PAGE_COUNT];
    uint32_t app_id;
    uint32_t i;

    if (s_app_id != 0u) {
        /* 已注册：重复写命令时只刷新桌面图标，避免重复登记 */
        tt_status_mark_app(s_app_id);
        tt_status_set(0, 40u);
#if defined(FW_O66_LAUNCHER) && FW_O66_LAUNCHER
        o66_launcher_add(s_app_id);
#else
        if (launcher_add != 0) (void)launcher_add(s_app_id);
#endif
        (void)tt_notify_start();
        return 0;
    }

    tt_status_set(1, 10u);
    app_id = pick_free_id(lookup);
    if (app_id == 0u) {
        tt_status_set(-2, 11u); /* 候选 id 全被占 */
        return -2;
    }

    build_pages(app_id);
    build_meta(app_id);

    for (i = 0; i < TT_PAGE_COUNT; i++) {
        pages[i] = (uint32_t)(uintptr_t)s_pages[i];
    }

    tt_status_set(2, 12u);
    (void)install(s_meta, pages, TT_PAGE_COUNT);

    /* 用 lookup 验证是否真的进了注册表，而不是相信 install 的返回值 */
    if (lookup(app_id) == 0) {
        tt_status_set(-3, 13u);
        return -3;
    }

    s_app_id = app_id;
    tt_status_mark_app(app_id);

    tt_status_set(3, 14u);
#if defined(FW_O66_LAUNCHER) && FW_O66_LAUNCHER
    o66_launcher_add(app_id);
#else
    if (launcher_add != 0) (void)launcher_add(app_id);
#endif
    (void)tt_notify_start();
    tt_status_set(0, 15u);
    return 0;
}
