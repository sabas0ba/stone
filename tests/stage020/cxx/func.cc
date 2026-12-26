// ncc2 の C++ の試験 (G1): クラスを使わない C++。多重定義・既定の実引数・
// 参照・名前空間・結合・宣言の置き場所・列挙と bool の型 (docs/stage020-cxx.md 6 章)
extern "C" int printf (const char *, ...);

static int f (int) { return 1; }
static int f (unsigned) { return 2; }
static int f (long) { return 3; }
static int f (char) { return 4; }
static int f (double) { return 5; }
static int f (const char *) { return 6; }
static int f (void *) { return 7; }
static int f (bool) { return 8; }
static int f (int, int) { return 9; }

enum color { red, green = 5, blue };
enum { anon_a = 3 };
static int e (int) { return 1; }
static int e (color) { return 2; }

static int g (int a, int b = 10, const char *s = "dflt") { return a * 100 + b + s[0]; }

static void inc (int &r, int by = 1) { r += by; }
static int cref (const int &r) { return r * 2; }
static int cref2 (const double &r) { return (int) (r * 4); }
static int &pick (int *a, int i) { return a[i]; }
static int kind (int &) { return 1; }
static int kind (const int &) { return 2; }

namespace outer
{
  int v = 1;
  int fn (int x) { return x + v; }
  namespace inner
  {
    int v = 2;
    int fn (int x) { return x * v + outer::v; }
    int both () { return fn (3) + outer::fn (3); }
  }
  namespace { int hidden = 40; }
  int get () { return hidden; }
}
namespace outer { int later () { return fn (100); } }
namespace al = outer::inner;
using outer::fn;
int v = 7;

namespace pal { struct point { int x, y; }; typedef point pt; enum side { L, R }; }
using namespace pal;

extern "C" { int c_linkage (int a) { return a + 1; } }
extern "C" int c_linkage (int);
inline int twice (int a) { return a * 2; }
const int limit = 12;
extern const int shared;
const int shared = 13;
static int arr[limit];

static int apply (int (*p) (int), int x) { return p (x); }

static int
flow (int n)
{
  int r = 0;
  for (int i = 0, j = n; i < j; ++i, --j)
    r += i * j;
  if (int k = n - 3)
    r += k * 1000;
  else
    r -= k + 1;
  while (int m = n--)
    {
      if (m == 2)
	break;
      r += m;
    }
  int late = r;
  { int r = 5; late += r; }
  switch (late & 1) { case 0: { int z = 1; late += z; } break; default: late += 2; }
  return late;
}

int
main ()
{
  char c = 'a';
  short sh = 1;
  float fl = 1;
  int i = 5, j = 6;
  int &r = i;
  const int ci = 3;
  color col = blue;
  point p = { 1, 2 };
  pt q = p;
  printf ("%d%d%d%d%d%d%d%d%d\n", f (1), f (1u), f (1L), f ('a'), f (1.5), f ("s"), f (&i), f (true), f (1, 2));
  printf ("%d%d%d%d%d%d\n", f (c), f (sh), f (fl), f (i == 5), f (!i), f (c + c));
  printf ("%d%d%d%d\n", e (red), e (anon_a), e (col), e (col + 1));
  printf ("%d %d %d\n", g (1), g (1, 2), g (1, 2, "z"));
  inc (i);
  inc (r, 10);
  inc (i > 3 ? j : i, 100);
  printf ("%d %d %d\n", i, j, r);
  pick (arr, 3) = 42;
  inc (pick (arr, 3));
  printf ("%d %d %d %d\n", arr[3], cref (5), cref (i), cref2 (3));
  printf ("%d %d %d\n", kind (i), kind (ci), kind (7));
  printf ("%d %d %d %d\n", outer::inner::both (), outer::get (), outer::later (), al::fn (1));
  printf ("%d %d %d\n", fn (1), v, ::v + outer::v);
  p.x = 9;
  printf ("%d %d %d %d\n", p.x, q.x, q.y, R);
  printf ("%d %d %d %d %d\n", c_linkage (1), twice (4), (int) (sizeof arr / sizeof arr[0]), shared, limit);
  printf ("%d %d\n", apply (twice, 5), apply (&outer::fn, 5));
  printf ("%d %d %d\n", flow (3), flow (6), flow (0));
  printf ("%d %d %d %d\n", (int) sizeof ('a'), (int) sizeof (true), (int) sizeof (i == 1), int (3.9) + unsigned (2));
  printf ("%d %d %d\n", static_cast<int> (2.5), *const_cast<int *> (&ci), reinterpret_cast<const char *> ("xyz")[1]);
  printf ("%d %d\n", true + true, bool (0.5));
}
