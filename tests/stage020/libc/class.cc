// class.cc --- クラス: 構築・解体の順・演算子・仮想関数 (G2)
extern "C" int printf (const char *, ...);
typedef __typeof__ (sizeof 0) size_t;
inline void *operator new (size_t, void *p) throw () { return p; }
void *operator new (size_t);
void *operator new[] (size_t);
void operator delete (void *) throw ();
void operator delete[] (void *) throw ();

static int depth;

struct tracer {
  const char *name;
  int id;
  tracer (const char *n, int i = 0) : name (n), id (i) { printf ("ctor %s %d\n", name, id); }
  tracer (const tracer &o) : name (o.name), id (o.id + 100) { printf ("copy %s %d\n", name, id); }
  ~tracer () { printf ("dtor %s %d\n", name, id); }
  tracer &operator= (const tracer &o)
  {
    printf ("assign %s %d = %s %d\n", name, id, o.name, o.id);
    id = o.id;
    return *this;
  }
};

struct pod { int a; short b; };
struct derived_pod : pod { char c; int sum () const { return a + b + c; } };

class counter {
public:
  counter () : m_n (0), m_ref (depth) { ms_live++; }
  ~counter () { ms_live--; }
  int next () { return ++m_n; }
  int peek () const { return m_n; }
  int ref () const { return m_ref; }
  static int live () { return ms_live; }
  static const int limit = 7;
  enum { small = 3, big = limit * 2 };
private:
  int m_n;
  int &m_ref;
  static int ms_live;
};

int counter::ms_live = 0;

struct vec2 {
  int x, y;
  vec2 () {}
  vec2 (int a, int b) : x (a), y (b) {}
  vec2 operator+ (const vec2 &o) const { return vec2 (x + o.x, y + o.y); }
  vec2 &operator+= (const vec2 &o) { x += o.x; y += o.y; return *this; }
  bool operator== (const vec2 &o) const { return x == o.x && y == o.y; }
  int &operator[] (int i) { return i ? y : x; }
  int operator() (int k) const { return x * k + y; }
  operator bool () const { return x || y; }
  vec2 operator- () const { return vec2 (-x, -y); }
  vec2 &operator++ () { ++x; ++y; return *this; }
  vec2 operator++ (int) { vec2 t = *this; ++*this; return t; }
};
vec2 operator* (int k, const vec2 &v) { return vec2 (k * v.x, k * v.y); }
bool operator!= (const vec2 &a, const vec2 &b) { return !(a == b); }

class shape {
public:
  shape (const char *n) : m_name (n) {}
  virtual ~shape () { printf ("~shape %s\n", m_name); }
  virtual int area () const = 0;
  virtual const char *kind () const;
  void show () const { printf ("%s %s %d\n", kind (), m_name, area ()); }
protected:
  const char *m_name;
};
const char *shape::kind () const { return "shape"; }

class rect : public shape {
public:
  rect (int w, int h) : shape ("rect"), m_w (w), m_h (h) {}
  ~rect () { printf ("~rect\n"); }
  int area () const { return m_w * m_h; }
protected:
  int m_w, m_h;
};

class square : public rect {
public:
  square (int s) : rect (s, s), m_t ("in-square", s) {}
  virtual const char *kind () const { return "square"; }
  int base_area () const { return rect::area () + 1; }
private:
  tracer m_t;
};

// 戻り値の変数の複写を省くかは処理系に任されるので，省けない形で書く
tracer make (int i)
{
  tracer t ("made", i);
  if (i > 100)
    return tracer ("big", i);
  return t;
}
tracer direct (int i) { return tracer ("direct", i); }
int by_value (tracer t) { return t.id; }
int by_ref (const tracer &t) { return t.id; }

struct holder { tracer a; tracer b; int k; holder () : a ("ha", 1), b ("hb", 2), k (5) {} };

struct wrap { tracer *operator-> () { return p; } tracer &operator* () { return *p; } tracer *p; };

static tracer global ("global", 9);
static int dyn = by_ref (global) + 1;
int tab[3] = { 1, by_ref (global), 3 };

