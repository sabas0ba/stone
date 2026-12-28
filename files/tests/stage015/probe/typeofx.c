/* typeof (GCC の拡張) を，ホストの処理系と突き合わせる (tools/diff17.sh)。
 * docs/stage019-linux.md 12 章。
 *
 * Linux の file2alias は `typeof(((struct usb_device_id *)0)->idVendor)` の
 * 形で表の欄の型を取り，配列の欄では `typeof(...) *p` (配列へのポインタ) を
 * 作る。式は評価しない (sizeof と同じ)。 */
int putc(int c);

static void hx(unsigned v) {
  int i;
  int d;
  for (i = 7; i >= 0; i--) {
    d = (v >> (i * 4)) & 15;
    putc(d < 10 ? '0' + d : 'a' + d - 10);
  }
  putc(' ');
}

struct dev {
  unsigned short vendor;
  unsigned char cls;
  char name[6];
  int flags;
};

static struct dev tab = { 0x1234, 0xab, "abcde", -2 };
static int cnt;

static int bump(void) { cnt++; return cnt; }

int main(void) {
  char *m = (char *) &tab;
  typeof(((struct dev *)0)->vendor) vendor = *(typeof(vendor) *)(m + 0);
  typeof(((struct dev *)0)->cls) cls = *(typeof(cls) *)(m + 2);
  typeof(((struct dev *)0)->name) *name = (void *)(m + 3);
  __typeof__(tab.flags) flags = tab.flags;
  typeof(unsigned short) us = 65535;
  typeof(bump()) n;
  hx(vendor); hx(cls); hx(sizeof(vendor)); hx(sizeof(cls));
  hx(sizeof(*name)); hx((*name)[0]); hx((*name)[4]);
  hx(flags < 0); hx(sizeof(us)); hx(us + 1);
  n = 5;
  hx(n); hx(cnt);               /* typeof の式は評価しない */
  putc('\n');
  return 0;
}
