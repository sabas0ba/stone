/* cc1 の単位に現れる C++ の形の試験 (docs/stage020-cxx.md 6 章)。どれも GCC
 * 7.5.0 のソースにある書き方を小さくしたものである */
#include <stdlib.h>
#include <list>
#include <vector>
extern "C" int printf (const char *, ...);

/* 初期化子のある extern const。宣言が先に無くても外部の結合の定義である */
extern const unsigned lang_mask = 5 | 8;

/* 仮引数の前の属性 */
#define UNUSED __attribute__ ((__unused__))
extern int hook (void *, void *, int);
int hook (UNUSED void *a, void *b, UNUSED int c) { return b != 0; }

/* gnu_inline の本体の後の，外部の定義 */
extern int twice (int);
extern inline __attribute__ ((__gnu_inline__)) int twice (int x) { return x * 2; }
int twice (int x) { return x + x; }

/* 名前空間と同じ名前の変数 */
namespace wi { static int neg (int x) { return -x; } }

/* 引数依存の探索だけで見つかる関数。同じ名前が別の名前空間にもある */
namespace other { struct o {}; static int add_expr (int, o &) { return 1; } }
namespace hashing { struct h { int v; }; static int add_expr (int x, h &s) { return s.v += x; } }

/* 区間の中で宣言した関数は，ほかの多重定義を隠す */
struct node { int x; };
static int mark (int) { return 1; }
static int mark (void *) { return 2; }
template <typename T> int mark (T *&) { return 3; }
template <typename T> int walk (T &t) { extern int mark (T &); return mark (t); }
int mark (node *&n) { return 10 + n->x; }

/* 値の仮引数の型だけが違うメンバテンプレート */
template <typename K, typename V> struct map
{
  K k; V v;
  template <typename A, int (*f) (const K &, const V &, A)> int each (A a) { return f (k, v, a); }
  template <typename A, int (*f) (const K &, V *, A)> int each (A a) { return f (k, &v, a) + 100; }
};
int byref (const int &k, const long &v, void *) { return k + (int) v; }
int byptr (const int &k, long *v, void *) { return *v = k * 2, k; }

/* 変換関数が 2 つあるクラスと列挙の比較 */
enum code { PLUS, MINUS = 7 };
enum fn { SQRT, SIN = 3 };
struct helper
{
  int rep;
  operator code () const { return (code) rep; }
  operator fn () const { return (fn) -rep; }
};

/* 変換関数で要素の型になる値を並べた配列，?: の片方の変換 */
template <typename T> struct vec { T *p; unsigned n; };
struct vnull { template <typename T> operator vec<T> () { return vec<T> (); } };
vnull vNULL;

/* 代入演算子のテンプレートと，基底の暗黙の代入の名指し */
struct prec { int v, p; };
struct storage
{
  int v, writes;
  storage () : v (0), writes (0) {}
  template <typename T> explicit storage (const T &x) : v (x.v), writes (0) {}
};
struct trailing
{
  int *cell;
  trailing (int *c) : cell (c) {}
  template <typename T> trailing &operator= (const T &x) { *cell = x.v; return *this; }
};
template <typename S> struct wide : public S
{
  wide () {}
  template <typename T> wide (const T &x) : S (x) {}
  template <typename T> wide &operator= (const T &x) { S::operator= (x); return *this; }
};
struct cells { int d[3]; wide<trailing> operator[] (unsigned i) { return trailing (&d[i]); } };

/* 実引数の多い構築子の初期化 */
struct pass
{
  int s;
  pass (int a, int b, int c, int d, int e, int f, int g, int h, int i, int j, int k)
    : s (a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6 + g * 7 + h * 8 + i * 9 + j * 10 + k * 11) {}
};
struct subpass : public pass { subpass () : pass (1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2) {} };

struct sreal
{
  int m;
  sreal (int x) : m (x) {}
  sreal operator+ (const sreal &o) const { return sreal (m + o.m); }
};
inline sreal &operator+= (sreal &a, const sreal &b) { return a = a + b; }

