/* sf1.h をホストの FPU と突き合わせる (docs/stage020-cxx.md 5 章)。
 *
 *   sf1host [<1 つの形式あたりの組の数>]
 *
 * 端の値 (0・無限大・NaN・非正規化数・最大・最小・1 の前後) の全部の組と，
 * 決まった種から作る乱数のビット列の組で，四則・比較・変換の結果のビット列を
 * 比べる。NaN はホストと符号と仮数の決め方が違うので，NaN であることだけを
 * 比べる。範囲を超える整数への変換は C が定めないので比べない。
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef long long i64;
typedef unsigned long long u64;
typedef unsigned int u32;

#include "sf1.h"

static long bad, count;

static double dof(u64 b) { double d; memcpy(&d, &b, 8); return d; }
static u64 bitsd(double d) { u64 b; memcpy(&b, &d, 8); return b; }
static float fof(u64 v) { u32 b = (u32)v; float f; memcpy(&f, &b, 4); return f; }
static u64 bitsf(float f) { u32 b; memcpy(&b, &f, 4); return b; }

static void same(const char *op, u64 a, u64 b, u64 got, u64 want, int fmt)
{
    count++;
    if (got == want)
        return;
    if (sf_unpack(want, fmt).cls == SF_NAN && sf_unpack(got, fmt).cls == SF_NAN)
        return;
    if (bad++ < 20)
        printf("%s%s %016llx %016llx: %016llx / host %016llx\n", op, fmt ? "d" : "f", a, b, got, want);
}

static void eq(const char *op, u64 a, u64 got, u64 want)
{
    count++;
    if (got != want && bad++ < 20)
        printf("%s %016llx: %016llx / host %016llx\n", op, a, got, want);
}

static void pair_d(u64 a, u64 b)
{
    volatile double x = dof(a), y = dof(b), r;
    volatile float f;
    int c = sf_cmp(a, b, 1);
    r = x + y; same("+", a, b, sf_add(a, b, 1), bitsd(r), 1);
    r = x - y; same("-", a, b, sf_add(a, sf_neg(b, 1), 1), bitsd(r), 1);
    r = x * y; same("*", a, b, sf_mul(a, b, 1), bitsd(r), 1);
    r = x / y; same("/", a, b, sf_div(a, b, 1), bitsd(r), 1);
    eq("cmpd", a, (u64)c, (u64)(x < y ? -1 : x > y ? 1 : x == y ? 0 : 2));
    f = (float)x; same("d->", a, 0, sf_cvt(a, 1, 0), bitsf(f), 0);
    if (x > -9.2e18 && x < 9.2e18)
        eq("d->i64", a, sf_toint(a, 1, 0, 64), (u64)(i64)x);
    if (x > -2147483648.0 && x < 2147483647.0)
        eq("d->i32", a, sf_toint(a, 1, 0, 32), (u64)(i64)(int)x);
    if (x >= 0 && x < 1.8e19)
        eq("d->u64", a, sf_toint(a, 1, 1, 64), (u64)x);
    r = (double)(i64)a; same("i64->", a, 0, sf_fromint(a, 0, 1), bitsd(r), 1);
    r = (double)a; same("u64->", a, 0, sf_fromint(a, 1, 1), bitsd(r), 1);
    f = (float)(i64)a; same("i64->", a, 0, sf_fromint(a, 0, 0), bitsf(f), 0);
    f = (float)a; same("u64->", a, 0, sf_fromint(a, 1, 0), bitsf(f), 0);
}

static void pair_f(u64 a, u64 b)
{
    volatile float x = fof(a), y = fof(b), r;
    volatile double d;
    int c = sf_cmp(a, b, 0);
    r = x + y; same("+", a, b, sf_add(a, b, 0), bitsf(r), 0);
    r = x - y; same("-", a, b, sf_add(a, sf_neg(b, 0), 0), bitsf(r), 0);
    r = x * y; same("*", a, b, sf_mul(a, b, 0), bitsf(r), 0);
    r = x / y; same("/", a, b, sf_div(a, b, 0), bitsf(r), 0);
    eq("cmpf", a, (u64)c, (u64)(x < y ? -1 : x > y ? 1 : x == y ? 0 : 2));
    d = x; same("f->", a, 0, sf_cvt(a, 0, 1), bitsd(d), 1);
    if (x > -9.2e18f && x < 9.2e18f)
        eq("f->i64", a, sf_toint(a, 0, 0, 64), (u64)(i64)x);
}

static u64 seed = 88172645463325252ULL;
static u64 rnd(void)
{
    seed ^= seed << 13;
    seed ^= seed >> 7;
    seed ^= seed << 17;
    return seed;
}

int main(int argc, char **argv)
{
    static const u64 d[] = {
        0, 1, 2, 0x000fffffffffffffULL, 0x0010000000000000ULL, 0x0010000000000001ULL,
        0x3fe0000000000000ULL, 0x3fefffffffffffffULL, 0x3ff0000000000000ULL,
        0x3ff0000000000001ULL, 0x3ff8000000000000ULL, 0x4000000000000000ULL,
        0x4008000000000000ULL, 0x4330000000000000ULL, 0x4340000000000001ULL,
        0x41dfffffffc00000ULL, 0x41efffffffe00000ULL, 0x43e0000000000000ULL,
        0x36a0000000000000ULL, 0x36a0000000000001ULL, 0x380fffffffffffffULL,
        0x47efffffefffffffULL, 0x47effffff0000000ULL, 0x7fefffffffffffffULL,
        0x7ff0000000000000ULL, 0x7ff8000000000000ULL
    };
    static const u64 f[] = {
        0, 1, 2, 0x007fffff, 0x00800000, 0x00800001, 0x3f000000, 0x3f7fffff, 0x3f800000,
        0x3f800001, 0x3fc00000, 0x40000000, 0x40400000, 0x4b000000, 0x4b800001,
        0x4effffff, 0x5f000000, 0x7f7fffff, 0x7f800000, 0x7fc00000
    };
    long n = argc > 1 ? atol(argv[1]) : 1000000, i, j;
    int nd = (int)(sizeof d / sizeof d[0]), nf = (int)(sizeof f / sizeof f[0]);
    for (i = 0; i < 2 * nd; i++)
        for (j = 0; j < 2 * nd; j++)
            pair_d(d[i / 2] | (u64)(i & 1) << 63, d[j / 2] | (u64)(j & 1) << 63);
    for (i = 0; i < 2 * nf; i++)
        for (j = 0; j < 2 * nf; j++)
            pair_f(f[i / 2] | (u64)(i & 1) << 31, f[j / 2] | (u64)(j & 1) << 31);
    for (i = 0; i < n; i++) {
        u64 a = rnd(), b = rnd();
        pair_d(a, b);
        /* 指数の近い組 (桁落ちと丸めの境目) */
        pair_d(a, (a & 0xfff0000000000000ULL) ^ (b & 0x803fffffffffffffULL));
        pair_d(a >> (b & 63), b);
        a = rnd() & 0xffffffffU;
        b = rnd() & 0xffffffffU;
        pair_f(a, b);
        pair_f(a, (a & 0xff800000U) ^ (b & 0x81ffffffU));
    }
    printf("compared %ld, different %ld\n", count, bad);
    return bad != 0;
}
