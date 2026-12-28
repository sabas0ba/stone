/* rt.c --- C++ の実行時の関数 (docs/stage017-gcc7.md 4 章)
 *
 * C で書き，名前は Itanium C++ ABI の符号化したものを直に綴る。C++ の
 * 処理系が無い段でも組めるようにするためである。size_t は unsigned int
 * (符号は j) である。
 *
 * 例外が無いので，nothrow でない new は記憶域が尽きたら診断を出して終わる。
 */
#include <stdio.h>
#include <stdlib.h>

/* operator new(size_t) と operator new[](size_t)。大きさ 0 でも別の番地を
 * 返す (C++98 3.7.3.1) */
void *_Znwj(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (p == 0) {
        fflush(stdout);
        fprintf(stderr, "operator new: out of memory (%u bytes)\n", (unsigned)n);
        exit(1);
    }
    return p;
}

void *_Znaj(size_t n) { return _Znwj(n); }

/* std::nothrow と，それを渡す new */
struct nothrow_t { char c; };
const struct nothrow_t _ZSt7nothrow = { 0 };

void *_ZnwjRKSt9nothrow_t(size_t n, const struct nothrow_t *nt)
{
    (void)nt;
    return malloc(n ? n : 1);
}

void *_ZnajRKSt9nothrow_t(size_t n, const struct nothrow_t *nt)
{
    (void)nt;
    return malloc(n ? n : 1);
}

void _ZdlPv(void *p) { free(p); }
void _ZdaPv(void *p) { free(p); }

/* 大きさ付きの delete。g++ は C++14 からこちらを呼ぶ */
void _ZdlPvj(void *p, size_t n) { (void)n; free(p); }
void _ZdaPvj(void *p, size_t n) { (void)n; free(p); }

/* 要素の大きさが es の配列 p の n 個を，前から作り，後ろから壊す (Itanium
 * C++ ABI 3.3.4)。例外が無いので，作りかけの配列を壊すことは無い */
void __cxa_vec_ctor(char *p, size_t n, size_t es, void (*ctor)(void *), void (*dtor)(void *))
{
    (void)dtor;
    for (; n > 0; n--, p += es)
        ctor(p);
}

void __cxa_vec_dtor(char *p, size_t n, size_t es, void (*dtor)(void *))
{
    while (n > 0)
        dtor(p + --n * es);
}

/* 純粋仮想関数が呼ばれた */
void __cxa_pure_virtual(void)
{
    fflush(stdout);
    fprintf(stderr, "pure virtual function called\n");
    abort();
}

/* 局所の static の動的な初期化の番 (Itanium C++ ABI 3.3.2)。旗は 64 bit で，
 * 先頭の 1 バイトが「済んだ」を表す。thread は無い */
int __cxa_guard_acquire(char *g) { return *g == 0; }
void __cxa_guard_release(char *g) { *g = 1; }

/* GCC が __cxa_atexit の 3 つめに渡す，共有ライブラリの目印。共有ライブラリは
 * 無いので，値は 0 である (Itanium C++ ABI 3.3.5.2)。GCC の crtbegin.o も同じものを
 * 持つので，あればそちらを使う */
void *__dso_handle __attribute__ ((weak)) = 0;
