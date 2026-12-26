/* misc29.c --- 第 29 世代で足した関数 (環境に依らないもの)
 *
 * Linux の補助プログラム (scripts/ の HOSTCC で組むもの) が使う関数
 * (docs/stage019-linux.md 12.2)。getopt は gen_init_cpio と modpost，
 * strndup と strsep は modpost と file2alias，vprintf は fixdep，sscanf の
 * 書式 (%s %o %u %c など) は gen_init_cpio が使う。
 */
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <stdarg.h>

/* strndup (POSIX)。s の先頭から高々 n バイトを写し，NUL で終える */
char *strndup(const char *s, size_t n)
{
    size_t k = 0;
    char *p;
    while (k < n && s[k] != '\0')
        k++;
    p = malloc(k + 1);
    if (p == NULL)
        return NULL;
    memcpy(p, s, k);
    p[k] = '\0';
    return p;
}

/* strsep (BSD)。*sp の先頭から delim のどれかの文字までを切り出し，その
 * 文字を NUL にして *sp を次へ進める。区切りが無ければ *sp を NULL にする */
char *strsep(char **sp, const char *delim)
{
    char *s = *sp;
    char *p;
    if (s == NULL)
        return NULL;
    for (p = s; *p != '\0'; p++) {
        if (strchr(delim, *p) != NULL) {
            *p = '\0';
            *sp = p + 1;
            return s;
        }
    }
    *sp = NULL;
    return s;
}

/* getopt (POSIX)。optstring の文字の後の ':' は引数を取る印。
 *
 *   - 選択肢でない引数 ("-" だけのもの，"-" で始まらないもの) か "--" で
 *     止まる (並べ替えはしない)。"--" は読み飛ばす
 *   - 知らない文字と引数の無い選択肢は '?' を返す。optstring が ':' で
 *     始まれば引数の無い選択肢は ':' を返し，どちらも標準エラーに書かない
 *   - 引数は同じ語の残り ("-ofile") か次の語 ("-o file") */
char *optarg;
int optind = 1;
int opterr = 1;
int optopt;
static int optpos = 1;

int getopt(int argc, char **argv, const char *optstring)
{
    char *a;
    char *o;
    int c;
    int quiet = optstring[0] == ':';
    optarg = NULL;
    if (optind >= argc)
        return -1;
    a = argv[optind];
    if (optpos == 1) {
        if (a[0] != '-' || a[1] == '\0')
            return -1;
        if (a[1] == '-' && a[2] == '\0') {
            optind++;
            return -1;
        }
    }
    c = a[optpos];
    optopt = c;
    o = c == ':' ? NULL : strchr(optstring, c);
    if (o == NULL) {
        if (opterr && !quiet)
            fprintf(stderr, "%s: illegal option -- %c\n", argv[0], c);
        if (a[++optpos] == '\0') {
            optind++;
            optpos = 1;
        }
        return '?';
    }
    if (o[1] != ':') {
        if (a[++optpos] == '\0') {
            optind++;
            optpos = 1;
        }
        return c;
    }
    if (a[optpos + 1] != '\0') {
        optarg = a + optpos + 1;
        optind++;
        optpos = 1;
        return c;
    }
    optind++;
    optpos = 1;
    if (optind >= argc) {
        if (quiet)
            return ':';
        if (opterr)
            fprintf(stderr, "%s: option requires an argument -- %c\n",
                    argv[0], c);
        return '?';
    }
    optarg = argv[optind++];
    return c;
}

/* perror (C89 7.9.10.4)。s が空でなければ "s: " を前に付ける */
void perror(const char *s)
{
    if (s != NULL && s[0] != '\0') {
        fputs(s, stderr);
        fputs(": ", stderr);
    }
    fputs(strerror(errno), stderr);
    fputc('\n', stderr);
}

/* vprintf (C89 7.9.6.8)。fixdep が使う */
int vprintf(const char *fmt, va_list ap)
{
    return vfprintf(stdout, fmt, ap);
}

/* ---- sscanf (C89 7.9.6.2 の書式) ----
 *
 * 変換は d i u o x X s c n % と [...]。'*' (代入しない)，幅，長さの
 * h l (L は無視) を読む。空白の指示は入力の空白をいくつでも読み飛ばす。
 * 最初の変換の前に入力が尽きれば EOF，それ以外は代入した数を返す。 */

static int sc_space(int c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\v' || c == '\f' || c == '\r';
}

static int sc_digit(int c, int base)
{
    int v;
    if (c >= '0' && c <= '9')
        v = c - '0';
    else if (c >= 'a' && c <= 'z')
        v = c - 'a' + 10;
    else if (c >= 'A' && c <= 'Z')
        v = c - 'A' + 10;
    else
        return -1;
    return v < base ? v : -1;
}

