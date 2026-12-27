/* string.c --- 文字列と記憶域の操作 (C89 7.11)
 *
 * 設計は docs/stage011-libc.md 3.2。要点:
 *   - 比較は unsigned char として行う (C89 の要求)。この処理系の
 *     char は符号なしなので実害は出ないが，仕様どおりに書いておく
 *   - 速度のための語単位の複写は入れない。整列していない領域の扱いが
 *     増え，得られるものに対して複雑すぎる
 *   - strspn / strcspn / strpbrk は文字集合を 256 バイトの表に展開する
 */
#include <stddef.h>
#include <string.h>

/* 領域が重なる場合の動作は未定義 (C89 どおり) */
void *memcpy(void *d, const void *s, size_t n) {
  char *dp;
  char *sp;
  dp = (char *)d;
  sp = (char *)s;
  while (n > 0) { *dp = *sp; dp++; sp++; n--; }
  return d;
}

/* 重なりを見て前から / 後ろからを選ぶ。d == s なら何も複写しない */
void *memmove(void *d, const void *s, size_t n) {
  char *dp;
  char *sp;
  dp = (char *)d;
  sp = (char *)s;
  if (dp < sp) {
    while (n > 0) { *dp = *sp; dp++; sp++; n--; }
  } else if (dp > sp) {
    dp += n;
    sp += n;
    while (n > 0) { dp--; sp--; *dp = *sp; n--; }
  }
  return d;
}

void *memset(void *d, int c, size_t n) {
  char *dp;
  dp = (char *)d;
  while (n > 0) { *dp = (char)c; dp++; n--; }
  return d;
}

int memcmp(const void *a, const void *b, size_t n) {
  unsigned char *ap;
  unsigned char *bp;
  ap = (unsigned char *)a;
  bp = (unsigned char *)b;
  while (n > 0) {
    if (*ap != *bp) return *ap - *bp;
    ap++;
    bp++;
    n--;
  }
  return 0;
}

size_t strlen(const char *s) {
  size_t n;
  n = 0;
  while (s[n]) n++;
  return n;
}

char *strcpy(char *d, const char *s) {
  char *p;
  p = d;
  while (*s) { *p = *s; p++; s++; }
  *p = 0;
  return d;
}

/* n に満たない分は NUL で埋める (C89 どおり)。n 以内に NUL が
 * 無ければ終端しない (これも C89 どおり) */
char *strncpy(char *d, const char *s, size_t n) {
  size_t i;
  i = 0;
  while (i < n && s[i]) { d[i] = s[i]; i++; }
  while (i < n) { d[i] = 0; i++; }
  return d;
}

int strcmp(const char *a, const char *b) {
  unsigned char *ap;
  unsigned char *bp;
  ap = (unsigned char *)a;
  bp = (unsigned char *)b;
  while (*ap && *ap == *bp) { ap++; bp++; }
  return *ap - *bp;
}

int strncmp(const char *a, const char *b, size_t n) {
  unsigned char *ap;
  unsigned char *bp;
  size_t i;
  ap = (unsigned char *)a;
  bp = (unsigned char *)b;
  i = 0;
  while (i < n) {
    if (ap[i] != bp[i]) return ap[i] - bp[i];
    if (ap[i] == 0) return 0;
    i++;
  }
  return 0;
}

/* memchr --- 記憶域から 1 バイトを探す (C89 7.11.5.1。第 21 世代)。
 *
 * **strchr と違い，NUL で止まらない。** n バイトをすべて見る。
 * zlib の gzread.c 538 行が行の切れ目を探すのに使う
 * (docs/stage017-cc.md 32 章)。無いと zlib の gz 系が繋がらない。 */
void *memchr(const void *s, int c, size_t n) {
  unsigned char *p;
  unsigned char ch;
  size_t i;
  p = (unsigned char *)s;
  ch = (unsigned char)c;
  i = 0;
  while (i < n) {
    if (p[i] == ch) return (void *)(p + i);
    i++;
  }
  return NULL;
}

/* 終端の NUL も探索対象に含む (C89 どおり)。strchr(s, 0) は終端を指す */
char *strchr(const char *s, int c) {
  char ch;
  ch = (char)c;
  while (*s) {
    if (*s == ch) return (char *)s;
    s++;
  }
  if (ch == 0) return (char *)s;
  return NULL;
}

char *strrchr(const char *s, int c) {
  char *r;
  char ch;
  ch = (char)c;
  r = NULL;
  while (*s) {
    if (*s == ch) r = (char *)s;
    s++;
  }
  if (ch == 0) return (char *)s;
  return r;
}

char *strcat(char *d, const char *s) {
  char *p;
  p = d;
  while (*p) p++;
  while (*s) { *p = *s; p++; s++; }
  *p = 0;
  return d;
}

/* s から高々 n バイトを写し，必ず NUL で終端する (C89 どおり) */
char *strncat(char *d, const char *s, size_t n) {
  char *p;
  size_t i;
  p = d;
  while (*p) p++;
  i = 0;
  while (i < n && s[i]) { *p = s[i]; p++; i++; }
  *p = 0;
  return d;
}

/* 素朴な二重走査。空の検索文字列は先頭に一致する (C89 どおり) */
char *strstr(const char *h, const char *n) {
  size_t i;
  if (*n == 0) return (char *)h;
  while (*h) {
    i = 0;
    while (h[i] && n[i] && h[i] == n[i]) i++;
    if (n[i] == 0) return (char *)h;
    h++;
  }
  return NULL;
}

/* 先頭から，集合の文字だけが続く長さ。NUL は表に立てないので必ず止まる */
size_t strspn(const char *s, const char *set) {
  char tbl[256];
  int i;
  size_t n;
  i = 0;
  while (i < 256) { tbl[i] = 0; i++; }
  while (*set) { tbl[*set & 255] = 1; set++; }
  n = 0;
  while (tbl[s[n] & 255]) n++;
  return n;
}

/* 先頭から，集合の文字が現れない長さ。NUL を表に立てて終端で止める */
size_t strcspn(const char *s, const char *set) {
  char tbl[256];
  int i;
  size_t n;
  i = 0;
  while (i < 256) { tbl[i] = 0; i++; }
  tbl[0] = 1;
  while (*set) { tbl[*set & 255] = 1; set++; }
  n = 0;
  while (!tbl[s[n] & 255]) n++;
  return n;
}

char *strpbrk(const char *s, const char *set) {
  char tbl[256];
  int i;
  i = 0;
  while (i < 256) { tbl[i] = 0; i++; }
  while (*set) { tbl[*set & 255] = 1; set++; }
  while (*s) {
    if (tbl[*s & 255]) return (char *)s;
    s++;
  }
  return NULL;
}
