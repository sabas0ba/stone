/* misc15.c --- 第 4 部で足した雑多な関数 (実測: docs/stage015-tcc.md 11 章)
 *
 * ここにあるのは tcc が参照するが libc14 に無かったもののうち，
 * 独立した実装で足りるものである。printf 系の拡張は stdio.c，
 * strto 系は stdlib.c の側に足した。
 */

#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <time.h>
#include <sys/time.h>

/* ---- 時刻 (時計が無いので固定値。固定点には好都合) ---- */

time_t time(time_t *t)
{
    if (t != NULL)
        *t = 0;
    return 0;
}

int gettimeofday(struct timeval *tv, void *tz)
{
    (void)tz;
    if (tv != NULL) {
        tv->tv_sec = 0;
        tv->tv_usec = 0;
    }
    return 0;
}

struct tm *localtime(const time_t *t)
{
    static struct tm tm0;
    (void)t;
    tm0.tm_mday = 1;            /* 1970-01-01 00:00:00 */
    tm0.tm_year = 70;
    return &tm0;
}

/* getenv は第 27 世代で posix/env.c へ移した。第 26 世代までは常に
 * NULL を返していた (カーネルが環境を渡さなかった) */

/* getcwd は第 16 世代で posix/sys.c へ移した。
 *
 * 第 15 世代までは**ここに「常に "/" を返す」偽物**があった。名前空間が
 * 平らでルート直下しか無かったので嘘にならなかったが，作業ディレクトリを
 * 持った途端に「今どこにいても / と答える」ようになる。台帳でいう bad
 * (黙って間違う) そのものなので，実体のある実装に差し替えた
 * (docs/stage016-os.md 7 章)。
 *
 * ここ (src/) は syscall を呼ばない純粋部なので，実体は環境部へ置く。 */

/* unlink / remove は第 17 世代で posix/sys.c へ移した。
 *
 * 第 16 世代までは**ここに「何もせず 0 を返す」偽物**があった。sfs に
 * 削除が無かったので嘘をつくしかなかったのだが，「消したと言ったのに
 * 消えていない」は台帳でいう bad である。第 4 部の 1 でカーネルに
 * unlinkat (35) を入れたので，実体のある実装に差し替えた
 * (docs/stage016-os.md 9.4)。
 *
 * ここ (src/) は syscall を呼ばない純粋部なので，実体は環境部へ置く。 */

int remove(const char *path)
{
    return unlink(path);
}

/* realpath は第 17 世代で posix/sys.c へ移した。
 *
 * 第 16 世代までは**ここに「複写するだけ」の偽物**があった。名前空間が
 * 平らでルート直下しか無かったので嘘にならなかったが，木と作業
 * ディレクトリを持った途端に嘘になる —— 相対経路がそのまま返り，
 * 別の場所から使うと別のファイルを指す。getcwd / open と同じ形の bad
 * である (docs/stage016-os.md 7.4 / 9.4)。
 *
 * 本物は作業ディレクトリを要るので，実体は環境部へ置く。 */

char *strdup(const char *s)
{
    size_t n = strlen(s) + 1;
    char *p = malloc(n);
    if (p != NULL)
        memcpy(p, s, n);
    return p;
}

/* errno.h の番号の説明。言葉は glibc と同じ (第 30 世代)。無い番号は数で返す */
char *strerror(int e)
{
    static const struct { int no; const char *s; } tab[] = {
        { 0, "Success" }, { EPERM, "Operation not permitted" },
        { ENOENT, "No such file or directory" }, { EINTR, "Interrupted system call" },
        { E2BIG, "Argument list too long" }, { ENOEXEC, "Exec format error" },
        { EBADF, "Bad file descriptor" }, { ENOMEM, "Cannot allocate memory" },
        { EACCES, "Permission denied" }, { EBUSY, "Device or resource busy" },
        { EEXIST, "File exists" }, { ENOTDIR, "Not a directory" },
        { EISDIR, "Is a directory" }, { EINVAL, "Invalid argument" },
        { EMFILE, "Too many open files" },
        { ENOTTY, "Inappropriate ioctl for device" },
        { ENOSPC, "No space left on device" }, { ESPIPE, "Illegal seek" },
        { ERANGE, "Numerical result out of range" },
        { ENAMETOOLONG, "File name too long" }, { ENOSYS, "Function not implemented" },
        { ENOTEMPTY, "Directory not empty" }, { -1, 0 }
    };
    static char buf[32];
    int i;
    for (i = 0; tab[i].s; i++)
        if (tab[i].no == e)
            return (char *)tab[i].s;
    sprintf(buf, "Unknown error %d", e);
    return buf;
}

/* ---- ldexp / fabs (math.h) ----
 *
 * d * 2^n は「2^n の bit の並びを組んで 1 回掛ける」。|n| <= 1023 の
 * 2^n は double で正確に表せるので，丸めは乗算の 1 回だけである。
 * 範囲の外は 2 回に分けて掛ける (途中で非正規化数を経由する)。 */

static double p2(int n)
{
    union { double d; unsigned long long u; } x;
    x.u = ((unsigned long long)(unsigned)(n + 1023)) << 52;
    return x.d;
}

double ldexp(double d, int n)
{
    while (n > 1023) {
        d = d * p2(1023);
        n = n - 1023;
    }
    while (n < -1022) {
        d = d * p2(-1022);
        n = n + 1022;
    }
    return d * p2(n);
}

double fabs(double d)
{
    union { double d; unsigned long long u; } x;
    x.d = d;
    x.u = x.u & 0x7fffffffffffffffULL;
    return x.d;
}

/* sscanf は第 29 世代で misc29.c へ移し，書式の全体を読めるようにした */