/* [ の後の集合を読み，set に印を付ける。] の次を返す。閉じなければ 0 */
static char *sc_set(char *f, char *set)
{
    int neg = 0, i, prev = -1;
    if (*f == '^') {
        neg = 1;
        f++;
    }
    for (i = 0; i < 256; i++)
        set[i] = 0;
    if (*f == ']') {
        set[']'] = 1;
        prev = ']';
        f++;
    }
    while (*f != ']') {
        int c = (unsigned char)*f;
        if (c == 0)
            return 0;
        if (c == '-' && prev >= 0 && f[1] != ']' && f[1] != 0) {
            int hi = (unsigned char)f[1];
            for (i = prev; i <= hi; i++)
                set[i] = 1;
            prev = -1;
            f += 2;
            continue;
        }
        set[c] = 1;
        prev = c;
        f++;
    }
    if (neg)
        for (i = 0; i < 256; i++)
            set[i] = !set[i];
    set[0] = 0;
    return f + 1;
}

int vsscanf(const char *s, const char *fmt, va_list ap)
{
    char *p = (char *)s;
    char *f = (char *)fmt;
    int n = 0;
    int conv = 0;
    static char set[256];

    while (*f != '\0') {
        int skip = 0, width = 0, len = 0, c;
        if (sc_space((unsigned char)*f)) {
            while (sc_space((unsigned char)*f))
                f++;
            while (sc_space((unsigned char)*p))
                p++;
            continue;
        }
        if (*f != '%') {
            if (*p == '\0')
                goto input_fail;
            if (*p != *f)
                break;
            p++;
            f++;
            continue;
        }
        f++;
        if (*f == '%') {
            while (sc_space((unsigned char)*p))
                p++;
            if (*p == '\0')
                goto input_fail;
            if (*p != '%')
                break;
            p++;
            f++;
            continue;
        }
        if (*f == '*') {
            skip = 1;
            f++;
        }
        while (*f >= '0' && *f <= '9')
            width = width * 10 + (*f++ - '0');
        if (*f == 'h') {
            len = 'h';
            f++;
        } else if (*f == 'l') {
            len = 'l';
            f++;
        } else if (*f == 'L') {
            f++;
        }
        c = *f++;
        if (c == 'n') {
            if (!skip) {
                if (len == 'h')
                    *va_arg(ap, short *) = (short)(p - s);
                else if (len == 'l')
                    *va_arg(ap, long *) = (long)(p - s);
                else
                    *va_arg(ap, int *) = (int)(p - s);
            }
            continue;
        }
        if (c != 'c' && c != '[')
            while (sc_space((unsigned char)*p))
                p++;
        if (*p == '\0')
            goto input_fail;
        if (c == 'd' || c == 'i' || c == 'u' || c == 'o' || c == 'x' || c == 'X') {
            int base = c == 'o' ? 8 : (c == 'x' || c == 'X') ? 16 : (c == 'i' ? 0 : 10);
            int neg = 0, got = 0, k = 0;
            unsigned long v = 0;
            if (width == 0)
                width = -1;
            if ((*p == '-' || *p == '+') && width != 0) {
                neg = *p == '-';
                p++;
                k++;
            }
            if ((base == 0 || base == 16) && *p == '0' && (k + 1 < width || width < 0)
                && (p[1] == 'x' || p[1] == 'X') && sc_digit((unsigned char)p[2], 16) >= 0
                && (k + 2 < width || width < 0)) {
                base = 16;
                p += 2;
                k += 2;
            } else if (base == 0) {
                base = *p == '0' ? 8 : 10;
            }
            while ((width < 0 || k < width) && sc_digit((unsigned char)*p, base) >= 0) {
                v = v * (unsigned long)base + (unsigned long)sc_digit((unsigned char)*p, base);
                p++;
                k++;
                got = 1;
            }
            if (!got)
                break;
            if (neg)
                v = 0 - v;
            if (!skip) {
                if (len == 'h')
                    *va_arg(ap, short *) = (short)v;
                else if (len == 'l')
                    *va_arg(ap, long *) = (long)v;
                else
                    *va_arg(ap, int *) = (int)v;
                n++;
            }
            conv = 1;
        } else if (c == 's') {
            char *d = skip ? 0 : va_arg(ap, char *);
            int k = 0;
            while (*p != '\0' && !sc_space((unsigned char)*p) && (width == 0 || k < width)) {
                if (d)
                    *d++ = *p;
                p++;
                k++;
            }
            if (d) {
                *d = '\0';
                n++;
            }
            conv = 1;
        } else if (c == 'c') {
            char *d = skip ? 0 : va_arg(ap, char *);
            int k = 0;
            if (width == 0)
                width = 1;
            while (k < width) {
                if (*p == '\0')
                    break;
                if (d)
                    *d++ = *p;
                p++;
                k++;
            }
            if (k < width)
                goto input_fail;
            if (d)
                n++;
            conv = 1;
        } else if (c == '[') {
            char *d = skip ? 0 : va_arg(ap, char *);
            int k = 0;
            f = sc_set(f, set);
            if (f == 0)
                break;
            while (*p != '\0' && set[(unsigned char)*p] && (width == 0 || k < width)) {
                if (d)
                    *d++ = *p;
                p++;
                k++;
            }
            if (k == 0)
                break;
            if (d) {
                *d = '\0';
                n++;
            }
            conv = 1;
        } else {
            break;
        }
    }
    return n;
input_fail:
    return conv || n ? n : EOF;
}

int sscanf(const char *s, const char *fmt, ...)
{
    va_list ap;
    int r;
    va_start(ap, fmt);
    r = vsscanf(s, fmt, ap);
    va_end(ap);
    return r;
}
