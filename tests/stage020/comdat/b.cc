/* a.cc と組にする */
#include "h.h"

int from_b () { return twice (10) + counter (); }
const void *ptr_b () { return &table<char>::v[0]; }
base *make_b () { return new der<int>; }
