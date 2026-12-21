/* 符号なしの & | ^ の結果の型を，ホストの処理系と突き合わせる (tools/diff17.sh)。
 * docs/stage019-linux.md 12.3。
 *
 * 通常の算術変換により，unsigned int を含む & | ^ の結果は unsigned int
 * である (C89 6.3.10〜6.3.12)。右シフト・除算・剰余・大小比較・64 bit と
 * 浮動小数点への変換がその符号を見る。 */
int putc(int c);

static void hx(unsigned long long v) {
  int i;
  int d;
  for (i = 15; i >= 0; i--) {
    d = (int)((v >> (i * 4)) & 15);
    putc(d < 10 ? '0' + d : 'a' + d - 10);
  }
  putc('\n');
}

int main(void) {
  unsigned int b;
  unsigned int m;
  unsigned int z;
  int k;
  int neg;
  double dv;
  b = 0xefcdab89u;
  m = 0xffffffffu;
  z = 0;
  k = 3;
  neg = -16;
  hx((b & m) >> 2);
  hx((b & 0xffffffffu) >> 28);
  hx((b | z) >> 1);
  hx((b ^ z) >> k);
  hx((b & m) / 3);
  hx((b | z) % 10);
  hx((b ^ 1u) / 7u);
  hx((b & m) > 1);
  hx((b | z) < 0x7fffffff);
  hx((unsigned long long)(b & m));
  hx((unsigned long long)(b | z) >> 4);
  hx((long long)(b ^ z));
  dv = (double)(b & m);
  hx((unsigned long long)dv);
  /* int と unsigned int の混ぜ合わせ (int は unsigned int へ) */
  hx((neg & m) >> 4);
  hx((m & neg) >> 4);
  hx((neg | 0u) >> 28);
  /* int 同士は符号つきのまま */
  hx((unsigned long long)(long long)((neg & -1) >> 2));
  hx((unsigned long long)(long long)((neg | 0) / 4));
  return 0;
}
