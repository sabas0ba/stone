/* alloca.h --- 呼び手の関数が戻るまで使える領域
 *
 * C89 の関数ではない (glibc / BSD の拡張)。glibc と同じく専用の header に
 * 置く。stdlib.h に置くと，自前で `char *alloca ();` を宣言する
 * ソース (GMP の gmp-impl.h) と型がぶつかる (docs/stage017-gcc.md 8.15)。
 *
 * 第 30 世代: 処理系の組込みに任せる。領域はスタックに取る。
 */
#ifndef _ALLOCA_H
#define _ALLOCA_H

#include <stddef.h>

#define alloca(n) __builtin_alloca(n)

#endif
