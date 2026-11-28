/* Rehydrate the stock q66 calendar after our committed database write.
 * Reuses .188's protobuf decoder, list allocator, reminder model and UI notify
 * sequence. Exact instruction evidence is in the firmware profile.
 */
#include <stdint.h>
#include "calendar_abi.h"

typedef struct { uint32_t offset, first, last; } native_list;
typedef struct { uint16_t count, pad; uint32_t items, reserved; } native_message;
typedef void (*void_fn)(void);
typedef void (*free_fn)(void *);

static void copy_bytes(void *dst, const void *src, uint32_t n)
{
    uint8_t *d = dst;
    const uint8_t *s = src;
    while (n--) *d++ = *s++;
}

int tt_platform_calendar_reload(const uint8_t *data, uint32_t len)
{
    native_list *live = (native_list *)(uintptr_t)CAL_LIST;
    native_list staged = {live->offset, 0, 0};
    native_message message = {0};
    uint32_t stream[4] = {0};
    uint32_t i, node;
    const free_fn release = (free_fn)(uintptr_t)CAL_FREE;
    void (*pb_release)(const void *, void *) = (void *)(uintptr_t)CAL_PB_RELEASE;
    const void *fields = (const void *)(uintptr_t)CAL_PB_FIELDS;

    /* Links follow the stock payload. Its alarm id occupies +40..47 and its
     * enable flag +48; preserve the runtime list's payload size/alignment. */
    if (live->offset < 52u || live->offset > 64u) return -1;
    ((void (*)(void *, const void *, uint32_t))(uintptr_t)CAL_PB_STREAM)(stream, data, len);
    if (!((int (*)(void *, const void *, void *))(uintptr_t)CAL_PB_DECODE)(stream, fields, &message))
        return -1; /* Native pb_decode releases its partial result on failure. */

    for (i = 0; i < message.count; i++) {
        uint8_t *item = ((void *(*)(void *))(uintptr_t)CAL_LIST_APPEND)(&staged);
        uint8_t *source = (uint8_t *)(uintptr_t)message.items + 36u * i;
        if (!item) {
            /* Decoded strings still belong to message; free only staged nodes. */
            node = staged.first;
            while (node) {
                uint32_t next = *(uint32_t *)(uintptr_t)(node + staged.offset + 4u);
                release((void *)(uintptr_t)node);
                node = next;
            }
            pb_release(fields, &message);
            return -1;
        }
        for (uint32_t j = 0; j < staged.offset; j++) item[j] = 0;
        copy_bytes(item, source, 36u);
        /* Native clear owns only title/description/location. Field 9 remains
         * in the DB; release its decoded copy with the protobuf below. */
        *(uint32_t *)(void *)(item + 32) = 0;
        *(uint32_t *)(void *)(item + 40) = 5u;
        item[48] = 1u;
    }

    /* Decode and allocate the replacement before retiring the current model. */
    ((void_fn)(uintptr_t)CAL_CLEAR)();
    live->first = staged.first;
    live->last = staged.last;
    *(volatile uint8_t *)(uintptr_t)CAL_LOADED = 1;
    node = staged.first;
    for (i = 0; i < message.count; i++) {
        uint32_t *source = (uint32_t *)(uintptr_t)(message.items + 36u * i);
        source[0] = source[1] = source[2] = 0; /* Transfer strings to stock nodes. */
        ((int (*)(void *))(uintptr_t)CAL_REGISTER)((void *)(uintptr_t)node);
        node = *(uint32_t *)(uintptr_t)(node + staged.offset + 4u);
    }
    pb_release(fields, &message);

    /* Same model-change publication as set_calendar_info_cb in .188. */
    uint32_t *app = (uint32_t *)(uintptr_t)CAL_APP_CONTEXT;
    if (app[7]) {
        uint32_t notify = *(uint32_t *)(uintptr_t)(app[7] + 0xbcu);
        if (notify) ((void (*)(const char *, const char *))(uintptr_t)notify)(
            (const char *)(uintptr_t)CAL_APP_NAME, (const char *)(uintptr_t)CAL_TOPIC_NAME);
    }
    ((void (*)(const char *, uint32_t, uint32_t))(uintptr_t)CAL_TOPIC_NOTIFY)(
        (const char *)(uintptr_t)CAL_TOPIC_NAME, 0u, 1u);
    ((void_fn)(uintptr_t)CAL_UI_REFRESH)();
    return 0;
}
