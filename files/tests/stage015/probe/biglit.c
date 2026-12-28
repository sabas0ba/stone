/* 64 bit に近い整数リテラルを，ホストの処理系と突き合わせる (tools/diff17.sh)。
 * docs/stage019-linux.md 12.3。
 *
 * stdint.h の UINT64_MAX は 10 進の 20 桁 (18446744073709551615ULL) で書く。 */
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
  hx(18446744073709551615ULL);
  hx(18446744073709551614ULL);
  hx(18446744073709551610ULL);
  hx(12345678901234567890ULL);
  hx(10000000000000000000ULL);
  hx(9223372036854775808ULL);
  hx(9223372036854775807LL);
  hx(1844674407370955161ULL);
  hx(1844674407370955169ULL);
  hx(0xffffffffffffffffULL);
  hx(0x00000000000000000000001ULL);
  hx(01777777777777777777777ULL);
  hx(18446744073709551615ULL >> 40);
  return 0;
}
