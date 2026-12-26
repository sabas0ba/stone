/* getopt.c --- 命令行の選択肢の読み取り (第 29 世代。libc30 で misc29.c から
 * 分けた)
 *
 * GCC の libiberty は同じ名前の getopt を持つ。独立した部品にしておけば，
 * そちらが先に結合された時に，この部品は書庫から引き込まれない。
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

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
