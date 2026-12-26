// 記号の名前の符号化の試験。g++ -m32 が付ける関数の名前と比べる
// (docs/stage020-cxx.md 5 章。走らせない)
struct S; struct T { int a; }; enum E { E1 }; union U;
namespace A { struct S; namespace B { struct S { int x; }; enum E { q }; typedef S *P; void f (S, S *, P, A::S *, E, T) {} void h (const A::B::S &, A::B::S &, const S *const *) {} } int v = 1; void f (B::S) {} static void st (int) {} void *use () { return (void *) st; } }
namespace std { struct X; void sw (X *, X &) {} namespace in { void z (X *) {} } }
void a (S *, S *, const S *, const S *const, volatile S &) {}
void b (int (*) (S *, int), int (*) (S *, int), S *(*) (S *)) {}
void c (int *, int *&, const int *, char, signed char, unsigned char, long long, unsigned long, float, double, bool, short, unsigned short, ...) {}
void d (int (&)[3], int (*)[4], const char *const (&)[2]) {}
void e (A::B::S, A::S *, std::X *, std::X *, E, U *, T *, void ()) {}
S &operator+ (S &, S &); S &operator- (S &a) { return a; } S &operator- (S &a, S &) { return a; } bool operator== (const S &, const S &) { return true; }
S &operator<<= (S &s, int) { return s; } void operator, (S &, S &) {} T operator++ (T &t, int) { return t; } T &operator++ (T &t) { return t; }
namespace { void hid (int) {} struct H {}; void hid2 (H *) {} } void *u2 () { return (void *) hid; } void *u3 () { return (void *) hid2; }
static const int cst = 4; const int *u4 () { return &cst; }
typedef struct { int q; } td; void t (td, td *) {} extern "C" void ce (S *) {}
