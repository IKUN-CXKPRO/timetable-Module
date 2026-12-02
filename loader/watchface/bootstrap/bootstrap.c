/*
 * bootstrap.c — Band 11 (q66) 独立 ELF 加载器（PIC stage1）
 *
 * 复用自 Research/Minecraft/ELF/loader/bootstrap.c：
 * 在无 insmod 的固件上，从 Lua 持有的 Umem 字符串通过 NSH exec 进入，
 * 读取 /data/timetable/timetable-<model>-<firmware>.elf，重定位 ET_REL ARM 段，刷新 I/D 缓存并调用 .init_array。
 */
#include <stdint.h>
#if defined(FW_O66_MPU) && FW_O66_MPU
#include "../n67/canopus_arm_reloc.h"
#endif

#define REG32(p) (*(volatile uint32_t *)(uintptr_t)(p))

struct elf_header {
    uint8_t ident[16];
    uint16_t type, machine;
    uint32_t version, entry, phoff, shoff, flags;
    uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
};
struct elf_section { uint32_t name, type, flags, addr, offset, size, link, info, align, entsize; };
struct elf_symbol { uint32_t name, value, size; uint8_t info, other; uint16_t section; };
struct elf_rel { uint32_t offset, info; };
struct mapped_section { uint32_t offset, address; };
struct mallinfo { uint32_t arena, ordblks, aordblks, mxordblk, uordblks, fordblks, usmblks; };
struct work {
    struct mapped_section sections[64];
    uint8_t *image;
    uint32_t image_size, invoked;
#if FW_COOPERATIVE_LOAD
    uint8_t *file;
    uint32_t file_size, received, phase, cursor, section, reloc_at, relocated;
    volatile int32_t *mailbox;
#endif
#if defined(FW_O66_MPU) && FW_O66_MPU
    uint32_t lease_region, lease_owned, lease_active, lease_prior_base;
#endif
};

static void zero(void *p, uint32_t n) { volatile uint8_t *d = p; while (n--) *d++ = 0; }
static void copy(void *d, const void *s, uint32_t n) { uint8_t *a = d; const uint8_t *b = s; while (n--) *a++ = *b++; }

void __aeabi_memcpy(void *d, const void *s, uint32_t n) { copy(d, s, n); }
void __aeabi_memcpy4(void *d, const void *s, uint32_t n) { copy(d, s, n); }
void __aeabi_memclr(void *d, uint32_t n) { zero(d, n); }
void __aeabi_memclr4(void *d, uint32_t n) { zero(d, n); }

static int identity(const char *actual, const char *expected) {
    while (*expected) if (*actual++ != *expected++) return 0;
    return *actual == 0 || *actual == '\n' || *actual == '\r';
}

static void *allocate(uint32_t size) {
    typedef void *(*align_fn)(void *, uint32_t, uint32_t);
    uint32_t heap = REG32(FW_UMEM_SLOT);
    if (!heap) return 0;
#if !FW_COOPERATIVE_LOAD
    typedef void (*info_fn)(struct mallinfo *, void *);
    struct mallinfo info;
    if (size > 1048576u) return 0;
    ((info_fn)(uintptr_t)FW_MALLINFO)(&info, (void *)(uintptr_t)heap);
    if (info.mxordblk < size + 1024u) return 0;
#endif
    return ((align_fn)(uintptr_t)FW_MEMALIGN)((void *)(uintptr_t)heap, 32u, size);
}

static void release(void *p) { if (p) ((void (*)(void *))(uintptr_t)FW_FREE)(p); }

#if defined(FW_O66_MPU) && FW_O66_MPU
static int map_o66_mpu(struct work *w) {
    uint32_t base = (uint32_t)(uintptr_t)w->image;
    uint32_t size = w->image_size;
    uint32_t end = base + size - 1u;
    uint32_t saved, irq, result = 1u;
    unsigned region;
    if ((base & 31u) || (size & 31u)) return -403;
    region = ((unsigned (*)(void))(uintptr_t)FW_MPU_ALLOCATE)();
    if (region >= FW_MPU_REGION_COUNT) return -403;
    w->lease_region = region;
    w->lease_owned = 1u;
    __asm__ volatile("mrs %0, primask\ncpsid i" : "=r"(irq) :: "memory");
    saved = REG32(FW_MPU_RNR);
    for (uint32_t i = 0; i < FW_MPU_REGION_COUNT; i++) {
        REG32(FW_MPU_RNR) = i;
        uint32_t lo = REG32(FW_MPU_RBAR), hi = REG32(FW_MPU_RLAR);
        if ((hi & 1u) && base <= (hi | 31u) && end >= (lo & ~31u)) result = 0u;
        if (i == w->lease_region) {
            w->lease_prior_base = lo;
            if (hi & 1u) result = 0u;
        }
    }
    REG32(FW_MPU_RNR) = saved;
    if (result) {
        int rc = ((int (*)(unsigned, unsigned, unsigned, unsigned, unsigned))(uintptr_t)FW_MPU_CONFIGURE)(
            w->lease_region, base, size, FW_IMAGE_ACCESS_ATTR, FW_EXEC_MEM_ATTR);
        if (rc) result = 0u;
        else w->lease_active = 1u;
        REG32(FW_MPU_RNR) = saved;
    }
    __asm__ volatile("msr primask, %0" :: "r"(irq) : "memory");
    return result ? 0 : -403;
}

