/* gccrt.c --- GCC が呼ぶ整数の補助関数 (第 30 世代。docs/stage020-cxx.md 2 章)
 *
 * RV32IMA 向けの GCC は，64 bit のシフト・乗算・比較と，立っている桁を数える
 * 組込みを関数の呼出しにすることがある。名前と意味は libgcc と同じ。ncc2 は
 * これらをその場に展開するので呼ばない。
 *
 * この単位も GCC で訳すので，自分自身の呼出しに直される書き方 (64 bit の変数の
 * シフトや乗算) を使わない。32 bit の語に分けて計算する。
 */
typedef unsigned long long u64;
typedef long long i64;

union words {
  u64 v;
  struct { unsigned lo, hi; } w;
};

u64 __ashldi3(u64 a, int n)
{
  union words u;
  u.v = a;
  if (n >= 32) {
    u.w.hi = u.w.lo << (n - 32);
    u.w.lo = 0;
  } else if (n > 0) {
    u.w.hi = (u.w.hi << n) | (u.w.lo >> (32 - n));
    u.w.lo <<= n;
  }
  return u.v;
}

u64 __lshrdi3(u64 a, int n)
{
  union words u;
  u.v = a;
  if (n >= 32) {
    u.w.lo = u.w.hi >> (n - 32);
    u.w.hi = 0;
  } else if (n > 0) {
    u.w.lo = (u.w.lo >> n) | (u.w.hi << (32 - n));
    u.w.hi >>= n;
  }
  return u.v;
}

i64 __ashrdi3(i64 a, int n)
{
  union words u;
  u.v = (u64)a;
  if (n >= 32) {
    u.w.lo = (unsigned)((int)u.w.hi >> (n - 32));
    u.w.hi = (unsigned)((int)u.w.hi >> 31);
  } else if (n > 0) {
    u.w.lo = (u.w.lo >> n) | (u.w.hi << (32 - n));
    u.w.hi = (unsigned)((int)u.w.hi >> n);
  }
  return (i64)u.v;
}

u64 __muldi3(u64 a, u64 b)
{
  union words x, y, r;
  unsigned al, ah, bl, bh, m, t;
  x.v = a;
  y.v = b;
  al = x.w.lo & 0xffff;
  ah = x.w.lo >> 16;
  bl = y.w.lo & 0xffff;
  bh = y.w.lo >> 16;
  t = al * bl;
  m = ah * bl + (t >> 16);              /* 桁上がりしない */
  r.w.lo = t & 0xffff;
  t = al * bh + (m & 0xffff);
  r.w.lo |= t << 16;
  r.w.hi = ah * bh + (m >> 16) + (t >> 16) + x.w.lo * y.w.hi + x.w.hi * y.w.lo;
  return r.v;
}

/* a < b なら 0，等しければ 1，a > b なら 2 */
int __ucmpdi2(u64 a, u64 b)
{
  union words x, y;
  x.v = a;
  y.v = b;
  if (x.w.hi != y.w.hi)
    return x.w.hi < y.w.hi ? 0 : 2;
  return x.w.lo < y.w.lo ? 0 : x.w.lo > y.w.lo ? 2 : 1;
}

int __cmpdi2(i64 a, i64 b)
{
  union words x, y;
  x.v = (u64)a;
  y.v = (u64)b;
  if (x.w.hi != y.w.hi)
    return (int)x.w.hi < (int)y.w.hi ? 0 : 2;
  return x.w.lo < y.w.lo ? 0 : x.w.lo > y.w.lo ? 2 : 1;
}

/* 上から続く 0 の桁の数。a が 0 の時の値は決めない */
int __clzsi2(unsigned a)
{
  int n = 0;
  if (!(a & 0xffff0000)) { n += 16; a <<= 16; }
  if (!(a & 0xff000000)) { n += 8; a <<= 8; }
  if (!(a & 0xf0000000)) { n += 4; a <<= 4; }
  if (!(a & 0xc0000000)) { n += 2; a <<= 2; }
  return a & 0x80000000 ? n : n + 1;
}

int __clzdi2(u64 a)
{
  union words u;
  u.v = a;
  return u.w.hi ? __clzsi2(u.w.hi) : 32 + __clzsi2(u.w.lo);
}

/* 下から続く 0 の桁の数 */
int __ctzsi2(unsigned a)
{
  return 31 - __clzsi2(a & (0 - a));
}

int __ctzdi2(u64 a)
{
  union words u;
  u.v = a;
  return u.w.lo ? __ctzsi2(u.w.lo) : 32 + __ctzsi2(u.w.hi);
}

int __ffssi2(int a)
{
  return a ? __ctzsi2((unsigned)a) + 1 : 0;
}

int __ffsdi2(i64 a)
{
  return a ? __ctzdi2((u64)a) + 1 : 0;
}

int __popcountsi2(unsigned a)
{
  a -= (a >> 1) & 0x55555555;
  a = (a & 0x33333333) + ((a >> 2) & 0x33333333);
  a = (a + (a >> 4)) & 0x0f0f0f0f;
  return (int)((a * 0x01010101) >> 24);
}

int __popcountdi2(u64 a)
{
  union words u;
  u.v = a;
  return __popcountsi2(u.w.lo) + __popcountsi2(u.w.hi);
}

int __paritysi2(unsigned a)
{
  return __popcountsi2(a) & 1;
}

int __paritydi2(u64 a)
{
  return __popcountdi2(a) & 1;
}

unsigned __bswapsi2(unsigned a)
{
  return a << 24 | (a & 0xff00) << 8 | ((a >> 8) & 0xff00) | a >> 24;
}

u64 __bswapdi2(u64 a)
{
  union words u, r;
  u.v = a;
  r.w.lo = __bswapsi2(u.w.hi);
  r.w.hi = __bswapsi2(u.w.lo);
  return r.v;
}
