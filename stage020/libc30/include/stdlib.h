/* stdlib.h --- 汎用ユーティリティ (C89 7.10)
 *
 * 実装は lib/stdlib.c。方針は docs/stage011-libc.md 7 章 (記憶域) と
 * 8 章 (整列と探索・数値変換)。
 *
 * strtol の溢れは LONG_MAX / LONG_MIN への飽和のみで表す。strtod は正しく
 * 丸めた値を返す (第 30 世代)。
 *
 * 非目標: ldiv，rand / srand，long double を扱う関数。
 */
#ifndef _STDLIB_H
#define _STDLIB_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void *malloc(size_t n);
void free(void *p);
void *calloc(size_t nmemb, size_t size);
void *realloc(void *p, size_t n);

typedef struct { int quot; int rem; } div_t;

unsigned long strtoul(const char *s, char **endptr, int base);
unsigned long long strtoull(const char *s, char **endptr, int base);
long long strtoll(const char *s, char **endptr, int base);
long long atoll(const char *s);
double strtod(const char *s, char **endptr);
float strtof(const char *s, char **endptr);
void qsort(void *base, size_t nmemb, size_t size, int (*cmp)(const void *, const void *));
void *bsearch(const void *key, const void *base, size_t nmemb, size_t size,
              int (*cmp)(const void *, const void *));
long strtol(const char *s, char **endptr, int base);
int atoi(const char *s);
int abs(int n);

/* 経路を絶対形に直し . と .. を解決する (POSIX。第 17 世代)。
 * resolved が NULL なら malloc して返す (GNU の拡張。tcc が使う)。
 * シンボリックリンクが無いので字句的な正規化で足りる */
char *realpath(const char *path, char *resolved);
div_t div(int numer, int denom);

/* 終わり方 (第 30 世代。posix/start.c)。exit は atexit の登録を後のものから
 * 呼び，溜まっている出力を出す */
int atexit(void (*fn)(void));
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
void exit(int status);

/* ---- 第 26 世代 (docs/stage017-gcc.md 8.15) ---- */

/* SIGABRT を上げ，処理されなければ 134 (128 + 6) で終わる */
void abort(void);
long labs(long n);
long atol(const char *s);
double atof(const char *s);

/* GNU の拡張。realpath(path, NULL) と同じ */
char *canonicalize_file_name(const char *path);

/* ---- 第 27 世代 (docs/stage019-linux.md 10.5) ---- */

/* 環境変数 (posix/env.c)。setenv は値を写した "名前=値" を新しく確保し，
 * putenv は渡された文字列そのものを表に入れる */
char *getenv(const char *name);
int setenv(const char *name, const char *value, int overwrite);
int unsetenv(const char *name);
int putenv(char *s);

#ifdef __cplusplus
}
#endif

#endif
