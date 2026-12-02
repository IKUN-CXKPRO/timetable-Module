/*
 * o66_stage1.c — Band 10 (o66) 独立 staged Kmem/MPU 加载器（stage1）
 *
 * 系统固件版本和原生入口由目标 profile 注入，所有 O66 版本复用此加载流程。
 */
#include <stdint.h>

#define CALL(type, name) ((type)(uintptr_t)(name))
#define WORD(address) (*(volatile uint32_t *)(uintptr_t)(address))

static int identity(const char *actual, const char *expected) {
    while (*expected) if (*actual++ != *expected++) return 0;
    return !*actual || *actual == '\n' || *actual == '\r';
}

static void barrier(void) {
    CALL(void (*)(void), FW_CACHE_BARRIER)();
}

__attribute__((used, noinline))
int o66_stage1_main(volatile int32_t *mailbox) {
    uint32_t region = 255, saved_selector = 0, prior_base = 0;
    uint32_t window = (TT_STAGE2_SIZE + 31u) & ~31u;
    uint8_t *raw = 0, *image = 0;
    int fd = -1, leased = 0, rc = -601;
    if (!mailbox) return rc;
    mailbox[0] = rc;
#if FW_COOPERATIVE_LOAD
    if (mailbox[4]) {
        raw = (void *)(uintptr_t)(uint32_t)mailbox[4];
        image = (void *)(uintptr_t)(uint32_t)mailbox[3];
        region = (uint32_t)mailbox[5]; saved_selector = (uint32_t)mailbox[6];
        prior_base = (uint32_t)mailbox[7]; leased = 1;
        rc = CALL(int (*)(void), (uint32_t)(uintptr_t)image | 1u)();
        goto done;
    }
    if (mailbox[12]) { rc = -609; goto done; }
#endif
    rc = -602;
    if (!identity((const char *)(uintptr_t)FW_VERSION_ADDR, FW_EXPECTED_VERSION)) goto done;

    rc = -603;
#if !FW_COOPERATIVE_LOAD
    uint32_t info[7];
    uint32_t heap = WORD(FW_KMEM_SLOT);
    if (!heap) goto done;
    CALL(void (*)(void *, void *), FW_MALLINFO)(info, (void *)(uintptr_t)heap);
    if (info[3] < window + 31u + 256u) goto done;
#endif
    raw = CALL(void *(*)(unsigned), FW_KMEM_MALLOC)(window + 31u);
    if (!raw) goto done;
    uint32_t base = ((uint32_t)(uintptr_t)raw + 31u) & ~31u;
    image = (uint8_t *)(uintptr_t)base;

    rc = -604;
    fd = CALL(int (*)(const char *, int, ...), FW_OPEN)(TT_STAGE2_PATH, 1);
    if (fd < 0) goto done;
    unsigned used = 0;
    while (used < TT_STAGE2_SIZE) {
        int n = CALL(int (*)(int, void *, unsigned), FW_READ)(
            fd, image + used, TT_STAGE2_SIZE - used);
        if (n <= 0) goto done;
        used += (unsigned)n;
    }
    CALL(int (*)(int), FW_CLOSE)(fd);
    fd = -1;
    *(uint32_t *)(void *)(image + 8) = (uint32_t)(uintptr_t)mailbox;

    rc = -605;
    region = CALL(unsigned (*)(void), FW_MPU_ALLOCATE)();
    if (region >= FW_MPU_REGION_COUNT) goto done;
    saved_selector = WORD(FW_MPU_RNR);
    WORD(FW_MPU_RNR) = region;
    prior_base = WORD(FW_MPU_RBAR);

    CALL(void (*)(void), FW_CACHE_D_CLEAN)();
    barrier();
    CALL(void (*)(void), FW_CACHE_I_INVALIDATE)();
    barrier();
    rc = CALL(int (*)(unsigned, unsigned, unsigned, unsigned, unsigned),
              FW_MPU_CONFIGURE)(region, base, window,
                                FW_EXEC_ACCESS_ATTR, FW_EXEC_MEM_ATTR);
    if (rc) { rc = -607; goto done; }
    leased = 1;
#if FW_COOPERATIVE_LOAD
    mailbox[3] = (int32_t)(uintptr_t)image; mailbox[4] = (int32_t)(uintptr_t)raw;
    mailbox[5] = region; mailbox[6] = saved_selector; mailbox[7] = prior_base;
#endif
    rc = CALL(int (*)(void), base | 1u)();
done:
#if FW_COOPERATIVE_LOAD
    if (rc == 1) { mailbox[0] = rc; return rc; }
    for (unsigned i = 3; i <= 7; i++) mailbox[i] = 0;
#endif
    if (region < FW_MPU_REGION_COUNT) {
        if (leased) {
            WORD(FW_MPU_RNR) = region;
            WORD(FW_MPU_RLAR) = 0;
            barrier();
            WORD(FW_MPU_RBAR) = prior_base;
        }
        WORD(FW_MPU_RNR) = saved_selector;
        CALL(void (*)(unsigned), FW_MPU_RELEASE)(region);
    }
    if (fd >= 0) CALL(int (*)(int), FW_CLOSE)(fd);
    if (raw) CALL(void (*)(void *), FW_KMEM_FREE)(raw);
    mailbox[0] = rc;
    return rc;
}

__attribute__((naked, used, section(".text.entry")))
void o66_stage1_entry(void) {
    __asm__ volatile("ldr r0, 1f\nb.w o66_stage1_main\n.balign 4\n1: .word 0\n");
}
