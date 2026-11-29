/* Derived from Minecraft N67 stages / Canopus, AGPL-3.0-only. */
/* Band-9 position-independent stage-1 file loader entered through NSH exec. */
#include "canopus_band9_loader_config.h"
#include "canopus_band9_loader_status.h"

#include <stdint.h>

#ifndef CANOPUS_BAND9_STAGE2_SIZE
#error "CANOPUS_BAND9_STAGE2_SIZE is required"
#endif

#define STAGE2_PATH "/data/timetable/stage2.bin"
#define FW_OPEN CANOPUS_FW_OPEN
#define FW_CLOSE CANOPUS_FW_CLOSE
#define FW_READ CANOPUS_FW_READ
#define FW_KMEM_MALLOC CANOPUS_FW_KMEM_MALLOC
#define FW_KMEM_FREE CANOPUS_FW_KMEM_FREE
#define FW_MPU_ALLOC CANOPUS_FW_MPU_ALLOC
#define FW_MPU_CONFIGURE CANOPUS_FW_MPU_CONFIGURE
#define FW_MPU_RELEASE CANOPUS_FW_MPU_RELEASE
#define MPU_RNR CANOPUS_MPU_RNR
#define MPU_RLAR CANOPUS_MPU_RLAR

static void stage1_publish_result(int mailbox, int32_t result)
{
    *(volatile int32_t *)(uintptr_t)mailbox = result;
    __asm__ volatile("dsb sy\n"
                     ::: "memory");
}

static int stage1_return(int mailbox, int rc)
{
    stage1_publish_result(mailbox, rc);
    return rc;
}

__attribute__((used, visibility("default")))
int canopus_band9_stage1_entry(int ignored)
{
    typedef int (*open_fn)(const char *, int, ...);
    typedef int (*close_fn)(int);
    typedef int32_t (*read_fn)(int, void *, uint32_t);
    typedef void *(*malloc_fn)(uint32_t);
    typedef void (*free_fn)(void *);
    typedef uint32_t (*mpu_alloc_fn)(void);
    typedef int (*mpu_configure_fn)(uint32_t, uint32_t, uint32_t,
                                    uint32_t, uint32_t);
    typedef void (*mpu_release_fn)(uint32_t);
    typedef int (*stage2_fn)(int);
    uint32_t allocation_size =
        (CANOPUS_BAND9_STAGE2_SIZE + 31u) & ~UINT32_C(31);
    uint8_t *raw_image;
    uint8_t *image;
    uint32_t used = 0;
    uint32_t region;
    int fd;
    int32_t got;
    int rc;
    (void)ignored;

    stage1_publish_result(ignored, (int32_t)CANOPUS_BAND9_STAGE1_ENTRY_MARKER);
    raw_image = ((malloc_fn)(uintptr_t)FW_KMEM_MALLOC)(allocation_size + 31u);
    if (raw_image == 0) return stage1_return(ignored, -10);
    image = (uint8_t *)(((uintptr_t)raw_image + 31u) & ~((uintptr_t)31u));
    fd = ((open_fn)(uintptr_t)FW_OPEN)(STAGE2_PATH, 1);
    if (fd < 0) {
        ((free_fn)(uintptr_t)FW_KMEM_FREE)(raw_image);
        return stage1_return(ignored, -11);
    }
    while (used < CANOPUS_BAND9_STAGE2_SIZE) {
        got = ((read_fn)(uintptr_t)FW_READ)(
            fd, image + used, CANOPUS_BAND9_STAGE2_SIZE - used);
        if (got <= 0) {
            ((close_fn)(uintptr_t)FW_CLOSE)(fd);
            ((free_fn)(uintptr_t)FW_KMEM_FREE)(raw_image);
            return stage1_return(ignored, -12);
        }
        used += (uint32_t)got;
    }
    ((close_fn)(uintptr_t)FW_CLOSE)(fd);
    region = ((mpu_alloc_fn)(uintptr_t)FW_MPU_ALLOC)();
    if (region >= CANOPUS_BAND9_MPU_REGION_COUNT) {
        ((free_fn)(uintptr_t)FW_KMEM_FREE)(raw_image);
        return stage1_return(ignored, -13);
    }
    if (((mpu_configure_fn)(uintptr_t)FW_MPU_CONFIGURE)(
            region, (uint32_t)(uintptr_t)image, allocation_size,
            CANOPUS_BAND9_EXEC_ACCESS_ATTR, CANOPUS_BAND9_EXEC_MEM_ATTR) != 0) {
        *(volatile uint32_t *)(uintptr_t)MPU_RNR = region;
        *(volatile uint32_t *)(uintptr_t)MPU_RLAR = 0u;
        __asm__ volatile("dsb sy\n"
                         "isb sy\n"
                         ::: "memory");
        ((mpu_release_fn)(uintptr_t)FW_MPU_RELEASE)(region);
        ((free_fn)(uintptr_t)FW_KMEM_FREE)(raw_image);
        return stage1_return(ignored, -14);
    }
    ((void (*)(unsigned))(uintptr_t)CANOPUS_FW_CACHE_SYNC)(1u);
    __asm__ volatile("dsb sy" ::: "memory");
    ((void (*)(unsigned))(uintptr_t)CANOPUS_FW_CACHE_SYNC)(0u);
    __asm__ volatile("dsb sy\nisb sy" ::: "memory");
    rc = ((stage2_fn)(uintptr_t)((uint32_t)(uintptr_t)image | 1u))(ignored);
    *(volatile uint32_t *)(uintptr_t)MPU_RNR = region;
    *(volatile uint32_t *)(uintptr_t)MPU_RLAR = 0u;
    __asm__ volatile("dsb sy\n"
                     "isb sy\n"
                     ::: "memory");
    ((mpu_release_fn)(uintptr_t)FW_MPU_RELEASE)(region);
    ((free_fn)(uintptr_t)FW_KMEM_FREE)(raw_image);
    return stage1_return(ignored, rc);
}
