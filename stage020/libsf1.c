/* libsf1.c --- 浮動小数点の実行時 (docs/stage020-cxx.md 2 章)
 *
 * ncc2 が float / double の演算と変換のために呼ぶ関数である。名前と意味は
 * libgcc の soft-float と同じにする。値の受け渡しは psABI の ilp32 で，
 * float は 32 bit，double は 64 bit の整数と同じレジスタに載る。そこで
 * この単位は浮動小数点の型を使わずに，整数の引数と戻り値で書く。
 *
 * 比較の関数の戻り値は，呼ぶ側が 0 と比べた時に正しい答になる値である。
 * どちらかが NaN なら，順序の比較がすべて偽になる側の値を返す。
 */
typedef long long i64;
typedef unsigned long long u64;
typedef unsigned int u32;

#include "sf1.h"

u64 __adddf3(u64 a, u64 b) { return sf_add(a, b, 1); }
u64 __subdf3(u64 a, u64 b) { return sf_add(a, sf_neg(b, 1), 1); }
u64 __muldf3(u64 a, u64 b) { return sf_mul(a, b, 1); }
u64 __divdf3(u64 a, u64 b) { return sf_div(a, b, 1); }
u32 __addsf3(u32 a, u32 b) { return (u32)sf_add(a, b, 0); }
u32 __subsf3(u32 a, u32 b) { return (u32)sf_add(a, sf_neg(b, 0), 0); }
u32 __mulsf3(u32 a, u32 b) { return (u32)sf_mul(a, b, 0); }
u32 __divsf3(u32 a, u32 b) { return (u32)sf_div(a, b, 0); }

int __eqdf2(u64 a, u64 b) { return sf_cmp(a, b, 1); }
int __nedf2(u64 a, u64 b) { return sf_cmp(a, b, 1); }
int __ltdf2(u64 a, u64 b) { return sf_cmp(a, b, 1); }
int __ledf2(u64 a, u64 b) { return sf_cmp(a, b, 1); }
int __eqsf2(u32 a, u32 b) { return sf_cmp(a, b, 0); }
int __nesf2(u32 a, u32 b) { return sf_cmp(a, b, 0); }
int __ltsf2(u32 a, u32 b) { return sf_cmp(a, b, 0); }
int __lesf2(u32 a, u32 b) { return sf_cmp(a, b, 0); }

static int ge(int r) { return r == 2 ? -2 : r; }

int __gtdf2(u64 a, u64 b) { return ge(sf_cmp(a, b, 1)); }
int __gedf2(u64 a, u64 b) { return ge(sf_cmp(a, b, 1)); }
int __gtsf2(u32 a, u32 b) { return ge(sf_cmp(a, b, 0)); }
int __gesf2(u32 a, u32 b) { return ge(sf_cmp(a, b, 0)); }

u64 __extendsfdf2(u32 a) { return sf_cvt(a, 0, 1); }
u32 __truncdfsf2(u64 a) { return (u32)sf_cvt(a, 1, 0); }

u64 __floatsidf(int v) { return sf_fromint((u64)(i64)v, 0, 1); }
u64 __floatunsidf(u32 v) { return sf_fromint(v, 1, 1); }
u64 __floatdidf(i64 v) { return sf_fromint((u64)v, 0, 1); }
u64 __floatundidf(u64 v) { return sf_fromint(v, 1, 1); }
u32 __floatsisf(int v) { return (u32)sf_fromint((u64)(i64)v, 0, 0); }
u32 __floatunsisf(u32 v) { return (u32)sf_fromint(v, 1, 0); }
u32 __floatdisf(i64 v) { return (u32)sf_fromint((u64)v, 0, 0); }
u32 __floatundisf(u64 v) { return (u32)sf_fromint(v, 1, 0); }

int __fixdfsi(u64 a) { return (int)sf_toint(a, 1, 0, 32); }
u32 __fixunsdfsi(u64 a) { return (u32)sf_toint(a, 1, 1, 32); }
i64 __fixdfdi(u64 a) { return (i64)sf_toint(a, 1, 0, 64); }
u64 __fixunsdfdi(u64 a) { return sf_toint(a, 1, 1, 64); }
int __fixsfsi(u32 a) { return (int)sf_toint(a, 0, 0, 32); }
u32 __fixunssfsi(u32 a) { return (u32)sf_toint(a, 0, 1, 32); }
i64 __fixsfdi(u32 a) { return (i64)sf_toint(a, 0, 0, 64); }
u64 __fixunssfdi(u32 a) { return sf_toint(a, 0, 1, 64); }
