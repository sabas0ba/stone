/* 指示付きの初期化子 (C99 6.7.8) を，ホストの処理系と突き合わせる
 * (tools/diff17.sh)。docs/stage019-linux.md 12 章。
 *
 * Linux の補助プログラム (modpost・gen_init_cpio) が使う形を見る。
 * 配列の `[定数式] =` と構造体の `.メンバ名 =`，その入れ子，指示が前へ戻る
 * 形と最後のメンバを過ぎた後の指示，指示の後の位置から続ける値，要素数を
 * 書かない配列の大きさ，局所の構造体。 */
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

static void ps(const char *s) {
  if (!s) { putc('-'); putc(' '); return; }
  while (*s) putc(*s++);
  putc(' ');
}

enum gt { GT_DIR, GT_PIPE, GT_SOCK, GT_LAST };

struct gtype {
  const char *type;
  unsigned short mode;
};

static struct gtype gtab[] = {
  [GT_SOCK] = { .type = "sock", .mode = 0140000 },
  [GT_DIR] = { .mode = 0040000, .type = "dir" },
  [GT_PIPE] = { .type = "pipe", .mode = 0010000 },
};

struct sc {
  const char *from[4];
  const char *to[4];
  int mismatch;
  char tag;
  int (*fn)(int);
};

static int twice(int x) { return x * 2; }

static const struct sc sctab[] = {
  {
    .from = { "a", "b", 0 },
    .to = { "c", 0 },
    .mismatch = 7,
    .fn = twice,
  },
  {
    .mismatch = 9,
    .tag = 'z',
    .from = { [2] = "f", [0] = "d" },
  },
};

static int arr[8] = { 1, [5] = 6, 7, [2] = 3 };
static int uns[] = { [3] = 4, [1] = 2 };

struct p3 { int a; int b; int c; int d; };
static struct p3 back = { .c = 3, .a = 1, .d = 4 };
static struct p3 cont = { .b = 2, 3, 4 };

int main(void) {
  int i;
  struct p3 l = { .d = 40, .b = 20 };
  struct p3 l2 = { .c = 30, .a = 10, 99 };
  for (i = 0; i < GT_LAST; i++) { ps(gtab[i].type); hx(gtab[i].mode); }
  putc('\n');
  for (i = 0; i < 2; i++) {
    ps(sctab[i].from[0]); ps(sctab[i].from[1]); ps(sctab[i].from[2]);
    ps(sctab[i].to[0]); ps(sctab[i].to[1]);
    hx(sctab[i].mismatch); hx(sctab[i].tag);
    hx(sctab[i].fn ? sctab[i].fn(21) : 0);
  }
  putc('\n');
  for (i = 0; i < 8; i++) hx(arr[i]);
  hx(sizeof(uns));
  for (i = 0; i < 4; i++) hx(uns[i]);
  putc('\n');
  hx(back.a); hx(back.b); hx(back.c); hx(back.d);
  hx(cont.a); hx(cont.b); hx(cont.c); hx(cont.d);
  putc('\n');
  hx(l.a); hx(l.b); hx(l.c); hx(l.d);
  hx(l2.a); hx(l2.b); hx(l2.c); hx(l2.d);
  putc('\n');
  return 0;
}
