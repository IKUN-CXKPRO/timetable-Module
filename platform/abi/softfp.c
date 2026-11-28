/*
 * softfp.c — 最小软浮点 / 64 位除法实现
 *
 * 背景：模块是 modlib，链接期不解析任何外部符号，clang 为 UnQLite 生成的
 * __aeabi_d* 与 __aeabi_*divmod 必须由模块自带。
 *
 * 只覆盖 UnQLite 实际引用的部分：
 *   __aeabi_dadd dsub dmul
 *   __aeabi_dcmpeq dcmplt dcmpgt dcmpge dcmple
 *   __aeabi_d2iz d2lz
 *   __aeabi_i2d l2d ui2d ul2d
 *   __aeabi_ldivmod uldivmod
 *
 * 舍入：就近偶数。denormal 直接置零（固件场景不涉及）。
 * 正确性用 platform/abi/softfp_test.c 在主机上与硬件 double 对拍。
 */
#include <stdint.h>

typedef union {
    double d;
    uint64_t u;
} dbl_t;

#define SIGN_BIT UINT64_C(0x8000000000000000)
#define EXP_MASK UINT64_C(0x7FF0000000000000)
#define FRAC_MASK UINT64_C(0x000FFFFFFFFFFFFF)
#define HIDDEN_BIT UINT64_C(0x0010000000000000)
#define QNAN UINT64_C(0x7FF8000000000000)

static int is_nan(uint64_t a)
{
    return ((a & EXP_MASK) == EXP_MASK) && (a & FRAC_MASK) != 0;
}

static int is_inf(uint64_t a)
{
    return ((a & EXP_MASK) == EXP_MASK) && (a & FRAC_MASK) == 0;
}

static int is_zero(uint64_t a)
{
    return (a & ~SIGN_BIT) == 0;
}

/* 把 sig（隐式位已左移到 bit 55）规格化为 double。exp 为偏置指数。 */
static uint64_t round_pack(int sign, int exp, uint64_t sig)
{
    if (sig == 0) {
        return sign ? SIGN_BIT : 0;
    }
    while ((sig & UINT64_C(0x0080000000000000)) == 0) {
        if (exp <= 0) {
            return sign ? SIGN_BIT : 0; /* 下溢 */
        }
        sig <<= 1;
        exp--;
    }
    if (exp >= 0x7FF) {
        return ((uint64_t)sign << 63) | EXP_MASK;
    }
    {
        uint64_t frac = sig >> 3;
        uint64_t guard = sig & 7;
        if (guard > 4 || (guard == 4 && (frac & 1))) {
            frac++;
            if (frac & (HIDDEN_BIT << 1)) {
                frac >>= 1;
                exp++;
                if (exp >= 0x7FF) {
                    return ((uint64_t)sign << 63) | EXP_MASK;
                }
            }
        }
        return ((uint64_t)sign << 63) | ((uint64_t)exp << 52) | (frac & FRAC_MASK);
    }
}

static uint64_t d_add_bits(uint64_t a, uint64_t b)
{
    int sa, sb, ea, eb;
    uint64_t ma, mb;

    if (is_nan(a) || is_nan(b)) return QNAN;
    if (is_inf(a)) {
        if (is_inf(b) && ((a ^ b) & SIGN_BIT)) return QNAN;
        return a;
    }
    if (is_inf(b)) return b;
    if (is_zero(a)) return b;
    if (is_zero(b)) return a;

    sa = (int)(a >> 63);
    sb = (int)(b >> 63);
    ea = (int)((a >> 52) & 0x7FF);
    eb = (int)((b >> 52) & 0x7FF);
    ma = a & FRAC_MASK;
    mb = b & FRAC_MASK;

    if (ea == 0) { ea = 1; } else { ma |= HIDDEN_BIT; }
    if (eb == 0) { eb = 1; } else { mb |= HIDDEN_BIT; }

    /* 保证 |a| >= |b| */
    if (ea < eb || (ea == eb && ma < mb)) {
        uint64_t tu = ma;
        int te = ea, ts = sa;
        ma = mb; ea = eb; sa = sb;
        mb = tu; eb = te; sb = ts;
    }

    {
        int shift = ea - eb;
        ma <<= 3;
        if (shift > 62) {
            mb = (mb != 0) ? 1 : 0;
        } else if (shift > 3) {
            uint64_t lost = mb & ((UINT64_C(1) << (shift - 3)) - 1);
            mb = (mb >> (shift - 3)) | (lost ? 1 : 0);
        } else if (shift > 0) {
            mb <<= (3 - shift);
        } else {
            mb <<= 3;
        }

        if (sa == sb) {
            uint64_t sig = ma + mb;
            if (sig & (HIDDEN_BIT << 4)) { /* 进位到 bit 56 */
                sig >>= 1;
                ea++;
            }
            return round_pack(sa, ea, sig);
        }
        {
            uint64_t sig = ma - mb;
            if (sig == 0) return 0;
            return round_pack(sa, ea, sig);
        }
    }
}

