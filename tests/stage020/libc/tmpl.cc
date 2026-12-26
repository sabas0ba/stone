/* テンプレートの試験 (docs/stage020-cxx.md 3.3 章)。
 * 選ばれたものが自分の名前を出すので，出力がホストの g++ と同じなら，照合・
 * 特殊化・多重定義の選び方が同じである。 */
extern "C" int printf (const char *, ...);

/* クラステンプレート: 既定の実引数，クラスの外の定義，static メンバ */
template <typename T, int N = 4>
struct arr
{
  T v[N];
  static int made;
  typedef T value_type;
  enum { size = N };
  arr ();
  T &operator[] (int i) { return v[i]; }
  const T &operator[] (int i) const { return v[i]; }
  T sum () const;
  template <typename U> U as (int i) const;
  struct iter
  {
    T *p;
    iter (T *q) : p (q) {}
    bool operator!= (const iter &o) const { return p != o.p; }
    iter &operator++ () { ++p; return *this; }
    T &operator* () const { return *p; }
  };
  iter begin () { return iter (v); }
  iter end () { return iter (v + N); }
};

template <typename T, int N> int arr<T, N>::made;

template <typename T, int N>
arr<T, N>::arr ()
{
  for (int i = 0; i < N; i++)
    v[i] = T (i);
  made++;
}

template <typename U, int M>
U arr<U, M>::sum () const
{
  U s = U ();
  for (int i = 0; i < M; i++)
    s += v[i];
  return s;
}

template <typename T, int N>
template <typename U>
U arr<T, N>::as (int i) const
{
  return (U) v[i];
}

/* 関数テンプレートの照合 */
template <typename T> const char *kind (const T &) { return "T"; }
template <typename T> const char *kind (T *) { return "T*"; }
template <typename T> const char *kind (const T *) { return "const T*"; }
template <typename T, int N> const char *kind (const arr<T, N> &) { return "arr<T,N>"; }
template <typename T> const char *kind (const arr<T, 3> &) { return "arr<T,3>"; }
const char *kind (int) { return "int"; }

template <typename T, int N> int count (T (&)[N]) { return N; }
template <typename T> T max2 (T a, T b) { return a < b ? b : a; }
template <typename R, typename A> R apply (R (*f) (A), A a) { return f (a); }
int twice (int x) { return 2 * x; }

/* 部分特殊化と明示的な特殊化 */
template <typename T> struct traits { static const char *name () { return "general"; } enum { ptr = 0 }; };
template <typename T> struct traits<T *> { static const char *name () { return "pointer"; } enum { ptr = 1 }; };
template <typename T> struct traits<const T> { static const char *name () { return "const"; } enum { ptr = 0 }; };
template <> struct traits<char> { static const char *name () { return "char"; } enum { ptr = 0 }; };
template <typename A, typename B> struct same { enum { value = 0 }; };
template <typename A> struct same<A, A> { enum { value = 1 }; };
template <typename T> const char *spec (T) { return "spec"; }
template <> const char *spec<long> (long) { return "spec<long>"; }
template <> const char *spec (short) { return "spec<short>"; }

/* 再帰 */
template <int N> struct fact { static const int value = N * fact<N - 1>::value; };
template <> struct fact<0> { static const int value = 1; };

/* テンプレートの仮引数 */
template <typename T> struct box { T v; box (T x) : v (x) {} T get () const { return v; } };
template <template <typename> class C, typename T> struct holder
{
  C<T> c;
  holder (T x) : c (x) {}
  T get () const { return c.get () + 1; }
};

/* 基底のテンプレートと変換の関数 */
template <typename D> struct crtp { int call () { return static_cast<D *> (this)->impl () * 10; } };
struct user : crtp<user> { int impl () { return 7; } };
template <typename T> struct derived : box<T> { derived (T x) : box<T> (x) {} T twice () { return this->v * 2; } };

/* 構築子のテンプレートと既定の実引数 */
struct any
{
  int n;
  template <typename T> any (const T &t, int k = sizeof (T)) : n ((int) t + k) {}
};

/* 置換えの失敗 */
template <bool, typename T = void> struct enable_if {};
template <typename T> struct enable_if<true, T> { typedef T type; };
template <typename T> typename enable_if<sizeof (T) == 1, int>::type pick (T) { return 1; }
template <typename T> typename enable_if<sizeof (T) == 4, int>::type pick (T) { return 4; }

/* 2 段階の探索: 定義より後の同名の関数は，引数依存でなければ見えない */
static int later (long) { return 1; }
template <typename T> int call_later (T t) { return later (t); }
static int later (int) { return 2; }

namespace ns
{
  struct s { int x; };
  template <typename T> int adl (const T &) { return 1; }
  int adl (const s &a) { return a.x; }
  template <typename T> struct inner { T t; };
}
template <typename T> int use_adl (const T &t) { return adl (t); }

/* friend と値の実引数の関数 */
template <typename T> struct num
{
  T v;
  num (T x) : v (x) {}
  friend num operator+ (const num &a, const num &b) { return num (a.v + b.v); }
};
template <int (*F) (int)> int via (int x) { return F (x); }

/* 仮想関数を持つクラステンプレート */
template <typename T> struct vbase { virtual ~vbase () {} virtual int f () { return (int) sizeof (T); } };
template <typename T> struct vder : vbase<T> { int f () { return 100 + vbase<T>::f (); } };

int
main ()
{
  arr<int> a;
  arr<char, 3> b;
  const arr<int> &ca = a;
  a[1] = 40;
  printf ("arr %d %d %d %d %d\n", a.sum (), b.sum (), ca[1], arr<int>::made, arr<char, 3>::made);
  printf ("as %d %d\n", (int) a.as<char> (1), (int) a.as<long> (2));
  printf ("size %d %d\n", arr<int>::size, (int) sizeof (arr<char, 3>::value_type));
  int t = 0;
  for (arr<int>::iter i = a.begin (); i != a.end (); ++i)
    t = t * 3 + *i;
  printf ("iter %d\n", t);

  int x = 5, xs[7];
  const char *p = "";
  printf ("kind %s %s %s %s %s %s\n", kind (x), kind (&x), kind (p), kind (a), kind (b), kind ('c'));
  printf ("count %d max %d %d apply %d\n", count (xs), max2 (3, 9), max2<int> ('a', 5),
          apply (twice, 21));
  printf ("traits %s %s %s %s\n", traits<int>::name (), traits<int *>::name (),
          traits<const int>::name (), traits<char>::name ());
  printf ("same %d %d spec %s %s %s\n", same<int, int>::value, same<int, char>::value,
          spec (1), spec (1L), spec ((short) 1));
  printf ("fact %d\n", fact<6>::value);
  printf ("holder %d crtp %d derived %d\n", holder<box, int> (4).get (), user ().call (),
          derived<int> (8).twice ());
  any y = 'a', z (100, 1);
  printf ("any %d %d\n", y.n, z.n);
  printf ("pick %d %d\n", pick ('a'), pick (1));
  printf ("later %d %d\n", call_later (1), later (1));
  ns::s s;
  s.x = 33;
  ns::inner<int> in;
  printf ("adl %d %d\n", use_adl (s), use_adl (in));
  printf ("num %d via %d\n", (num<int> (3) + num<int> (4)).v, via<twice> (6));
  vbase<char> *v = new vder<char>;
  printf ("virt %d\n", v->f ());
  delete v;
  return 0;
}
