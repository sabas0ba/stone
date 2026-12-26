/* stdarg.h --- 可変長引数 (C89 7.8)
 *
 * 第 30 世代 (docs/stage020-cxx.md 2 章): 操作はすべて処理系の組込みに
 * 任せる。呼出し規約が psABI になり，可変部の置き方と 2 語の値の整列を
 * 知るのは処理系だけだからである。
 *
 * 名前は GCC の stdarg.h と揃える。__gnuc_va_list は GCC の build が読む。
 */
#ifndef _STDARG_H
#define _STDARG_H

typedef __builtin_va_list __gnuc_va_list;
typedef __gnuc_va_list va_list;

#define va_start(ap, last) __builtin_va_start(ap, last)
#define va_arg(ap, type)   __builtin_va_arg(ap, type)
#define va_end(ap)         __builtin_va_end(ap)
#define va_copy(dst, src)  __builtin_va_copy(dst, src)

#endif
