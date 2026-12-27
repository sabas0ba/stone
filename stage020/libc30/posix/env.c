/* env.c --- 環境変数 (第 27 世代。docs/stage019-linux.md 10.5) と spawnf (第 28 世代)
 *
 * kernel31 は子のスタックに [argc][argv...][0][envp...][0] を置き，
 * getenvp (505) でその envp の番地を返す。前置部は argc と argv しか
 * main へ渡さないので，environ は最初に使われた時にここで番地を訊いて
 * 取り込む。そのため environ は変数ではなく，`*__environp()` を指す
 * マクロとして unistd.h に置く (読む前に必ず取り込みが済む)。
 *
 * 書き換え (setenv・unsetenv・putenv) は，最初の 1 回で表を libc の確保
 * した領域へ写してから行う。初期スタックの表は書き換えない。
 *
 * spawn・spawn2・spawne は spawn3 (504) に environ を渡す。kernel30
 * 以前の 504 を持たないカーネルの上では，環境を渡さず spawn2 (501) で
 * 起動し直す。
 */
#include <stddef.h>
#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>

int sys_ecall(int n, int a, int b, int c);

#define SYS_SPAWN2  501
#define SYS_SPAWN3  504
#define SYS_GETENVP 505
#define SYS_SPAWN4  506

static char *env_empty[1] = { 0 };
static char **env_cur;          /* 0 ならまだ取り込んでいない */
static int env_cap;             /* 0 なら env_cur は libc の確保したものでない */

char ***__environp(void) {
  unsigned r;
  if (env_cur == 0) {
    r = (unsigned)sys_ecall(SYS_GETENVP, 0, 0, 0);
    /* -4095..-1 は errno (getenvp を持たないカーネルは ENOSYS) */
    if (r == 0 || r > 0xfffff000u) env_cur = env_empty;
    else env_cur = (char **)r;
  }
  return &env_cur;
}

/* name が s の "name=" に当たれば値の位置を，当たらなければ 0 を返す */
static char *env_match(char *s, const char *name, size_t n) {
  if (strncmp(s, name, n) == 0 && s[n] == '=') return s + n + 1;
  return 0;
}

static int env_valid(const char *name) {
  if (name == 0 || name[0] == 0 || strchr(name, '=') != 0) {
    errno = EINVAL;
    return 0;
  }
  return 1;
}

char *getenv(const char *name) {
  char **e;
  char *v;
  size_t n;
  if (name == 0) return 0;
  n = strlen(name);
  for (e = environ; *e; e++) {
    v = env_match(*e, name, n);
    if (v) return v;
  }
  return 0;
}

/* 表を libc の確保した領域へ写し，少なくとも 1 つ足せる大きさにする */
static int env_own(void) {
  char **e;
  char **t;
  int n;
  int i;
  e = environ;
  for (n = 0; e[n]; n++) {}
  if (env_cap != 0 && n + 1 < env_cap) return 0;
  t = (char **)malloc((size_t)(n + 16) * sizeof(char *));
  if (t == 0) {
    errno = ENOMEM;
    return -1;
  }
  for (i = 0; i <= n; i++) t[i] = e[i];
  if (env_cap != 0) free(env_cur);
  env_cur = t;
  env_cap = n + 16;
  return 0;
}

/* s ("name=value") を表に入れる。同じ名前があれば置き換える */
static int env_put(char *s, size_t n) {
  char **e;
  int i;
  if (env_own() < 0) return -1;
  e = env_cur;
  for (i = 0; e[i]; i++) {
    if (strncmp(e[i], s, n) == 0 && e[i][n] == '=') {
      e[i] = s;
      return 0;
    }
  }
  e[i] = s;
  e[i + 1] = 0;
  return 0;
}

/* 置き換えた古い文字列は解放しない (呼び手が getenv で得た位置を
 * 持っているかもしれない) */
int setenv(const char *name, const char *value, int overwrite) {
  size_t n;
  size_t m;
  char *s;
  if (!env_valid(name)) return -1;
  if (!overwrite && getenv(name) != 0) return 0;
  n = strlen(name);
  m = strlen(value);
  s = (char *)malloc(n + m + 2);
  if (s == 0) {
    errno = ENOMEM;
    return -1;
  }
  memcpy(s, name, n);
  s[n] = '=';
  memcpy(s + n + 1, value, m + 1);
  return env_put(s, n);
}

int putenv(char *s) {
  char *eq;
  eq = strchr(s, '=');
  if (eq == 0 || eq == s) {
    errno = EINVAL;
    return -1;
  }
  return env_put(s, (size_t)(eq - s));
}

int unsetenv(const char *name) {
  char **e;
  size_t n;
  int i;
  int j;
  if (!env_valid(name)) return -1;
  if (getenv(name) == 0) return 0;
  if (env_own() < 0) return -1;
  n = strlen(name);
  e = env_cur;
  j = 0;
  for (i = 0; e[i]; i++)
    if (env_match(e[i], name, n) == 0) e[j++] = e[i];
  e[j] = 0;
  return 0;
}

int spawne(const char *path, char **argv, char *in, char *out, char *err,
           char **envp) {
  char *sa[6];
  int r;
  if (envp == 0) envp = environ;
  sa[0] = (char *)path;
  sa[1] = (char *)argv;
  sa[2] = in;
  sa[3] = out;
  sa[4] = err;
  sa[5] = (char *)envp;
  fflush(0);                    /* 子の出力と前後が替わらないように */
  r = sys_ecall(SYS_SPAWN3, (int)sa, 0, 0);
  if (r == -ENOSYS) r = sys_ecall(SYS_SPAWN2, (int)sa, 0, 0);
  if (r < 0 && r > -4096) {
    errno = -r;
    return -1;
  }
  return r;
}

/* spawne に flags を足したもの (第 28 世代。kernel32 の spawn4)。
 * 意味は unistd.h の註 */
int spawnf(const char *path, char **argv, char *in, char *out, char *err,
           char **envp, int flags) {
  char *sa[7];
  int r;
  if (envp == 0) envp = environ;
  sa[0] = (char *)path;
  sa[1] = (char *)argv;
  sa[2] = in;
  sa[3] = out;
  sa[4] = err;
  sa[5] = (char *)envp;
  sa[6] = (char *)flags;
  fflush(0);
  r = sys_ecall(SYS_SPAWN4, (int)sa, 0, 0);
  if (r == -ENOSYS && flags == 0) return spawne(path, argv, in, out, err, envp);
  if (r < 0 && r > -4096) {
    errno = -r;
    return -1;
  }
  return r;
}
