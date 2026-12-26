/* COMDAT の試験 (docs/stage020-cxx.md 4 章)。b.cc と同じテンプレート・inline
 * 関数・仮想関数表を使い，結合した後に 1 つずつ残ることを見る。
 * ホストの g++ でも組んで，出力を比べる */
#include "h.h"

int from_b ();
const void *ptr_b ();
base *make_b ();

int
main ()
{
  base *p = make_b (), *q = new der<int>;
  printf ("%d %d\n", from_b (), twice (3));
  /* 残ったものが 1 つなら，2 つの単位から見た番地と値が同じになる */
  printf ("%d %d\n", ptr_b () == (const void *) &table<char>::v[0], table<char>::v[2]);
  printf ("%d %d %d\n", counter (), p->f (), q->f ());
  delete p;
  delete q;
  return 0;
}
