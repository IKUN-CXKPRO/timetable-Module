#include "native_ui.h"
#include "firmware.h"
#include <stdint.h>

/* O66 has its own managed font registry. P67's fixed style-table addresses
 * and Q66's style identifiers must never be dereferenced on this firmware. */
void *tt_o66_font(int pixels)
{
    typedef void *(*font_create_fn)(const char *, unsigned, unsigned);
    static void *cache[4];
    static const unsigned sizes[4] = { 18u, 22u, 24u, 32u };
    unsigned slot;
    if (pixels <= 0) return 0;
    slot = pixels <= 20 ? 0u : (pixels <= 22 ? 1u : (pixels <= 28 ? 2u : 3u));
    if (!cache[slot]) {
        cache[slot] = ((font_create_fn)(uintptr_t)FW_FONT_CREATE)(
            "MiSans-Regular", sizes[slot], 0u);
    }
    return cache[slot];
}

void *tt_o66_style_font(uint32_t style)
{
    (void)style;
    return tt_o66_font(22);
}

int tt_o66_style_apply(void *object, uint32_t style, uint32_t part, uint32_t state)
{
    (void)style;
    (void)part;
    if (!object) return -1;
    void *font = tt_o66_font(22);
    if (!font) return -1;
    ((void (*)(void *, void *, uint32_t))(uintptr_t)FW_OBJ_SET_STYLE_TEXT_FONT)(
        object, font, state);
    return 0;
}

/* Match the native calendar's vertical viewport without the themed object
 * background. Cards and their label/container children are click targets;
 * only the containing page is allowed to scroll. */
void tt_o66_content_prepare(void *object)
{
    typedef void (*prop_fn)(void *, uint32_t, uint32_t, uint32_t);
    prop_fn prop = (prop_fn)(uintptr_t)FW_LV_OBJ_SET_LOCAL_STYLE_PROP;
    prop(object, 0x1du, 0u, 0u); /* LV_STYLE_BG_OPA */
    prop(object, 0x30u, 0u, 0u); /* LV_STYLE_BORDER_WIDTH */
    prop(object, 0x0cu, 0u, 0u); /* LV_STYLE_RADIUS */
    ((void (*)(void *, uint32_t))(uintptr_t)FW_LV_OBJ_SET_SCROLL_DIR)(object, FW_DIR_VER);
    ((void (*)(void *, uint32_t))(uintptr_t)FW_LV_OBJ_CLEAR_FLAG)(object, 0x120u);
}

static void lock_card(void *object)
{
    if (!object) return;
    ((void (*)(void *, uint32_t))(uintptr_t)FW_LV_OBJ_CLEAR_FLAG)(object, 0x130u);
    ((void (*)(void *, uint32_t))(uintptr_t)FW_LV_OBJ_SET_SCROLL_DIR)(object, 0u);
}

void tt_o66_row_prepare(void *object)
{
    static const uint8_t children[] = {0x58, 0x5c, 0x60, 0x74, 0x78};
    lock_card(object);
    for (unsigned i = 0; i < sizeof(children); i++)
        lock_card(*(void **)((uint8_t *)object + children[i]));
}
