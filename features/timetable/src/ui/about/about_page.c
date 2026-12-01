/*
 * about_page.c — 关于页：展示开发者、机型、固件版本与模块版本（连点模块版本进测试页）
 */
#include <stdint.h>

#include "firmware.h"
#include "layout.h"
#include "ui.h"
#include "timetable.h"

#ifndef TT_MODULE_VERSION
#define TT_MODULE_VERSION "1.0.1"
#endif

#ifndef TT_DEVICE_MODEL
#define TT_DEVICE_MODEL "Xiaomi Smart Band 10 Pro"
#endif

#define ROW_NONE    0xFF00u
#define ROW_VERSION 0xFF01u
#define TEST_ENTRY_CLICKS 5u

typedef int (*open_fn)(const char *path, int flags, ...);
typedef int (*read_fn)(int fd, void *buf, uint32_t len);
typedef int (*close_fn)(int fd);
typedef int (*prop_get_fn)(const char *key, char *val, const char *def);

static void *s_root;
static void *s_content;
static uint32_t s_ver_clicks;

static void copy_str(char *dst, const char *src, int cap)
{
    int i = 0;
    while (i + 1 < cap && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static int read_build_prop_key(const char *prop_buf, int prop_len, const char *key, char *out, int cap)
{
    int klen = 0;
    int i = 0;
    while (key[klen] != '\0') klen++;
    while (i + klen < prop_len) {
        int match = (i == 0 || prop_buf[i - 1] == '\n' || prop_buf[i - 1] == '\r');
        int j;
        if (match) {
            for (j = 0; j < klen; j++) {
                if (prop_buf[i + j] != key[j]) { match = 0; break; }
            }
            if (match && prop_buf[i + klen] == '=') {
                int s = i + klen + 1;
                int e = s;
                int n;
                while (e < prop_len && prop_buf[e] != '\n' && prop_buf[e] != '\r' && prop_buf[e] != '\0') {
                    e++;
                }
                n = e - s;
                if (n <= 0) return 0;
                if (n >= cap) n = cap - 1;
                for (j = 0; j < n; j++) out[j] = prop_buf[s + j];
                out[n] = '\0';
                return 1;
            }
        }
        i++;
    }
    return 0;
}

static void load_device_and_fw(char *model_buf, int model_cap, char *fw_buf, int fw_cap)
{
    open_fn fw_open = (open_fn)(uintptr_t)FW_OPEN;
    read_fn fw_read = (read_fn)(uintptr_t)FW_READ;
    close_fn fw_close = (close_fn)(uintptr_t)FW_CLOSE;
    prop_get_fn prop_get = (prop_get_fn)(uintptr_t)FW_PROPERTY_GET;
    char prop_file[1024];
    int prop_len = 0;
    int fd;
    int got_fw = 0;
    int got_model = 0;

    fd = fw_open("/etc/build.prop", 1, 0); /* NuttX O_RDONLY */
    if (fd >= 0) {
        prop_len = fw_read(fd, prop_file, sizeof(prop_file) - 1);
        fw_close(fd);
        if (prop_len < 0) prop_len = 0;
        prop_file[prop_len] = '\0';
        got_fw = read_build_prop_key(prop_file, prop_len, "ro.build.version", fw_buf, fw_cap);
        got_model = read_build_prop_key(prop_file, prop_len, "ro.product.marketname", model_buf, model_cap);
        if (!got_model) {
            got_model = read_build_prop_key(prop_file, prop_len, "ro.product.model", model_buf, model_cap);
        }
    }

    if (!got_fw && prop_get != 0) {
        char val[260];
        if (prop_get("ro.build.version", val, 0) > 0 && val[0] != '\0') {
            copy_str(fw_buf, val, fw_cap);
            got_fw = 1;
        }
    }
#ifdef FW_RUNTIME_VERSION_ADDRESS
    if (!got_fw) {
        const volatile char *version = (const volatile char *)(uintptr_t)FW_RUNTIME_VERSION_ADDRESS;
        int n = 0;
        while (n + 1 < fw_cap && version[n] != '\0' && version[n] != '\n' && version[n] != '\r') {
            char c = version[n];
            if ((c < '0' || c > '9') && c != '.') break;
            fw_buf[n++] = c;
        }
        fw_buf[n] = '\0';
        got_fw = n > 0 && (version[n] == '\0' || version[n] == '\n' || version[n] == '\r');
    }
#endif
    if (!got_fw) {
        copy_str(fw_buf, "未知", fw_cap);
    }

    if (!got_model && prop_get != 0) {
        char val[260];
        if (prop_get("ro.product.marketname", val, 0) > 0 && val[0] != '\0') {
            copy_str(model_buf, val, model_cap);
            got_model = 1;
        } else if (prop_get("ro.product.model", val, 0) > 0 && val[0] != '\0') {
            copy_str(model_buf, val, model_cap);
            got_model = 1;
        }
    }
    if (!got_model) {
        copy_str(model_buf, TT_DEVICE_MODEL, model_cap);
    }
}

static void on_about_row(uint32_t index)
{
    if (index == ROW_VERSION) {
        s_ver_clicks++;
        if (s_ver_clicks >= TEST_ENTRY_CLICKS) {
            s_ver_clicks = 0u;
            tt_ui_goto(TT_PAGE_TEST);
        }
    }
}

static void build_about_content(void *content)
{
    typedef void (*align_fn)(void *obj, uint32_t align, int32_t x, int32_t y);
    typedef void (*align_to_fn)(void *obj, void *base, uint32_t align, int32_t x, int32_t y);
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;
    align_to_fn align_to = (align_to_fn)(uintptr_t)FW_LV_OBJ_ALIGN_TO;
    char model_buf[64];
    char fw_buf[48];
    void *prev;
    void *row;

    load_device_and_fw(model_buf, sizeof(model_buf), fw_buf, sizeof(fw_buf));
    tt_ui_set_handler(on_about_row);

    prev = tt_ui_row(content, TT_APP_NAME, 0, ROW_NONE);
    if (prev != 0) align(prev, TT_ALIGN_TOP_MID, 0, TT_CARD_TOP);

    row = tt_ui_row(content, "开发者", "IKUN_CXKPRO", ROW_NONE);
    if (row != 0 && prev != 0) {
        align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
        prev = row;
    }

    row = tt_ui_row(content, "机型", model_buf, ROW_NONE);
    if (row != 0 && prev != 0) {
        align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
        prev = row;
    }

    row = tt_ui_row(content, "运行固件", fw_buf, ROW_NONE);
    if (row != 0 && prev != 0) {
        align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
        prev = row;
    }

    row = tt_ui_row(content, TT_APP_NAME "版本", TT_MODULE_VERSION, ROW_VERSION);
    if (row != 0 && prev != 0) {
        align_to(row, prev, TT_ALIGN_OUT_BOTTOM_MID, 0, TT_ROW_GAP);
    }
}

int32_t tt_about_on_signal(uint32_t page, uint32_t event, uint32_t payload)
{
    (void)page; (void)event; (void)payload;
    return 0;
}

int32_t tt_about_on_create(uint32_t page, uint32_t root, uint32_t start_data)
{
    typedef void *(*title_create_fn)(void *root, const char *text, uint32_t flags, void *cb, void *user);
    typedef void (*set_size_fn)(void *obj, int32_t w, int32_t h);
    typedef void (*align_fn)(void *obj, uint32_t align, int32_t x, int32_t y);
    title_create_fn title_create = (title_create_fn)(uintptr_t)FW_LVX_PAGE_TITLE_CREATE;
    set_size_fn set_size = (set_size_fn)(uintptr_t)FW_LVX_OBJECT_SET_SIZE;
    align_fn align = (align_fn)(uintptr_t)FW_LVX_OBJECT_ALIGN;

    (void)page; (void)start_data;
    s_root = (void *)(uintptr_t)root;
    if (root == 0u) return -1;
    s_ver_clicks = 0u;

    (void)title_create(s_root, "关于", 0u, 0, 0);
    s_content = tt_ui_content_create(s_root);
    if (s_content == 0) return -1;
    set_size(s_content, TT_CONTENT_WIDTH, TT_CONTENT_HEIGHT);
    align(s_content, TT_ALIGN_TOP_MID, 0, TT_CONTENT_TOP);
    build_about_content(s_content);
    return 0;
}

int32_t tt_about_on_resume(uint32_t page)
{
    (void)page;
    s_ver_clicks = 0u;
    return 0;
}

int32_t tt_about_on_pause(uint32_t page) { (void)page; return 0; }
int32_t tt_about_on_destroy(uint32_t page) { (void)page; return 0; }

int32_t tt_about_on_ui_destroy(uint32_t page)
{
    (void)page;
    s_root = 0;
    s_content = 0;
    s_ver_clicks = 0u;
    return 0;
}
