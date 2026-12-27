/* start.c --- プロセスの始まりと終わり (第 30 世代。docs/stage020-cxx.md 2 章)
 *
 * libc29 まではリンカの前置部が持っていた入口・exit・syscall ごとの入口を，
 * libc の側に置く。機械語で要るのは crt0.s の 2 つだけである。
 */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int sys_ecall(int n, int a, int b, int c);

int sys_openat(int dirfd, const char *path, int flags, int mode) {
  (void)mode;                   /* sfs に許可は無い */
  return sys_ecall(56, dirfd, (int)path, flags);
}
int sys_close(int fd) { return sys_ecall(57, fd, 0, 0); }
int sys_read(int fd, void *buf, int n) { return sys_ecall(63, fd, (int)buf, n); }
int sys_write(int fd, const void *buf, int n) { return sys_ecall(64, fd, (int)buf, n); }
int sys_brk(unsigned addr) { return sys_ecall(214, (int)addr, 0, 0); }

/* ---- 終わり ---- */

/* atexit と __cxa_atexit の登録。後に登録したものから呼ぶ (C89 7.10.4.2)。
 * C++ の大域の変数の解体も同じ並びに入る (Itanium C++ ABI 3.3.5) */
struct atx {
  void (*fn)(void);
  void (*cfn)(void *);
  void *arg;
  struct atx *next;
};
static struct atx *atxs;

static int atx_add(void (*fn)(void), void (*cfn)(void *), void *arg) {
  struct atx *a = (struct atx *)malloc(sizeof(struct atx));
  if (a == 0) return -1;
  a->fn = fn;
  a->cfn = cfn;
  a->arg = arg;
  a->next = atxs;
  atxs = a;
  return 0;
}

int atexit(void (*fn)(void)) { return atx_add(fn, 0, 0); }

int __cxa_atexit(void (*fn)(void *), void *arg, void *dso) {
  (void)dso;
  return atx_add(0, fn, arg);
}

void _exit(int status) {
  for (;;) sys_ecall(93, status, 0, 0);
}

void exit(int status) {
  struct atx *a;
  while ((a = atxs) != 0) {     /* 呼んだ先が登録を足してもよい */
    atxs = a->next;
    if (a->fn) a->fn();
    else a->cfn(a->arg);
  }
  fflush(0);
  _exit(status);
}

/* ---- 始まり ---- */

int main(int argc, char **argv, char **envp);

/* 大域の変数の動的な初期化 (.init_array)。境はリンカ台本 (app30.lds) が
 * 定義する */
extern void (*__init_array_start[])(void);
extern void (*__init_array_end[])(void);

void __libc_start(int argc, char **argv, char **envp) {
  void (**f)(void);
  for (f = __init_array_start; f < __init_array_end; f++) (*f)();
  exit(main(argc, argv, envp));
}
