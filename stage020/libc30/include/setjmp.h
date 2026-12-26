/* setjmp.h --- 非局所ジャンプ (C89 7.6)
 *
 * 第 30 世代 (docs/stage020-cxx.md 2 章): psABI の callee-saved のレジスタを
 * 退避して本当に戻る。実体は src/setjmp.s。並びは ra・sp・s0〜s11 で，
 * 残りの 2 語は使わない。
 */
#ifndef _SETJMP_H
#define _SETJMP_H

#ifdef __cplusplus
extern "C" {
#endif

typedef int jmp_buf[16];

int setjmp(jmp_buf env);
void longjmp(jmp_buf env, int val);

#ifdef __cplusplus
}
#endif

#endif
