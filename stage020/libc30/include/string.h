/* string.h --- 文字列と記憶域の操作 (C89 7.11)
 *
 * 実装は lib/string.c。方針は docs/stage011-libc.md 3.2。
 *
 * 第 30 世代で原型に const を付けた。C++ は const を型の一部として検査し，
 * 多重定義の選択にも使うからである (docs/stage020-cxx.md 2 章)。
 *
 * 非目標: strcoll / strxfrm (ロケール)。
 *
 * memchr と strerror は第 21 世代で入った。どちらも**実物が使う** ——
 * zlib の gzread.c が memchr で行の切れ目を探し、gzread / gzwrite が
 * strerror で errno を字にする (docs/stage017-cc.md 32 章)。
 * strerror の実体は前からあったが (src/misc15.c)、ここで宣言して
 * いなかったので **暗黙の int 宣言になり、返り値のポインタが
 * 32 ビットの整数として扱われていた**。RV32 では偶然通るが、
 * 通っているだけである。
 */
#ifndef _STRING_H
#define _STRING_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
void *memchr(const void *s, int c, size_t n);

size_t strlen(const char *s);
char *strcpy(char *d, const char *s);
char *strncpy(char *d, const char *s, size_t n);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
char *strchr(const char *s, int c);
char *strrchr(const char *s, int c);
char *strcat(char *d, const char *s);
char *strncat(char *d, const char *s, size_t n);
char *strstr(const char *h, const char *n);
size_t strspn(const char *s, const char *set);
size_t strcspn(const char *s, const char *set);
char *strpbrk(const char *s, const char *set);

/* errno を字にする。実体は src/misc15.c */
char *strerror(int e);

/* C89 には無い (POSIX)。tcc が使うので第 4 部で足した。実体は
 * lib/misc15.c にある */
char *strdup(const char *s);
/* 第 29 世代 (src/misc29.c) */
char *strndup(const char *s, size_t n);
char *strsep(char **sp, const char *delim);

/* ---- 第 26 世代 (docs/stage017-gcc.md 8.15) ---- */
char *strtok(char *s, const char *sep);
size_t strnlen(const char *s, size_t n);
char *stpcpy(char *d, const char *s);
/* ASCII の大文字・小文字を同じと見て比べる (POSIX の strings.h の関数) */
int strcasecmp(const char *a, const char *b);
int strncasecmp(const char *a, const char *b, size_t n);

#ifdef __cplusplus
}
#endif

#endif