struct seg { int a, b; seg (int x, int y) : a (x), b (y) {} };
struct segpair { seg x, y; segpair (const seg &p, const seg &q) : x (p), y (q) {} };
struct printer { int n; printer () : n (4) {} };

/* メンバ関数の中の extern 宣言は，囲む名前空間の関数を指す */
template <typename T> struct marker { static int go (T &x) { extern int tag (T &); return tag (x); } };
int tag (int &x) { return x + 7; }

/* 実引数の決まったクラスのメンバテンプレートの，クラスの外の定義 */
template <typename T> struct traits;
template <> struct traits<int> { template <typename A, typename B> static int both (const A &, const B &); };
template <typename A, typename B> int traits<int>::both (const A &a, const B &b) { return a * 10 + (int) b; }

static int inc (int x) { return x + 1; }
static int dec (int x) { return x - 1; }
static int apply (int (*f) (int), int x) { return f (x); }

static int labels (int op)
{
  switch (op)
    {
    case 0:
      int n;
      n = 5;
      return n;
    case 2: case 3:
      static const char *const names[] = { "a", "bc" };
      return names[1][op - 2];
    default:
      enum code c = MINUS;
      return c;
    }
}

int main ()
{
  printf ("extern %u %d %d %d\n", lang_mask, hook (0, &main ? (void *) "" : 0, 1), twice (4), 0);
  {
    int wi = 3;
    printf ("scope %d\n", wi::neg (wi));
    hashing::h s = { 2 };
    int r = add_expr (5, s);
    printf ("adl %d %d\n", r, s.v);
  }
  {
    node a = { 4 }, *p = &a;
    printf ("block %d\n", walk (p));
  }
  {
    map<int, long> m = { 3, 9 };
    int x = m.each<void *, byref> (0), y = m.each<void *, byptr> (0);
    printf ("each %d %d %ld\n", x, y, m.v);
  }
  {
    helper h = { 7 }, g = { -3 };
    printf ("conv %d %d %d %d\n", h == MINUS, h == PLUS, g == SIN, MINUS == h);
  }
  {
    int one = 1;
    vec<int> full = { &one, 1 };
    vec<int> v[3] = { vNULL, full, vNULL };
    vec<int> c = one ? full : vNULL, d = !one ? full : vNULL;
    printf ("vnull %u %u %u %u %u\n", v[0].n, v[1].n, v[2].n, c.n, d.n);
  }
  {
    cells c = { { 1, 2, 3 } };
    prec p = { 42, 8 };
    c[1] = p;
    wide<storage> w, z (p);
    w = z;
    wide<storage> y;
    y = p.v ? z : w;
    printf ("assign %d %d %d %d %d\n", c.d[0], c.d[1], c.d[2], w.v, y.v);
  }
  {
    subpass s;
    sreal a (3), b (4);
    (a += b) += sreal (10);
    segpair sp (seg (1, a.m), seg (3, 4));
    printer (pp);
    printf ("ctor %d %d %d %d %d\n", s.s, a.m, sp.x.b, sp.y.a, pp.n);
  }
  {
    int up = 0, x = 1, y = 2;
    int (*f) (int) = up ? inc : dec;
    (up ? x : y) = 9;
    ++(x = 5);
    printf ("cond %d %d %d %d\n", f (5), apply (!up ? inc : dec, 5), x, y);
  }
  {
    int x = 5;
    printf ("member %d %d\n", marker<int>::go (x), traits<int>::both (4, 2L));
  }
  printf ("label %d %d %d\n", labels (0), labels (1), labels (3));
  if (not (lang_mask bitand 2) and (lang_mask not_eq 1 or false))
    printf ("alt %u\n", compl 0u xor 0xf0u);
  {
    std::list<int> l;
    std::vector<int> v;
    l.push_back (3);
    l.push_back (4);
    v.push_back (l.front ());
    printf ("std %d %d\n", v[0], l.back ());
  }
  return 0;
}
