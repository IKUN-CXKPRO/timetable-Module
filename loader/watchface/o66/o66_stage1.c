/*
 * o66_stage1.c — Band 10 (o66) 独立 staged Kmem/MPU 加载器（stage1）
 *
 * 复用自 Research/Minecraft/ELF/loader/o66_stage1.c：
 * 由 Lua 在受管字符串准备区执行，申请 Kmem 后读取 /data/timetable/bootstrap.bin，
 * 校验 CRC 并映射可执行 MPU 区域，再进入 stage2 (bootstrap.bin) 加载 timetable.elf。
 */
#include <stdint.h>

#if TT_STAGE2_SIZE < 12 || TT_STAGE2_SIZE > 32768
#error "o66 stage2 must be a bounded PIC bootstrap"
#endif

#define CALL(type, name) ((type)(uintptr_t)(name))
#define WORD(address) (*(volatile uint32_t *)(uintptr_t)(address))

static int identity(const char *actual, const char *expected) {
    while (*expected) if (*actual++ != *expected++) return 0;
    return !*actual || *actual == '\n' || *actual == '\r';
}

static uint32_t checksum(const uint8_t *data, uint32_t count) {
    uint32_t crc = 0xffffffffu;
    while (count--) {
        crc ^= *data++;
        for (unsigned bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ (0xedb88320u & -(crc & 1u));
    }
    return ~crc;
}

static void barrier(void) {
    CALL(void (*)(void), FW_CACHE_BARRIER)();
}

__attribute__((used, noinline))
int o66_stage1_main(volatile int32_t *mailbox) {
    uint32_t control, ipsr;
    uint32_t info[7], region = 255, saved_selector = 0, prior_base = 0;
    uint32_t window = (TT_STAGE2_SIZE + 31u) & ~31u;
    uint8_t *raw = 0, *image = 0;
    int fd = -1, leased = 0, rc = -601;
    if (!mailbox) return rc;
    mailbox[0] = rc;
    __asm__ volatile("mrs %0, control\nmrs %1, ipsr" : "=r"(control), "=r"(ipsr));
    if ((control & 1u) || ipsr || !(WORD(FW_MPU_TYPE) & 1u) ||
        WORD(FW_MAIR0) != FW_MAIR0_EXPECTED) goto done;
    rc = -602;
    if (!identity((const char *)(uintptr_t)FW_VERSION_ADDR, FW_EXPECTED_VERSION) ||
        !identity((const char *)(uintptr_t)FW_BUILD_ADDR, FW_EXPECTED_BUILD)) goto done;
    rc = -603;
    uint32_t heap = WORD(FW_KMEM_SLOT);
    if (heap != FW_KMEM_BEGIN) goto done;
    CALL(void (*)(void *, void *), FW_MALLINFO)(info, (void *)(uintptr_t)heap);
    if (info[3] < window + 31u + 1024u) goto done;
    raw = CALL(void *(*)(unsigned), FW_KMEM_MALLOC)(window + 31u);
    if (!raw) goto done;
    uint32_t base = ((uint32_t)(uintptr_t)raw + 31u) & ~31u;
    if ((uint32_t)(uintptr_t)raw < FW_KMEM_BEGIN ||
        base < (uint32_t)(uintptr_t)raw || base >= FW_KMEM_END ||
        window > FW_KMEM_END - base) goto done;
    image = (uint8_t *)(uintptr_t)base;
    rc = -604;
    fd = CALL(int (*)(const char *, int, ...), FW_OPEN)(TT_STAGE2_PATH, 1);
    if (fd < 0) goto done;
    unsigned used = 0;
    while (used < TT_STAGE2_SIZE) {
        int n = CALL(int (*)(int, void *, unsigned), FW_READ)(
            fd, image + used, TT_STAGE2_SIZE - used);
        if (n <= 0 || (unsigned)n > TT_STAGE2_SIZE - used) goto done;
        used += (unsigned)n;
    }
    uint8_t extra;
    if (CALL(int (*)(int, void *, unsigned), FW_READ)(fd, &extra, 1) != 0) goto done;
    CALL(int (*)(int), FW_CLOSE)(fd);
    fd = -1;
    if (checksum(image, TT_STAGE2_SIZE) != TT_STAGE2_CRC ||
        *(uint32_t *)(void *)(image + 8) != 0) goto done;
    *(uint32_t *)(void *)(image + 8) = (uint32_t)(uintptr_t)mailbox;
    rc = -605;
    if (!(WORD(FW_ICACHE_CONTROL) & 1u) || !(WORD(FW_DCACHE_CONTROL) & 1u)) goto done;
    region = CALL(unsigned (*)(void), FW_MPU_ALLOCATE)();
    if (region >= FW_MPU_REGION_COUNT) goto done;
    saved_selector = WORD(FW_MPU_RNR);
    for (unsigned i = 0; i < FW_MPU_REGION_COUNT; i++) {
        WORD(FW_MPU_RNR) = i;
        unsigned low = WORD(FW_MPU_RBAR), high = WORD(FW_MPU_RLAR);
        if (i == region) prior_base = low;
        if ((high & 1u) && (i == region ||
            (base <= (high | 31u) && base + window - 1u >= (low & ~31u)))) {
            rc = -606;
            goto done;
        }
    }
    CALL(void (*)(void), FW_CACHE_D_CLEAN)();
    barrier();
    CALL(void (*)(void), FW_CACHE_I_INVALIDATE)();
    barrier();
    rc = CALL(int (*)(unsigned, unsigned, unsigned, unsigned, unsigned),
              FW_MPU_CONFIGURE)(region, base, window,
                                FW_EXEC_ACCESS_ATTR, FW_EXEC_MEM_ATTR);
    if (rc) { rc = -607; goto done; }
    leased = 1;
    rc = CALL(int (*)(void), base | 1u)();
done:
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
