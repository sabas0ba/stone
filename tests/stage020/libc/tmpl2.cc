/* テンプレートの試験の 2 (docs/stage020-cxx.md 6 章の G4〜G6)。GCC の vec・
 * hash_table・wide-int が使う形を，小さくして並べる */
#include <inttypes.h>
#include <stdlib.h>
#include <algorithm>
extern "C" int printf (const char *, ...);

/* 変換関数のテンプレートで作る空の値 (vNULL) */
template <typename T> struct vec { T *p; unsigned n; };
struct vnull { template <typename T> operator vec<T> () { return vec<T> (); } };
extern vnull vNULL;
vnull vNULL;
struct uses_vec { vec<int> v; int k; uses_vec () : v (vNULL), k (3) {} };

/* クラスの中と外で分けて書いた static のメンバテンプレート */
struct heap
{
  template <typename T> static void reserve (vec<T> &, unsigned);
  template <typename T> static void release (vec<T> &v) { free (v.p); v.p = 0; v.n = 0; }
};
template <typename T> void heap::reserve (vec<T> &v, unsigned n)
{
  v.p = (T *) realloc (v.p, n * sizeof (T));
  v.n = n;
}

/* クラスと同じ名前のメンバと，クラスを修飾した列挙 */
struct op { enum kind { A = 1, B }; int op; kind k; };
static int use_op () { struct op op; op.op = 7; op.k = op::B; enum op::kind k = op.k; return op.op * 10 + k; }

/* 名前空間の関数テンプレートと構築子を，外で定義する */
namespace wi
{
  template <typename T> struct traits;
  template <typename T> unsigned precision (const T &);
  struct ref { const int *v; unsigned len; ref (const int *, unsigned); };
}
inline ::wi::ref::ref (const int *a, unsigned b) : v (a), len (b) {}
template <typename T> inline unsigned wi::precision (const T &x) { return wi::traits<T>::get (x); }
template <bool S> struct store { int n; };
template <typename S> struct wide : S { unsigned size () const { return sizeof (S) * (S::n + 1); } };
typedef wide<store<false> > wref;
/* 部分特殊化が，元を基底に持つ */
namespace wi
{
  template <typename S> struct traits<wide<S> > : wi::traits<S> { static unsigned get (const wide<S> &x) { return x.size () + traits<S>::extra; } };
  template <bool B> struct traits<store<B> > { static const unsigned extra = 100; };
  template <> struct traits<int> { static unsigned get (int) { return 32; } };
}

/* 多重定義: 派生から基底への変換に，修飾の違いが重なる */
struct base { int b; };
struct derived : base {};
static int which (const base *) { return 1; }
static int which (base *) { return 2; }
static int whichv (const void *) { return 1; }
static int whichv (void *) { return 2; }

/* 関数の名前を ?: に書く */
template <typename T> struct cmpr { static int compare (const void *a, const void *b) { return *(const T *) a - *(const T *) b; } };
template <typename T> void sort_with (T *v, unsigned n, int (*cmp) (const void *, const void *))
{
  qsort (v, n, sizeof (T), cmp == 0 ? cmpr<T>::compare : cmp);
}
static int rev (const void *a, const void *b) { return *(const int *) b - *(const int *) a; }

/* 型の性質を返す組込み */
struct has_d { ~has_d () {} };

/* hash_table の形: 記述子のクラスの型と static の関数を使う */
template <typename T> struct ptr_hash
{
  typedef T *value_type;
  static unsigned hash (T *p) { return (unsigned) *p; }
  static bool equal (T *a, T *b) { return *a == *b; }
};
template <typename D, template <typename> class A> struct table
{
  typedef typename D::value_type value_type;
  value_type e[8];
  int n;
  table () : n (0) { for (int i = 0; i < 8; i++) e[i] = value_type (); }
  bool add (value_type v);
  template <typename F, int (*CB) (value_type *, F)> int walk (F arg)
  {
    int s = 0;
    for (int i = 0; i < 8; i++) if (e[i]) s += CB (&e[i], arg);
    return s;
  }
};
template <typename T> struct xalloc {};
template <typename D, template <typename> class A> bool table<D, A>::add (value_type v)
{
  unsigned i = D::hash (v) % 8;
  for (; e[i]; i = (i + 1) % 8) if (D::equal (e[i], v)) return false;
  e[i] = v; n++;
  return true;
}
int scaled (int **p, int k) { return **p * k; }

struct by_mod { bool operator() (int a, int b) const { return a % 10 < b % 10; } };

int
main ()
{
  uses_vec u;
  heap::reserve (u.v, 5);
  u.v.p[4] = 9;
  printf ("vec %u %d %d\n", u.v.n, u.v.p[4], u.k);
  heap::release (u.v);
  u.v = vNULL;
  printf ("vec %u op %d\n", u.v.n, use_op ());
  wref w;
  w.n = 3;
  int x[3] = { 3, 1, 2 };
  printf ("wi %u %u %u\n", wi::precision (w), wi::precision (5), wi::ref (x, 3).len);
  derived d;
  const derived cd = derived ();
  printf ("which %d %d %d %d\n", which (&d), which (&cd), whichv (&d), whichv (&cd));
  sort_with (x, 3, 0);
  printf ("sort %d %d %d", x[0], x[1], x[2]);
  sort_with (x, 3, rev);
  printf (" / %d %d %d\n", x[0], x[1], x[2]);
  printf ("triv %d %d %d\n", (int) __has_trivial_destructor (int),
          (int) __has_trivial_destructor (has_d), (int) __has_trivial_destructor (base));
  int a = 5, b = 13, c = 5;
  table<ptr_hash<int>, xalloc> t;
  int ra = t.add (&a), rb = t.add (&b), rc = t.add (&c);
  printf ("table %d %d %d", ra, rb, rc);
  printf (" %d %d\n", t.n, t.walk<int, scaled> (2));
  int s[8] = { 31, 12, 53, 14, 25, 6, 97, 8 };
  std::sort (s, s + 8, by_mod ());
  for (int i = 0; i < 8; i++) printf ("%d ", s[i]);
  std::sort (s, s + 8);
  for (int i = 0; i < 8; i++) printf ("%d%c", s[i], i == 7 ? '\n' : ' ');
  printf ("%" PRIu64 " %" PRIx64 " %" PRId32 " %5.1f%%\n", (uint64_t) 1 << 40, (uint64_t) 255 << 32,
          (int32_t) -5, 12.34);
  return 0;
}
