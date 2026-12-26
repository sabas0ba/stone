// cxxrt1 の header の試験 (docs/stage020-cxx.md 5 章)。GCC 7 が使う操作だけを
// 使う。host の libstdc++ で組んだものと同じ出力になる
#include <algorithm>
#include <list>
#include <map>
#include <new>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static int live;		// 作って壊していない数

struct obj
{
  int v;
  obj () : v (-1) { live++; }
  obj (int x) : v (x) { live++; }
  obj (const obj &o) : v (o.v) { live++; }
  ~obj () { live--; v = -999; }
  obj &operator= (const obj &o) { v = o.v; return *this; }
  bool operator== (const obj &o) const { return v == o.v; }
  bool operator< (const obj &o) const { return v < o.v; }
};

static unsigned seed = 1;
static int
rnd (int n)
{
  seed = seed * 1103515245 + 12345;
  return (int) (seed >> 16) % n;
}

template <class I>
static void
show (const char *name, I b, I e)
{
  printf ("%s:", name);
  for (; b != e; ++b)
    printf (" %d", b->v);
  printf ("\n");
}

struct bytens
{
  bool operator() (const std::pair<int, int> &a, const std::pair<int, int> &b) const
  {
    return a.first / 10 < b.first / 10;
  }
};

struct strless
{
  bool operator() (const char *a, const char *b) const { return strcmp (a, b) < 0; }
};

static bool
gt (int a, int b)
{
  return a > b;
}

static void
algos ()
{
  int a[] = { 5, 3, 9, 1, 5, 7, 2 }, b[] = { 1, 4, 5, 8 }, u[16], i;
  std::sort (a, a + 7);
  int *e = std::set_union (a, a + 7, b, b + 4, u);
  for (int *p = u; p != e; p++)
    printf ("%d ", *p);
  std::reverse (u, e);
  printf ("| %d %d | %d %d\n", u[0], e[-1], (int) (std::find (a, a + 7, 7) - a),
	  (int) (std::find (a, a + 7, 100) - a));
  std::sort (u, e, gt);
  printf ("%d %d %d %d\n", u[0], e[-1], std::min (3, 2), std::max (3, 2));
  std::pair<int, int> s[300];
  for (i = 0; i < 300; i++)
    s[i] = std::make_pair (rnd (200), i);
  std::stable_sort (s, s + 300, bytens ());
  unsigned h = 0;
  for (i = 0; i < 300; i++)
    h = h * 31 + s[i].first * 7 + s[i].second;
  std::swap (s[0], s[299]);
  printf ("%u %d %d\n", h, s[0].first, s[0] != s[299]);
}

static void
lists ()
{
  std::list<obj> l (2);
  for (int i = 0; i < 6; i++)
    l.push_back (i);
  std::list<obj>::iterator it = l.begin ();
  std::advance (it, 3);
  it = l.insert (it, 77);
  show ("ins", it, l.end ());
  it = l.erase (it);
  printf ("%d %d %d\n", it->v, (int) l.size (), (int) std::distance (l.begin (), it));
  std::list<obj> m (l), n;
  l.pop_front ();
  n = l;
  l.front ().v = 5;
  show ("l", l.begin (), l.end ());
  show ("m", m.begin (), m.end ());
  const std::list<obj> &c = n;
  std::list<obj>::const_iterator j = c.end ();
  for (--j; j != c.begin (); j--)
    printf ("%d,", (*j).v);
  n.clear ();
  printf (" %d %d\n", n.empty (), m.empty ());
}

static void
vectors ()
{
  std::vector<std::vector<obj> > vv;
  for (int i = 0; i < 5; i++)
    {
      std::vector<obj> v;
      for (int j = 0; j <= i; j++)
	v.push_back (i * 10 + j);
      vv.push_back (v);
    }
  vv[4].push_back (vv[4][0]);
  vv.erase (vv.begin () + 1);
  vv[2].erase (vv[2].begin ());
  for (unsigned i = 0; i < vv.size (); i++)
    show ("v", vv[i].begin (), vv[i].end ());
  std::vector<obj> &r = vv[3];
  printf ("%d %d %d\n", (int) (std::find (r.begin (), r.end (), obj (42)) - r.begin ()),
	  std::find (r.begin (), r.end (), obj (9)) == r.end (), live);
  r = vv[0];
  printf ("%d %d\n", (int) r.size (), r.empty ());
}

static void
maps ()
{
  typedef std::map<unsigned, obj> um;
  um m;
  std::map<unsigned, unsigned> ref;
  int bad = 0;
  for (int i = 0; i < 3000; i++)
    {
      unsigned k = rnd (500);
      if (rnd (3) == 0)
	{
	  bad += m.erase (k) != ref.erase (k);
	}
      else
	{
	  m[k] = i;
	  ref[k] = i;
	}
    }
  unsigned h = 0, last = 0;
  for (um::const_iterator i = m.begin (); i != m.end (); ++i)
    {
      bad += i != m.begin () && i->first <= last;
      last = i->first;
      h = h * 31 + i->first * 5 + i->second.v;
    }
  printf ("map %d %u bad %d %d\n", (int) m.size (), h, bad, m.find (1000) == m.end ());
  std::pair<um::iterator, bool> p = m.insert (std::make_pair (1000u, obj (3)));
  printf ("%d %d", p.second, p.first->second.v);
  p = m.insert (um::value_type (1000, 4));
  printf (" %d %d\n", p.second, m[1000].v);
  std::map<const char *, int, strless> sm;
  sm["pear"] = 1;
  sm["apple"] = 2;
  char buf[] = "pear";
  sm[buf] += 10;
  for (std::map<const char *, int, strless>::iterator i = sm.begin (); i != sm.end (); ++i)
    printf ("%s=%d ", i->first, i->second);
  std::map<std::pair<unsigned, unsigned>, int> pm;
  pm[std::make_pair (2u, 1u)] = 21;
  pm[std::make_pair (1u, 9u)] = 19;
  printf ("%d\n", pm.begin ()->second);
  std::set<int> s, t;
  for (int i = 0; i < 10; i++)
    s.insert (i * 7 % 10);
  t = s;
  s.erase (4);
  for (std::set<int>::iterator i = s.begin (); i != s.end (); ++i)
    printf ("%d", *i);
  printf (" %d %d %d\n", (int) s.count (4), (int) t.count (4), (int) t.size ());
}

static void
texts ()
{
  std::string s = "abc", t;
  t = s;
  s += ".def";
  s += t;
  s += s;
  printf ("%s %d %d %d\n", s.c_str (), (int) s.length (), t == "abc", s < t);
  t = "x" + t;
  t += 'y';
  printf ("%s\n", t.c_str ());
}

int
main ()
{
  algos ();
  lists ();
  vectors ();
  maps ();
  texts ();
  void *p = operator new (10, std::nothrow);
  operator delete (p);
  obj *a = new obj[3];
  delete[] a;
  printf ("live %d\n", live);
  return 0;
}
