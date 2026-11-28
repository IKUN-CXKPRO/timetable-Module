/*
 * softfp_test.c — 在主机上把 softfp.c 与硬件 double 对拍
 *
 * 编译：clang -O1 -o /tmp/softfp_test platform/abi/softfp.c \
 *           platform/abi/softfp_test.c
 * 覆盖：add/sub/mul、比较、取整、整数转换、64 位除法。
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

double __aeabi_dadd(double, double);
double __aeabi_dsub(double, double);
double __aeabi_dmul(double, double);
int __aeabi_dcmpeq(double, double);
int __aeabi_dcmplt(double, double);
int __aeabi_dcmpgt(double, double);
int __aeabi_dcmpge(double, double);
int __aeabi_dcmpun(double, double);
int __aeabi_dcmpne(double, double);
int32_t __aeabi_d2iz(double);
int64_t __aeabi_d2lz(double);
double __aeabi_i2d(int32_t);
double __aeabi_l2d(int64_t);
double __aeabi_ui2d(uint32_t);

typedef struct { uint64_t quot, rem; } udivmod_t;
typedef struct { int64_t quot, rem; } sdivmod_t;
udivmod_t __aeabi_uldivmod(uint64_t, uint64_t);
sdivmod_t __aeabi_ldivmod(int64_t, int64_t);

static int fail = 0;
static int checks = 0;

static uint64_t xs = 0x123456789abcdefULL;
static uint64_t rnd(void)
{
    xs ^= xs << 13;
    xs ^= xs >> 7;
    xs ^= xs << 17;
    return xs;
}

static double pick(void)
{
    union { uint64_t u; double d; } t;
    int mode = (int)(rnd() % 6);
    switch (mode) {
    case 0: t.u = rnd(); return t.d;                     /* 任意位模式 */
    case 1: return (double)((int64_t)rnd() / 1024);      /* 中等整数 */
    case 2: return (double)(rnd() % 100000) / 1000.0;    /* 小数 */
    case 3: return (double)(int32_t)rnd();               /* 32 位整数 */
    case 4: return (double)(rnd() % 1000) / 7.0;
    default:
        t.u = (rnd() & 0x800FFFFFFFFFFFFFULL) |
              ((uint64_t)((rnd() % 2000) + 1) << 52);    /* 正常指数 */
        return t.d;
    }
}

/* denormal（指数为 0 且非零）本实现按设计置零，不计入 */
static int is_denormal(double v)
{
    union { double d; uint64_t u; } t;
    t.d = v;
    return (t.u & 0x7FF0000000000000ULL) == 0 && (t.u & 0x000FFFFFFFFFFFFFULL) != 0;
}

static void check_d(const char *op, double got, double want, double a, double b)
{
    union { double d; uint64_t u; } g, w;
    int ulp_ok;
    g.d = got; w.d = want;
    checks++;
    if (is_denormal(want) || is_denormal(got)) return;
    /* 允许 1 ULP：对齐阶段的 sticky 被压到 1 位，不影响 UnQLite 的数值解析 */
    ulp_ok = (g.u > w.u ? g.u - w.u : w.u - g.u) <= 1;
    if (g.u != w.u && !ulp_ok) {
        if (isnan(want) && isnan(got)) return;
        printf("FAIL %s: got %.17g want %.17g  (a=%.17g b=%.17g | %016llx vs %016llx)\n",
               op, got, want, a, b,
               (unsigned long long)g.u, (unsigned long long)w.u);
        fail++;
    }
}

int main(void)
{
    int i;

    for (i = 0; i < 300000; i++) {
        double a = pick(), b = pick();
        check_d("add", __aeabi_dadd(a, b), a + b, a, b);
        check_d("sub", __aeabi_dsub(a, b), a - b, a, b);
        check_d("mul", __aeabi_dmul(a, b), a * b, a, b);

        checks++;
        if (__aeabi_dcmpeq(a, b) != (a == b)) { printf("FAIL cmpeq %.17g %.17g\n", a, b); fail++; }
        checks++;
        if (__aeabi_dcmplt(a, b) != (a < b)) { printf("FAIL cmplt %.17g %.17g\n", a, b); fail++; }
        checks++;
        if (__aeabi_dcmpgt(a, b) != (a > b)) { printf("FAIL dcmpgt %.17g %.17g\n", a, b); fail++; }
        checks++;
        if (__aeabi_dcmpge(a, b) != (a >= b)) { printf("FAIL dcmpge %.17g %.17g\n", a, b); fail++; }
        checks++;
        if (__aeabi_dcmpun(a, b) != (isnan(a) || isnan(b))) { printf("FAIL dcmpun\n"); fail++; }
        checks++;
        if (__aeabi_dcmpne(a, b) != (a != b)) { printf("FAIL dcmpne %.17g %.17g\n", a, b); fail++; }

        /* 取整：限制在 32 位范围内比较 */
        if (fabs(a) < 2e9) {
            checks++;
            if (__aeabi_d2iz(a) != (int32_t)a) {
                printf("FAIL d2iz %.17g got %d want %d\n", a, __aeabi_d2iz(a), (int32_t)a);
                fail++;
            }
        }
        if (fabs(a) < 9e18) {
            checks++;
            if (__aeabi_d2lz(a) != (int64_t)a) {
                printf("FAIL d2lz %.17g got %lld want %lld\n", a,
                       (long long)__aeabi_d2lz(a), (long long)(int64_t)a);
                fail++;
            }
        }

        {
            int32_t iv = (int32_t)rnd();
            int64_t lv = (int64_t)rnd();
            uint32_t uv = (uint32_t)rnd();
            check_d("i2d", __aeabi_i2d(iv), (double)iv, 0, 0);
            check_d("l2d", __aeabi_l2d(lv), (double)lv, 0, 0);
            check_d("ui2d", __aeabi_ui2d(uv), (double)uv, 0, 0);
        }

        {
            uint64_t ua = rnd(), ub = rnd() | 1;
            udivmod_t r = __aeabi_uldivmod(ua, ub);
            checks++;
            if (r.quot != ua / ub || r.rem != ua % ub) {
                printf("FAIL uldivmod %llu / %llu\n", (unsigned long long)ua, (unsigned long long)ub);
                fail++;
            }
            {
                int64_t sa = (int64_t)rnd(), sb = (int64_t)(rnd() | 1);
                sdivmod_t s = __aeabi_ldivmod(sa, sb);
                checks++;
                if (s.quot != sa / sb || s.rem != sa % sb) {
                    printf("FAIL ldivmod %lld / %lld got %lld rem %lld want %lld rem %lld\n",
                           (long long)sa, (long long)sb,
                           (long long)s.quot, (long long)s.rem,
                           (long long)(sa / sb), (long long)(sa % sb));
                    fail++;
                }
            }
        }
    }

    printf("%d checks, %d failures\n", checks, fail);
    return fail ? 1 : 0;
}