/* 从 128 位乘积 hi:lo 中取 bit(pos) 起的 53 位，pos >= 52 */
static uint64_t field53(uint64_t hi, uint64_t lo, int pos)
{
    if (pos >= 64) {
        int hb = pos - 63; /* 从 hi 取的位数，pos-64+1 */
        uint64_t h = (hb >= 64) ? hi : (hi & ((UINT64_C(1) << hb) - 1));
        int lb = 53 - hb;
        uint64_t l = (lb <= 0) ? 0 : (lo >> (64 - lb));
        return (h << lb) | l;
    } else {
        return (lo >> (pos - 52)) & ((UINT64_C(1) << 53) - 1);
    }
}

/* bit(pos) 以下的位是否非零 */
static int sticky_below(uint64_t hi, uint64_t lo, int pos)
{
    if (pos <= 0) return 0;
    if (pos < 64) {
        uint64_t mask = (pos >= 64) ? ~UINT64_C(0) : ((UINT64_C(1) << pos) - 1);
        return (lo & mask) != 0;
    }
    if (pos == 64) return lo != 0;
    if (pos < 128) {
        int n = pos - 64;
        uint64_t mask = (n >= 64) ? ~UINT64_C(0) : ((UINT64_C(1) << n) - 1);
        return lo != 0 || (hi & mask) != 0;
    }
    return hi != 0 || lo != 0;
}

static uint64_t d_mul_bits(uint64_t a, uint64_t b)
{
    int sa, sb, ea, eb;
    uint64_t ma, mb;

    if (is_nan(a) || is_nan(b)) return QNAN;
    sa = (int)(a >> 63);
    sb = (int)(b >> 63);
    ea = (int)((a >> 52) & 0x7FF);
    eb = (int)((b >> 52) & 0x7FF);
    ma = a & FRAC_MASK;
    mb = b & FRAC_MASK;

    if (is_inf(a) || is_inf(b)) {
        if (is_zero(a) || is_zero(b)) return QNAN;
        return ((uint64_t)(sa ^ sb) << 63) | EXP_MASK;
    }
    if (is_zero(a) || is_zero(b)) {
        return (uint64_t)(sa ^ sb) << 63;
    }
    if (ea == 0) { ea = 1; } else { ma |= HIDDEN_BIT; }
    if (eb == 0) { eb = 1; } else { mb |= HIDDEN_BIT; }

    {
        uint64_t a0 = ma & UINT64_C(0xFFFFFFFF);
        uint64_t a1 = ma >> 32;
        uint64_t b0 = mb & UINT64_C(0xFFFFFFFF);
        uint64_t b1 = mb >> 32;
        uint64_t p0 = a0 * b0;
        uint64_t p1 = a0 * b1;
        uint64_t p2 = a1 * b0;
        uint64_t p3 = a1 * b1;
        uint64_t mid = (p0 >> 32) + (p1 & UINT64_C(0xFFFFFFFF)) + (p2 & UINT64_C(0xFFFFFFFF));
        uint64_t lo = (p0 & UINT64_C(0xFFFFFFFF)) | (mid << 32);
        uint64_t hi = p3 + (p1 >> 32) + (p2 >> 32) + (mid >> 32);
        int n, pos, exp;
        uint64_t frac, guard, sticky;

        /* 找最高有效位 */
        n = 127;
        while (n >= 64 && ((hi >> (n - 64)) & 1) == 0) n--;
        if (n < 64) {
            n = 63;
            while (n >= 0 && ((lo >> n) & 1) == 0) n--;
        }
        if (n < 0) return (uint64_t)(sa ^ sb) << 63;

        /* 数值 = (hi:lo) * 2^(ea+eb-1023-104)，最高位 n 对应指数 ea+eb-1023+n-104 */
        exp = ea + eb - 1023 + n - 104;
        pos = n; /* 53 位尾数的最高位 */
        frac = field53(hi, lo, pos);
        guard = (pos >= 53) ? (int)(((pos - 53) < 64 ? ((lo >> (pos - 53)) & 1)
                                                     : ((hi >> (pos - 117)) & 1))) : 0;
        sticky = sticky_below(hi, lo, pos - 53);
        if (guard && (sticky || (frac & 1))) {
            frac++;
            if (frac & (HIDDEN_BIT << 1)) {
                frac >>= 1;
                exp++;
            }
        }
        frac &= FRAC_MASK;
        if (exp <= 0) return (uint64_t)(sa ^ sb) << 63;
        if (exp >= 0x7FF) return ((uint64_t)(sa ^ sb) << 63) | EXP_MASK;
        return ((uint64_t)(sa ^ sb) << 63) | ((uint64_t)exp << 52) | frac;
    }
}

