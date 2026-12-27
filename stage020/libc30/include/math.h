/* math.h --- 数学関数 (第 4 部の実測ぶんだけ)
 *
 * exp と log は GCC の生成器 genautomata が使う (第 30 世代。
 * docs/stage020-cxx.md 2 章)。誤差は 1 ulp 程度で，正しい丸めは保証しない。
 */
#ifndef _MATH_H
#define _MATH_H

#ifdef __cplusplus
extern "C" {
#endif

double ldexp(double d, int n);
double fabs(double d);
double exp(double x);
double log(double x);
#define HUGE_VAL (1e308 * 10.0)

/* ---- 第 26 世代 (docs/stage017-gcc.md 8.15) ---- */
/* x = m * 2^e, 0.5 <= |m| < 1 に分ける (C89 7.5.4.2)。0 / 無限大 / NaN は e = 0 */
double frexp(double x, int *e);

#ifdef __cplusplus
}
#endif

#endif
