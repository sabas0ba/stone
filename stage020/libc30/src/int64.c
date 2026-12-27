/* int64.c --- 64 bit の除算と剰余 (第 30 世代。docs/stage020-cxx.md 2 章)
 *
 * ncc2 が呼ぶ。名前と意味は libgcc と同じ。乗算・シフト・比較は ncc2 が
 * その場に展開するので要らない。除数が 0 の時の値は決めない。
 */
typedef unsigned long long u64;
typedef long long i64;

/* 商を返し，余りを *rem に置く。両方が 32 bit に収まれば機械の命令 1 つで，
 * 除数だけが 16 bit に収まれば 16 bit ずつの筆算で済ませる */
static u64 udivmod(u64 n, u64 d, u64 *rem)
{
  u64 q = 0, r = 0;
  int i;
  if ((n >> 32) == 0 && (d >> 32) == 0) {
    *rem = (unsigned)n % (unsigned)d;
    return (unsigned)n / (unsigned)d;
  }
  if (d < 0x10000) {
    unsigned dd = (unsigned)d, rr = 0, t;
    for (i = 48; i >= 0; i -= 16) {
      t = (rr << 16) | ((unsigned)(n >> i) & 0xffff);
      q = (q << 16) | (t / dd);
      rr = t % dd;
    }
    *rem = rr;
    return q;
  }
  for (i = 63; i >= 0; i--) {
    int top = (int)(r >> 63);
    r = (r << 1) | ((n >> i) & 1);
    if (top || r >= d) {
      r -= d;
      q |= (u64)1 << i;
    }
  }
  *rem = r;
  return q;
}

u64 __udivdi3(u64 n, u64 d)
{
  u64 r;
  return udivmod(n, d, &r);
}

u64 __umoddi3(u64 n, u64 d)
{
  u64 r;
  udivmod(n, d, &r);
  return r;
}

i64 __divdi3(i64 n, i64 d)
{
  u64 r, q = udivmod(n < 0 ? 0 - (u64)n : (u64)n, d < 0 ? 0 - (u64)d : (u64)d, &r);
  return (i64)((n < 0) != (d < 0) ? 0 - q : q);
}

i64 __moddi3(i64 n, i64 d)
{
  u64 r;
  udivmod(n < 0 ? 0 - (u64)n : (u64)n, d < 0 ? 0 - (u64)d : (u64)d, &r);
  return (i64)(n < 0 ? 0 - r : r);
}