static void release_image(struct work *w) {
    if (w->lease_owned) {
        uint32_t irq, saved;
        __asm__ volatile("mrs %0, primask\ncpsid i" : "=r"(irq) :: "memory");
        saved = REG32(FW_MPU_RNR);
        if (w->lease_active) {
            REG32(FW_MPU_RNR) = w->lease_region;
            REG32(FW_MPU_RLAR) = 0u;
            ((void (*)(void))(uintptr_t)FW_CACHE_BARRIER)();
            REG32(FW_MPU_RBAR) = w->lease_prior_base;
        }
        REG32(FW_MPU_RNR) = saved;
        ((void (*)(unsigned))(uintptr_t)FW_MPU_RELEASE)(w->lease_region);
        w->lease_owned = 0u;
        w->lease_active = 0u;
        __asm__ volatile("msr primask, %0" :: "r"(irq) : "memory");
    }
    release(w->image);
}
#else
static void release_image(struct work *w) { release(w->image); }
#endif

static int publish(void) {
    ((void (*)(void))(uintptr_t)FW_CACHE_D_CLEAN)();
    ((void (*)(void))(uintptr_t)FW_CACHE_BARRIER)();
    ((void (*)(void))(uintptr_t)FW_CACHE_I_INVALIDATE)();
    ((void (*)(void))(uintptr_t)FW_CACHE_BARRIER)();
    return 0;
}

static int span(uint32_t offset, uint32_t size, uint32_t total) { return offset <= total && size <= total - offset; }
static uint32_t u32(const void *p) { const uint8_t *b = p; return b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24); }
static void put32(void *p, uint32_t value) { uint8_t *b = p; for (uint32_t i = 0; i < 4; i++) b[i] = (uint8_t)(value >> (i * 8)); }

