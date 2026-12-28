/* g++ の既定の C++14 が使う形。大きさ付きの operator delete (仮想の解体子と
 * delete 式)，auto・ラムダ・範囲の for・nullptr・constexpr */
extern "C" int printf (const char *, ...);

struct base
{
  base (int v) : m_v (v) { printf ("base %d\n", v); }
  virtual ~base () { printf ("~base %d\n", m_v); }
  virtual int get () const { return m_v; }
  int m_v;
};

struct derived final : base
{
  derived (int v) : base (v), m_p (new int[4]) { for (int i = 0; i < 4; i++) m_p[i] = v * i; }
  ~derived () override { printf ("~derived %d\n", m_v); delete[] m_p; }
  int get () const override { return m_p[3]; }
  int *m_p;
};

struct pod { int a, b; };

constexpr int square (int x) { int r = x; r *= x; return r; }

int main ()
{
  static_assert (square (7) == 49, "constexpr");
  base *list[] = { new base (1), new derived (5), nullptr };
  int sum = 0;
  auto add = [&sum] (auto v) { sum += v; return sum; };
  for (base *b : list)
    if (b != nullptr)
      printf ("get %d sum %d\n", b->get (), add (b->get ()));
  for (auto b : list)
    delete b;
  pod *p = new pod { 3, 4 };
  printf ("pod %d\n", p->a * p->b);
  delete p;
  base *many = new base[2] { 8, 9 };
  delete[] many;
  return sum == 16 ? 0 : 1;
}