double __aeabi_dadd(double a, double b)
{
    dbl_t x, y, r;
    x.d = a; y.d = b;
    r.u = d_add_bits(x.u, y.u);
    return r.d;
}

double __aeabi_dsub(double a, double b)
{
    dbl_t x, y, r;
    x.d = a; y.d = b;
    r.u = d_add_bits(x.u, y.u ^ SIGN_BIT);
    return r.d;
}

double __aeabi_dmul(double a, double b)
{
    dbl_t x, y, r;
    x.d = a; y.d = b;
    r.u = d_mul_bits(x.u, y.u);
    return r.d;
}

int __aeabi_dcmpeq(double a, double b)
{
    dbl_t x, y;
    x.d = a; y.d = b;
    if (is_nan(x.u) || is_nan(y.u)) return 0;
    if (is_zero(x.u) && is_zero(y.u)) return 1;
    return x.u == y.u;
}

int __aeabi_dcmplt(double a, double b)
{
    dbl_t x, y;
    x.d = a; y.d = b;
    if (is_nan(x.u) || is_nan(y.u)) return 0;
    if (is_zero(x.u) && is_zero(y.u)) return 0;
    if ((x.u >> 63) != (y.u >> 63)) return (int)(x.u >> 63);
    if (x.u >> 63) return x.u > y.u;
    return x.u < y.u;
}

int __aeabi_dcmpgt(double a, double b)
{
    return __aeabi_dcmplt(b, a);
}

int __aeabi_dcmpge(double a, double b)
{
    dbl_t x, y;
    x.d = a; y.d = b;
    if (is_nan(x.u) || is_nan(y.u)) return 0; /* NaN 比较恒为假 */
    return !__aeabi_dcmplt(a, b);
}

int __aeabi_dcmpun(double a, double b)
{
    dbl_t x, y;
    x.d = a; y.d = b;
    return (is_nan(x.u) || is_nan(y.u)) ? 1 : 0;
}

int __aeabi_dcmpne(double a, double b)
{
    return !__aeabi_dcmpeq(a, b);
}

int __aeabi_dcmple(double a, double b)
{
    dbl_t x, y;
    x.d = a; y.d = b;
    if (is_nan(x.u) || is_nan(y.u)) return 0;
    return !__aeabi_dcmplt(b, a);
}

int32_t __aeabi_d2iz(double a)
{
    dbl_t x;
    int sign, exp, shift;
    uint64_t frac;
    x.d = a;
    sign = (int)(x.u >> 63);
    exp = (int)((x.u >> 52) & 0x7FF);
    frac = x.u & FRAC_MASK;
    if (exp == 0x7FF || exp == 0) return 0;
    frac |= HIDDEN_BIT;
    shift = exp - 1023 - 52;
    if (shift >= 0) {
        if (shift > 11) return sign ? INT32_MIN : INT32_MAX;
        frac <<= shift;
    } else {
        if (-shift > 63) return 0;
        frac >>= -shift;
    }
    {
        int64_t v = (int64_t)frac;
        if (sign) v = -v;
        if (v > INT32_MAX) return INT32_MAX;
        if (v < INT32_MIN) return INT32_MIN;
        return (int32_t)v;
    }
}

int64_t __aeabi_d2lz(double a)
{
    dbl_t x;
    int sign, exp, shift;
    uint64_t frac;
    x.d = a;
    sign = (int)(x.u >> 63);
    exp = (int)((x.u >> 52) & 0x7FF);
    frac = x.u & FRAC_MASK;
    if (exp == 0x7FF || exp == 0) return 0;
    frac |= HIDDEN_BIT;
    shift = exp - 1023 - 52;
    if (shift >= 0) {
        if (shift > 11) return sign ? INT64_MIN : INT64_MAX;
        frac <<= shift;
    } else {
        if (-shift > 63) return 0;
        frac >>= -shift;
    }
    return sign ? -(int64_t)frac : (int64_t)frac;
}