static int load_module(struct work *w, const uint8_t *file, uint32_t length) {
    const struct elf_header *h = (const void *)file;
    const struct elf_section *sections;
    uint32_t total = 0u;
    if (length < sizeof(*h) || u32(file) != 0x464c457fu || h->ident[4] != 1 || h->ident[5] != 1 ||
        h->ident[6] != 1 || h->type != 1 || h->machine != 40 || h->version != 1 ||
        h->shnum < 2 || h->shnum > 64 || h->shentsize != 40 || h->shoff % 4 ||
        !span(h->shoff, (uint32_t)h->shnum * 40u, length)) return -401;
    sections = (const void *)(file + h->shoff);
#if FW_COOPERATIVE_LOAD
    if (w->phase == 0) {
#endif
    for (uint32_t i = 1; i < h->shnum; i++) {
        const struct elf_section *s = sections + i;
        if (s->type != 8 && !span(s->offset, s->size, length)) return -402;
        if (!(s->flags & 2u) || !s->size) continue;
        if (s->align > 32u || (s->align && (s->align & (s->align - 1u))) ||
            (s->type != 1 && s->type != 8 && s->type != 14) || (s->flags & 5u) == 5u) return -402;
        total = (total + 31u) & ~31u;
#if FW_COOPERATIVE_LOAD
        if (s->size > UINT32_MAX - 31u - total) return -403;
#else
        if (total > 1048576u || s->size > 1048576u - total) return -403;
#endif
        w->sections[i].offset = total;
        total += s->size;
    }
    w->image_size = (total + 31u) & ~31u;
    w->image = allocate(w->image_size);
    if (!w->image) return -403;
#if defined(FW_O66_MPU) && FW_O66_MPU
    if (map_o66_mpu(w) != 0) return -403;
#endif
#if FW_COOPERATIVE_LOAD
        w->phase = 1;
    }
    if (w->phase == 1) {
        uint32_t n = w->image_size - w->cursor;
        if (n > 4096u) n = 4096u;
        zero(w->image + w->cursor, n);
        w->cursor += n;
        w->mailbox[9] = 2; w->mailbox[10] = w->cursor; w->mailbox[11] = w->image_size;
        if (w->cursor == w->image_size) { w->phase = 2; w->section = 1; w->cursor = 0; }
        return 1;
    }
    if (w->phase == 2) {
        while (w->section < h->shnum) {
            const struct elf_section *s = sections + w->section;
            if ((s->flags & 2u) && s->size) {
                uint8_t *dest = w->image + w->sections[w->section].offset;
                w->sections[w->section].address = (uint32_t)(uintptr_t)dest -
                    ((s->flags & 4u) ? FW_MEMORY_CODE_ALIAS_DELTA : 0u);
                if (s->type != 8) {
                    uint32_t n = s->size - w->cursor;
                    if (n > 4096u) n = 4096u;
                    copy(dest + w->cursor, file + s->offset + w->cursor, n);
                    w->cursor += n;
                    if (w->cursor < s->size) return 1;
                }
            }
            w->section++; w->cursor = 0;
            w->mailbox[9] = 3; w->mailbox[10] = w->section; w->mailbox[11] = h->shnum;
            return 1;
        }
        w->phase = 3; w->section = 1;
    }
    uint32_t remaining = 128u;
    for (uint32_t i = w->section; i < h->shnum; i++) {
        w->section = i;
#else
    zero(w->image, w->image_size);
    for (uint32_t i = 1; i < h->shnum; i++) {
        const struct elf_section *s = sections + i;
        if (!(s->flags & 2u) || !s->size) continue;
        uint8_t *dest = w->image + w->sections[i].offset;
        w->sections[i].address = (uint32_t)(uintptr_t)dest - ((s->flags & 4u) ? FW_MEMORY_CODE_ALIAS_DELTA : 0u);
        if (s->type != 8) copy(dest, file + s->offset, s->size);
    }
    for (uint32_t i = 1; i < h->shnum; i++) {
#endif
        const struct elf_section *s = sections + i;
        if (s->type != 9) { if (s->type == 4) return -404; continue; }
        if (s->info >= h->shnum || !(sections[s->info].flags & 2u)) continue;
        if (s->link >= h->shnum || s->entsize != 8 || s->size % 8) return -404;
        const struct elf_section *table = sections + s->link;
        if (table->type != 2 || table->entsize != 16 || table->size % 16) return -404;
#if FW_COOPERATIVE_LOAD
        uint32_t first = w->reloc_at;
        w->reloc_at = 0;
#else
        uint32_t first = 0;
#endif
        for (uint32_t j = first; j < s->size; j += 8) {
#if FW_COOPERATIVE_LOAD
            if (!remaining--) {
                w->reloc_at = j;
                w->mailbox[9] = 4; w->mailbox[10] = w->relocated;
                return 1;
            }
            w->relocated++;
#endif
            const struct elf_rel *r = (const void *)(file + s->offset + j);
            uint32_t kind = r->info & 255u, index = r->info >> 8;
            if (!kind) continue;
            if (index >= table->size / 16u || !span(r->offset, 4, sections[s->info].size)) return -404;
            const struct elf_symbol *symbol = (const void *)(file + table->offset + index * 16u);
            if (!symbol->section || symbol->section >= h->shnum || !w->sections[symbol->section].address ||
                (symbol->value & ~1u) > sections[symbol->section].size) return -405;
            uint32_t value = w->sections[symbol->section].address + symbol->value;
            uint8_t *place = w->image + w->sections[s->info].offset + r->offset;
            uint32_t before = u32(place), p = w->sections[s->info].address + r->offset;
            if (kind == 2 || kind == 38) put32(place, before + value);
            else if (kind == 3) put32(place, before + value - p);
            else if (kind == 10 || kind == 30) {
                uint32_t lo = before & 65535u, hi = before >> 16, sign = (lo >> 10) & 1u;
                if (!(sections[s->info].flags & 4u) || !(sections[symbol->section].flags & 4u) ||
                    (lo & 0xf800u) != 0xf000u || (hi & 0xd000u) != (kind == 10 ? 0xd000u : 0x9000u) ||
                    (kind == 10 && !(value & 1u))) return -406;
#if defined(FW_O66_MPU) && FW_O66_MPU
                /* Reuse the complete Canopus branch relocation primitive
                 * already used by the N67 loader. Preserve endpoint guards. */
                (void)sign;
                if (canopus_arm_rel_apply(kind, place, value, p) != CANOPUS_RELOC_OK) return -406;
#else
                uint32_t bits = (sign << 24) | ((1u ^ ((hi >> 13) & 1u) ^ sign) << 23) |
                                ((1u ^ ((hi >> 11) & 1u) ^ sign) << 22) | ((lo & 1023u) << 12) | ((hi & 2047u) << 1);
                int32_t addend = (int32_t)(bits << 7) >> 7;
                int32_t delta = (int32_t)((value & ~1u) + (uint32_t)addend - p);
                if ((delta & 1) || delta < -16777216 || delta > 16777214) return -406;
                bits = (uint32_t)delta; sign = (bits >> 24) & 1u;
                lo = (lo & 0xf800u) | (sign << 10) | ((bits >> 12) & 1023u);
                hi = (hi & 0xd000u) | ((1u ^ ((bits >> 23) & 1u) ^ sign) << 13) |
                     ((1u ^ ((bits >> 22) & 1u) ^ sign) << 11) | ((bits >> 1) & 2047u);
                put32(place, lo | (hi << 16));
#endif
            } else if (kind == 42) {
                int32_t addend = (int32_t)(before << 1) >> 1;
                put32(place, (before & 0x80000000u) | ((value + (uint32_t)addend - p) & 0x7fffffffu));
            } else if (kind == 47 || kind == 48) {
                uint32_t lo = before & 0xffffu, hi = before >> 16;
                uint32_t immediate = ((lo & 15u) << 12) | ((lo & 0x400u) << 1) | ((hi & 0x7000u) >> 4) | (hi & 255u);
                uint32_t resolved = value + (uint32_t)(int32_t)(int16_t)immediate;
                immediate = kind == 48 ? resolved >> 16 : resolved & 0xffffu;
                lo = (lo & ~0x40fu) | ((immediate >> 12) & 15u) | ((immediate >> 1) & 0x400u);
                hi = (hi & ~0x70ffu) | ((immediate << 4) & 0x7000u) | (immediate & 255u);
                put32(place, lo | (hi << 16));
            } else return -406;
        }
    }
    int rc = publish();
    if (rc) return rc;
    uint32_t count = 0;
    for (uint32_t i = 1; i < h->shnum; i++) {
        const struct elf_section *s = sections + i;
        if (s->type != 14 || !(s->flags & 2u)) continue;
        if (s->size % 4) return -407;
        for (uint32_t j = 0; j < s->size; j += 4) {
            uint32_t entry = u32(w->image + w->sections[i].offset + j), valid = 0;
            for (uint32_t k = 1; k < h->shnum; k++)
                if ((sections[k].flags & 6u) == 6u && (entry & ~1u) >= w->sections[k].address &&
                    (entry & ~1u) - w->sections[k].address < sections[k].size) valid = 1;
            if (!valid) return -407;
            w->invoked++; count++;
            rc = ((int (*)(void))(uintptr_t)(entry | 1u))();
            if (rc) return rc;
        }
    }
    return count ? 0 : -408;
}

__attribute__((used, noinline))
int bootstrap_main(volatile int32_t *mailbox) {
#if FW_COOPERATIVE_LOAD
    typedef int (*open_fn)(const char *, int, ...);
    typedef int (*read_fn)(int, void *, uint32_t);
    typedef int64_t (*seek_fn)(int, int64_t, int);
    typedef int (*close_fn)(int);
    struct work *w = (void *)(uintptr_t)(uint32_t)mailbox[8];
    int fd = -1, rc = -301;
    if (!identity((const char *)FW_VERSION_ADDR, FW_EXPECTED_VERSION)) { rc = -201; goto step_done; }
    if (mailbox[12]) { rc = -609; goto step_done; }
    if (!w) {
        fd = ((open_fn)(uintptr_t)FW_OPEN)(TT_DEV_PATH, 1);
        if (fd >= 0) { rc = -515; goto step_done; }
        w = allocate(sizeof(*w));
        if (!w) { rc = -303; goto step_done; }
        zero(w, sizeof(*w));
        w->mailbox = mailbox;
        mailbox[8] = (int32_t)(uintptr_t)w;
        fd = ((open_fn)(uintptr_t)FW_OPEN)(TT_ELF_PATH, 1);
        if (fd < 0) { rc = -304; goto step_done; }
        int64_t length = ((seek_fn)(uintptr_t)FW_LSEEK)(fd, 0, 2);
        /* Use the file's actual size; only reject unrepresentable allocations. */
        if (length <= 0 || length > UINT32_MAX - 31u) { rc = -304; goto step_done; }
        w->file_size = (uint32_t)length;
        w->file = allocate(w->file_size);
        if (!w->file) { rc = -303; goto step_done; }
        ((close_fn)(uintptr_t)FW_CLOSE)(fd);
        fd = -1;
    }
    if (w->received < w->file_size) {
        /* Each exec has its own file table: reopen/seek/close within the slice. */
        fd = ((open_fn)(uintptr_t)FW_OPEN)(TT_ELF_PATH, 1);
        if (fd < 0 || ((seek_fn)(uintptr_t)FW_LSEEK)(fd, w->received, 0) != w->received) {
            rc = -304; goto step_done;
        }
        uint32_t n = w->file_size - w->received;
        if (n > 4096u) n = 4096u;
        int got = ((read_fn)(uintptr_t)FW_READ)(fd, w->file + w->received, n);
        if (got <= 0 || (uint32_t)got > n) { rc = -304; goto step_done; }
        w->received += (uint32_t)got;
        mailbox[9] = 1; mailbox[10] = w->received; mailbox[11] = w->file_size;
        rc = 1; goto step_done;
    }
    rc = load_module(w, w->file, w->file_size);
step_done:
    if (fd >= 0) ((close_fn)(uintptr_t)FW_CLOSE)(fd);
    if (rc == 1) { mailbox[0] = rc; return rc; }
    if (w) {
        if (!w->invoked) release_image(w);
        else { mailbox[1] = (int32_t)(uintptr_t)w->image; mailbox[2] = (int32_t)w->image_size; }
        release(w->file); release(w); mailbox[8] = 0;
    }
    mailbox[0] = rc;
    return rc;
#else
    typedef int (*open_fn)(const char *, int, ...);
    typedef int (*read_fn)(int, void *, uint32_t);
    typedef int (*close_fn)(int);
    int rc = -301, fd = -1;
    uint8_t *file = 0;
    struct work *w = 0;
    mailbox[0] = rc;
    if (!identity((const char *)FW_VERSION_ADDR, FW_EXPECTED_VERSION)) { rc = -201; goto done; }
    fd = ((open_fn)(uintptr_t)FW_OPEN)(TT_DEV_PATH, 0);
    if (fd >= 0) { ((close_fn)(uintptr_t)FW_CLOSE)(fd); fd = -1; rc = -515; goto done; }
    file = allocate(MODULE_SIZE);
    w = allocate(sizeof(*w));
    if (w) zero(w, sizeof(*w));
    if (!file || !w) { rc = -303; goto done; }
    fd = ((open_fn)(uintptr_t)FW_OPEN)(TT_ELF_PATH, 1);
    if (fd < 0) { rc = -304; goto done; }
    uint32_t received = 0;
    while (received < MODULE_SIZE) {
        int n = ((read_fn)(uintptr_t)FW_READ)(fd, file + received, MODULE_SIZE - received);
        if (n <= 0 || (uint32_t)n > MODULE_SIZE - received) { rc = -304; goto done; }
        received += (uint32_t)n;
    }
    uint8_t extra;
    if (((read_fn)(uintptr_t)FW_READ)(fd, &extra, 1) != 0) { rc = -304; goto done; }
    uint32_t crc = 0xffffffffu;
    for (uint32_t i = 0; i < MODULE_SIZE; i++) {
        crc ^= file[i];
        for (uint32_t j = 0; j < 8; j++) crc = (crc >> 1) ^ (0xedb88320u & -(crc & 1u));
    }
    if ((~crc) != MODULE_CRC) { rc = -304; goto done; }
    rc = load_module(w, file, MODULE_SIZE);
done:
    if (fd >= 0) ((close_fn)(uintptr_t)FW_CLOSE)(fd);
    if (w) {
        if (!w->invoked) release_image(w);
        else { mailbox[1] = (int32_t)(uintptr_t)w->image; mailbox[2] = (int32_t)w->image_size; }
    }
    release(file); release(w); mailbox[0] = rc;
    return rc;
#endif
}

__attribute__((naked, used, section(".text.entry")))
void bootstrap_entry(void) {
    __asm__ volatile("ldr r0, 1f\nb.w bootstrap_main\n.balign 4\n1: .word 0\n");
}
