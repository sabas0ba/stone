// tools/gcc7-ast.awk の検査の入力。形と位置の答を目で確かめられる小さな C++。
// SPDX-License-Identifier: Apache-2.0
//
// gcc7-ast.txt は次で作った (番地は意味を持たない)。版を替えて作り直しても，
// 走査した結果 (expected/gcc7-ast.txt) は変わらないはずである。
//   clang++ -std=gnu++98 -w -fsyntax-only -fno-color-diagnostics \
//       -Xclang -ast-dump tests/stage017/fixtures/gcc7-ast.cc
struct A { virtual ~A (); virtual int f () = 0; union { int u; }; mutable int m; };
struct C { int x; ~C (); };
struct D : private C { D () : C () {} D (const D &d) : C (d) {} };
struct E : A, virtual D {};
template <class T = int, int N = 3> struct S {};
template <class T> T g (T);
template <> int g<int> (int);
template <class T> struct V { T t; template <class U> void m (); static int z; };
template <template <class> class Q> struct W { Q<int> q; };
int g (int, char &);
int operator+ (C &, int);
const C &k (int q = 3);
struct P { int (C::*pm); operator int (); };
void t () { throw 1; }
int
h (int n, char *p)
{
  int a[n];
  if (int z = n)
    return z;
  for (int i = 0; i < 3; i++)
    ;
  switch (n) { case 1 ... 5:; }
  D d;
  int *w = new int[3];
  delete[] w;
  C c;
  P r;
  void *l = &&L;
  double x = 1.5;
L:
  return g<long> (3) + (c + 1) + r;
}
