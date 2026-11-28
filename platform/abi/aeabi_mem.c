/*
 * aeabi_mem.c — 结构体赋值/聚合初始化会下降成 __aeabi_mem* 调用。
 *
 * modlib 不做符号解析，所以模块必须自带这几个实现，否则 ELF 会带
 * 未定义符号（加载器不会替你补）。只实现 ARM EABI 的四个入口。
 */
#include <stdint.h>

void __aeabi_memcpy(void *dest, const void *src, uint32_t n)
{
    uint8_t *d = (uint8_t *)dest;
    const uint8_t *s = (const uint8_t *)src;
    while (n-- > 0u) *d++ = *s++;
}

void __aeabi_memcpy4(void *dest, const void *src, uint32_t n)
{
    __aeabi_memcpy(dest, src, n);
}

void __aeabi_memcpy8(void *dest, const void *src, uint32_t n)
{
    __aeabi_memcpy(dest, src, n);
}

void __aeabi_memmove(void *dest, const void *src, uint32_t n)
{
    uint8_t *d = (uint8_t *)dest;
    const uint8_t *s = (const uint8_t *)src;
    if (d == s || n == 0u) return;
    if (d < s) {
        while (n-- > 0u) *d++ = *s++;
    } else {
        d += n;
        s += n;
        while (n-- > 0u) *--d = *--s;
    }
}

void __aeabi_memset(void *dest, uint32_t n, int c)
{
    uint8_t *d = (uint8_t *)dest;
    while (n-- > 0u) *d++ = (uint8_t)c;
}

void __aeabi_memset4(void *dest, uint32_t n, int c)
{
    __aeabi_memset(dest, n, c);
}

void __aeabi_memclr(void *dest, uint32_t n)
{
    __aeabi_memset(dest, n, 0);
}

void __aeabi_memclr4(void *dest, uint32_t n)
{
    __aeabi_memclr(dest, n);
}

void __aeabi_memclr8(void *dest, uint32_t n)
{
    __aeabi_memclr(dest, n);
}