static uint64_t u64_to_d_bits(uint64_t v, int sign)
{
    int n = 63;
    while (n >= 0 && ((v >> n) & 1) == 0) n--;
    if (n < 0) return sign ? SIGN_BIT : 0;
    if (n <= 52) {
        return ((uint64_t)sign << 63) | ((uint64_t)(1023 + n) << 52) |
               ((v << (52 - n)) & FRAC_MASK);
    }
    {
        int shift = n - 52;
        uint64_t frac = v >> shift;
        uint64_t lost = v & ((UINT64_C(1) << shift) - 1);
        uint64_t half = UINT64_C(1) << (shift - 1);
        if (lost > half || (lost == half && (frac & 1))) {
            frac++;
            if (frac & (HIDDEN_BIT << 1)) {
                frac >>= 1;
                n++;
            }
        }
        return ((uint64_t)sign << 63) | ((uint64_t)(1023 + n) << 52) | (frac & FRAC_MASK);
    }
}

double __aeabi_i2d(int32_t v)
{
    dbl_t r;
    r.u = u64_to_d_bits(v < 0 ? (uint64_t)(-(int64_t)v) : (uint64_t)v, v < 0);
    return r.d;
}

double __aeabi_l2d(int64_t v)
{
    dbl_t r;
    r.u = u64_to_d_bits(v < 0 ? (uint64_t)(-v) : (uint64_t)v, v < 0);
    return r.d;
}

double __aeabi_ui2d(uint32_t v)
{
    dbl_t r;
    r.u = u64_to_d_bits((uint64_t)v, 0);
    return r.d;
}

double __aeabi_ul2d(uint64_t v)
{
    dbl_t r;
    r.u = u64_to_d_bits(v, 0);
    return r.d;
}

/* ---- 64 位除法：严格按 ARM RTABI 在 r0:r1 返回 quot、r2:r3 返回 rem ---- */

typedef struct {
    uint64_t quot;
    uint64_t rem;
} udivmod_t;

typedef struct {
    int64_t quot;
    int64_t rem;
} sdivmod_t;

static uint64_t __attribute__((used)) udiv64(uint64_t n, uint64_t d, uint64_t *rem)
{
    uint64_t q = 0;
    uint64_t r = 0;
    int i;
    if (d == 0) {
        if (rem) *rem = 0;
        return 0;
    }
    for (i = 63; i >= 0; i--) {
        r = (r << 1) | ((n >> i) & 1);
        if (r >= d) {
            r -= d;
            q |= (UINT64_C(1) << i);
        }
    }
    if (rem) *rem = r;
    return q;
}

static int64_t __attribute__((used)) sdiv64(int64_t a, int64_t b, int64_t *rem_out)
{
    int sa = a < 0, sb = b < 0;
    uint64_t ua = sa ? (uint64_t)(-a) : (uint64_t)a;
    uint64_t ub = sb ? (uint64_t)(-b) : (uint64_t)b;
    uint64_t rem = 0;
    uint64_t q = udiv64(ua, ub, &rem);
    if (rem_out) *rem_out = sa ? -(int64_t)rem : (int64_t)rem;
    return (sa ^ sb) ? -(int64_t)q : (int64_t)q;
}

#if defined(__arm__) || defined(__thumb__)
/*
 * Clang 不支持 ARMCC 的 __value_in_regs，直接返回 16B 结构体会被编译成 sret（r0=输出指针），
 * 导致调用方按 RTABI 传 r0:r1=a, r2:r3=b 时被解引用为指针而瞬间崩溃。
 * 用 naked 包装严格按 RTABI 在 r0:r1 返回 quot，r2:r3 返回 rem。
 */
__attribute__((naked)) void __aeabi_uldivmod(void)
{
    __asm__ volatile(
        "push {r4, lr}\n"
        "sub sp, #16\n"
        "add r4, sp, #8\n"
        "str r4, [sp, #0]\n"
        "bl udiv64\n"
        "ldrd r2, r3, [sp, #8]\n"
        "add sp, #16\n"
        "pop {r4, pc}\n"
    );
}

__attribute__((naked)) void __aeabi_ldivmod(void)
{
    __asm__ volatile(
        "push {r4, lr}\n"
        "sub sp, #16\n"
        "add r4, sp, #8\n"
        "str r4, [sp, #0]\n"
        "bl sdiv64\n"
        "ldrd r2, r3, [sp, #8]\n"
        "add sp, #16\n"
        "pop {r4, pc}\n"
    );
}
#else
udivmod_t __aeabi_uldivmod(uint64_t a, uint64_t b)
{
    udivmod_t r;
    r.quot = udiv64(a, b, &r.rem);
    return r;
}

sdivmod_t __aeabi_ldivmod(int64_t a, int64_t b)
{
    sdivmod_t out;
    out.quot = sdiv64(a, b, &out.rem);
    return out;
}
#endif
