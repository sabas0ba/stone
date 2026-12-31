/* gccrt.c (libc30) を，同じ意味の C の式とホストで突き合わせる
 * (docs/stage020-cxx.md 5 章)。関数の名前は libgcc と重なるので変えて取り込む */
#include <stdio.h>
#define __ashldi3 t_ashl
#define __lshrdi3 t_lshr
#define __ashrdi3 t_ashr
#define __muldi3 t_mul
#define __ucmpdi2 t_ucmp
#define __cmpdi2 t_cmp
#define __clzsi2 t_clz
#define __clzdi2 t_clzd
#define __ctzsi2 t_ctz
#define __ctzdi2 t_ctzd
#define __ffssi2 t_ffs
#define __ffsdi2 t_ffsd
#define __popcountsi2 t_pop
#define __popcountdi2 t_popd
#define __paritysi2 t_par
#define __paritydi2 t_pard
#define __bswapsi2 t_bs
#define __bswapdi2 t_bsd
#include "../../stage020/libc30/src/gccrt.c"

static u64 seed = 88172645463325252ULL;

static u64 next(void)
{
    static const u64 edge[] = { 0, 1, 0x7fffffffULL, 0x80000000ULL, 0xffffffffULL,
        0x100000000ULL, 0x7fffffffffffffffULL, 0x8000000000000000ULL, ~0ULL };
    seed ^= seed << 13;
    seed ^= seed >> 7;
    seed ^= seed << 17;
    if (seed % 8 == 0)
        return edge[(seed >> 8) % 9];
    return seed >> ((seed >> 40) % 64);
}

int main(void)
{
    long i, bad = 0;
    for (i = 0; i < 2000000; i++) {
        u64 a = next(), b = next();
        unsigned x = (unsigned)a;
        int n = (int)(b & 63);
        bad += t_ashl(a, n) != a << n;
        bad += t_lshr(a, n) != a >> n;
        bad += t_ashr((i64)a, n) != (i64)a >> n;
        bad += t_mul(a, b) != a * b;
        bad += t_ucmp(a, b) != (a > b) - (a < b) + 1;
        bad += t_cmp((i64)a, (i64)b) != ((i64)a > (i64)b) - ((i64)a < (i64)b) + 1;
        bad += x && t_clz(x) != __builtin_clz(x);
        bad += a && t_clzd(a) != __builtin_clzll(a);
        bad += x && t_ctz(x) != __builtin_ctz(x);
        bad += a && t_ctzd(a) != __builtin_ctzll(a);
        bad += t_ffs((int)x) != __builtin_ffs((int)x);
        bad += t_ffsd((i64)a) != __builtin_ffsll((i64)a);
        bad += t_pop(x) != __builtin_popcount(x);
        bad += t_popd(a) != __builtin_popcountll(a);
        bad += t_par(x) != __builtin_parity(x);
        bad += t_pard(a) != __builtin_parityll(a);
        bad += t_bs(x) != __builtin_bswap32(x);
        bad += t_bsd(a) != __builtin_bswap64(a);
    }
    printf("gccrt: %ld 組，差 %ld\n", i, bad);
    return bad != 0;
}
