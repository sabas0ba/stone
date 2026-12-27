/* sys29.c --- 第 29 世代で足した関数 (カーネルとファイルに依るもの)
 *
 * Linux の補助プログラムと kconf1 が使う rename・popen・pclose・mmap・
 * munmap (docs/stage019-linux.md 12.2)。
 */
#include <stddef.h>
#include <errno.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <sys/types.h>
#include <sys/mman.h>

/* 前置部の汎用スタブ (posix/sys.c と同じ宣言) */
int sys_ecall(int n, int a, int b, int c);

/* kernel32 の rename (507)。RV32 の Linux の renameat2 (276) は 5 引数で，
 * 汎用のスタブでは渡せないので独自の番号である。507 を持たないカーネルの
 * 上では ENOSYS になる */
#define SYS_RENAME 507

int rename(const char *oldpath, const char *newpath) {
  int r;
  r = sys_ecall(SYS_RENAME, (int)oldpath, (int)newpath, 0);
  if (r < 0) {
    errno = -r;
    return -1;
  }
  return 0;
}

/* ---- popen / pclose ----
 *
 * カーネルにパイプは無く，spawn は子の終わりを待つ。そこで命令の入出力を
 * 一時ファイルで中継する (mk21 の $(shell) と同じ方法)。
 *
 *   "r"  popen の中で /bin/sh -c 命令 を走らせ，標準出力を一時ファイルへ
 *        受ける。返す FILE はその一時ファイルを読む
 *   "w"  popen は一時ファイルを書くための FILE を返す。pclose がそれを
 *        閉じてから，一時ファイルを標準入力にして命令を走らせる
 *
 * したがって "r" の命令は popen が返る前に終わっており，"w" の命令は
 * pclose まで走らない。読み手と書き手が交互に進むことを当てにする使い方
 * (対話) はできない。pclose は一時ファイルを消し，命令の終了コードを
 * waitpid の形 (コード * 256) で返す。/bin/sh を起動できなければ
 * コードは 127 である (POSIX の popen と同じ)。
 *
 * 一時ファイルは根に /tmp.popen.<走行の番号>.<通し番号> の名で置く
 * (sh6 の一時ファイルと同じ場所。入れ子の走行と名前が重ならない) */
struct popent {
  FILE *f;
  int w;                        /* "w" なら 1 */
  char *cmd;                    /* "w" の命令 (pclose で走らせる) */
  int code;                     /* "r" の命令の終了コード */
  char name[48];
  struct popent *next;
};

static struct popent *poplist;
static int popseq;

static int popen_run(const char *cmd, char *in, char *out) {
  char *av[4];
  int r;
  av[0] = "/bin/sh";
  av[1] = "-c";
  av[2] = (char *)cmd;
  av[3] = NULL;
  r = spawn("/bin/sh", av, in, out);
  return r < 0 ? 127 : r;
}

FILE *popen(const char *cmd, const char *mode) {
  struct popent *p;
  FILE *t;
  int w;
  if (mode[0] == 'r') w = 0;
  else if (mode[0] == 'w') w = 1;
  else {
    errno = EINVAL;
    return NULL;
  }
  /* 'e' (exec で閉じる) は子が記述子を継がないので意味を持たない */
  if (mode[1] != '\0' && !(mode[1] == 'e' && mode[2] == '\0')) {
    errno = EINVAL;
    return NULL;
  }
  p = malloc(sizeof(struct popent));
  if (p == NULL) {
    errno = ENOMEM;
    return NULL;
  }
  popseq = popseq + 1;
  sprintf(p->name, "/tmp.popen.%d.%d", getpid(), popseq);
  p->w = w;
  p->cmd = NULL;
  p->code = 0;
  if (w) {
    p->cmd = strdup(cmd);
    if (p->cmd == NULL) {
      free(p);
      errno = ENOMEM;
      return NULL;
    }
    p->f = fopen(p->name, "w");
  } else {
    /* 起動できなかったときも空の出力を読ませる */
    t = fopen(p->name, "w");
    if (t != NULL)
      fclose(t);
    p->code = popen_run(cmd, NULL, p->name);
    p->f = fopen(p->name, "r");
  }
  if (p->f == NULL) {
    unlink(p->name);
    free(p->cmd);
    free(p);
    return NULL;
  }
  p->next = poplist;
  poplist = p;
  return p->f;
}

int pclose(FILE *f) {
  struct popent **pp;
  struct popent *p;
  int code;
  pp = &poplist;
  while (*pp != NULL && (*pp)->f != f)
    pp = &(*pp)->next;
  if (*pp == NULL) {
    errno = EINVAL;               /* popen で開いたものでない */
    return -1;
  }
  p = *pp;
  *pp = p->next;
  fclose(f);
  if (p->w)
    code = popen_run(p->cmd, p->name, NULL);
  else
    code = p->code;
  unlink(p->name);
  free(p->cmd);
  free(p);
  return (code & 255) * 256;
}

/* ---- mmap / munmap (sys/mman.h の註) ---- */

void *mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off) {
  char *p;
  long cur;
  size_t got;
  int n;
  (void)addr;
  (void)prot;
  /* 位置はページ (4096 バイト) の倍数でなければならない (POSIX) */
  if ((flags & 3) != MAP_PRIVATE || len == 0 || (off & 4095) != 0) {
    errno = EINVAL;
    return MAP_FAILED;
  }
  p = malloc(len);
  if (p == NULL) {
    errno = ENOMEM;
    return MAP_FAILED;
  }
  memset(p, 0, len);
  if (flags & MAP_ANONYMOUS)
    return p;
  /* 写してもファイルの読み書き位置は動かない (POSIX)。読んだ後で戻す */
  cur = lseek(fd, 0, SEEK_CUR);
  if (cur < 0 || lseek(fd, (long)off, SEEK_SET) < 0) {
    free(p);
    return MAP_FAILED;
  }
  got = 0;
  while (got < len) {
    n = read(fd, p + got, len - got);
    if (n < 0) {
      lseek(fd, cur, SEEK_SET);
      free(p);
      return MAP_FAILED;
    }
    if (n == 0)
      break;                      /* ファイルの終わりより先は 0 のまま */
    got = got + (size_t)n;
  }
  lseek(fd, cur, SEEK_SET);
  return p;
}

int munmap(void *addr, size_t len) {
  (void)len;
  free(addr);
  return 0;
}
