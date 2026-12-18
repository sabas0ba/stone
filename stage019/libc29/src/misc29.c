/* misc29.c --- 第 29 世代で足した関数 (環境に依らないもの)
 *
 * Linux の補助プログラム (scripts/ の HOSTCC で組むもの) が使う関数
 * (docs/stage019-linux.md 12.2)。getopt は gen_init_cpio と modpost，
 * strndup と strsep は modpost と file2alias が使う。
 */
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>

/* strndup (POSIX)。s の先頭から高々 n バイトを写し，NUL で終える */
char *strndup(char *s, size_t n)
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
char *strsep(char **sp, char *delim)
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

int getopt(int argc, char **argv, char *optstring)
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
void perror(char *s)
{
    if (s != NULL && s[0] != '\0') {
        fputs(s, stderr);
        fputs(": ", stderr);
    }
    fputs(strerror(errno), stderr);
    fputc('\n', stderr);
}