static int loop (int n)
{
  int i;
  for (i = 0; i < n; i++)
    {
      tracer t ("loop", i);
      if (i == 1)
        continue;
      if (i == 2)
        break;
      printf ("body %d\n", i);
    }
  tracer after ("after", i);
  switch (i)
    {
    case 2:
      {
        tracer s ("switch", i);
        if (n > 5)
          break;
        return s.id;
      }
    default:
      ;
    }
  return -1;
}

static void jump (int n)
{
again:
  tracer t ("goto", n);
  if (n-- > 1)
    goto again;
  printf ("jump end\n");
}

static int once ()
{
  static tracer s ("static", 3);
  static int calls;
  return ++calls + s.id;
}

int main ()
{
  printf ("dyn %d tab %d %d %d\n", dyn, tab[0], tab[1], tab[2]);
  {
    tracer a ("a", 1), b = a, c = make (2);
    a = c;
    tracer d = direct (3);
    printf ("%d %d %d %d\n", a.id, b.id, c.id, d.id);
    printf ("by_value %d\n", by_value (a));
    printf ("by_value tmp %d\n", by_value (tracer ("tmp", 4)));
    printf ("by_ref %d\n", by_ref (tracer ("tmp2", 5)));
    const tracer &r = make (6);
    printf ("bound %d\n", r.id);
  }
  {
    holder h;
    holder g = h;
    g = h;
    printf ("holder %d %d %d\n", g.a.id, g.b.id, g.k);
  }
  {
    derived_pod p;
    p.a = 1; p.b = 2; p.c = 3;
    derived_pod q = p;
    pod &pr = q;
    printf ("pod %d %d %d %d\n", q.sum (), (int) sizeof (p), pr.a, (int) sizeof (derived_pod));
  }
  {
    counter c1, c2, *cp = new counter ();
    c1.next (); c1.next ();
    depth = 42;
    printf ("counter %d %d %d %d %d\n", c1.peek (), c2.next (), counter::live (), cp->ref (), counter::big);
    delete cp;
    counter arr[3];
    printf ("live %d\n", counter::live ());
    counter *hp = new counter[4];
    printf ("live %d\n", counter::live ());
    delete[] hp;
    printf ("live %d\n", counter::live ());
  }
  printf ("live %d\n", counter::live ());
  {
    vec2 a (1, 2), b (3, 4), c = a + b;
    c += 2 * a;
    c[1] = c[1] + 5;
    printf ("vec %d %d %d %d %d\n", c.x, c.y, c (10), a == b, a != b);
    if (c)
      printf ("true\n");
    if (!vec2 (0, 0))
      printf ("zero is false\n");
    vec2 d = c++;
    ++d;
    d = -d;
    printf ("vec %d %d %d %d\n", c.x, c.y, d.x, d.y);
    vec2 e = a == b ? a : b + a;
    printf ("cond %d %d\n", e.x, e.y);
  }
  {
    rect r (3, 4);
    square s (5);
    shape *list[2] = { &r, &s };
    for (int i = 0; i < 2; i++)
      list[i]->show ();
    printf ("%d\n", s.base_area ());
    shape *p = new square (6);
    p->show ();
    delete p;
  }
  {
    tracer t ("wrapped", 8);
    wrap w = { &t };
    w->id++;
    printf ("wrap %d %d\n", w->id, (*w).id);
  }
  {
    char buf[sizeof (tracer)] __attribute__ ((aligned (4)));
    tracer *p = new (buf) tracer ("placed", 1);
    p->~tracer ();
  }
  {
    int k = dyn > 5;
    int v = k ? by_ref (tracer ("yes", 1)) : by_ref (tracer ("no", 2));
    bool b = k && by_ref (tracer ("and", 1));
    printf ("%d %d\n", v, b);
  }
  printf ("loop %d\n", loop (4));
  printf ("loop %d\n", loop (9));
  jump (3);
  printf ("%d\n", once ());
  printf ("%d\n", once ());
  return 0;
}
