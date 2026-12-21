/* l29x.c --- libc29 で足した関数の検査 (docs/stage019-linux.md 12 章)
 *
 * 結果を標準出力に 1 行ずつ書く。期待は tests/stage019/test.sh にある。
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <stdbool.h>
#include <sys/stat.h>

int main(int argc, char **argv)
{
    char buf[32];
    char *p;
    char *t;
    char *n;
    bool b = true;
    int c;
    static char *av[] = { "prog", "-ab", "-o", "out", "-cfoo", "-x", "-",
                          "rest", NULL };
    static char *av2[] = { "prog", "-a", "--", "-b", NULL };
    static char *av3[] = { "prog", "-o", NULL };
    (void)argc;
    (void)argv;

    n = strndup("abcdef", 3);
    printf("strndup %s %d\n", n, (int)strlen(n));
    free(n);
    n = strndup("ab", 10);
    printf("strndup %s\n", n);
    free(n);

    strcpy(buf, "a,b;;c");
    p = buf;
    while ((t = strsep(&p, ",;")) != NULL)
        printf("strsep [%s]\n", t);

    printf("stat %o %o %o %o %o %d\n", S_IFIFO, S_IFCHR, S_IFBLK, S_IFLNK,
           S_IFSOCK, (int)b);

    opterr = 0;
    while ((c = getopt(8, av, "abo:c:")) != -1)
        printf("getopt %c %s\n", c, optarg ? optarg : "-");
    printf("optind %d %s\n", optind, av[optind]);

    optind = 1;
    while ((c = getopt(4, av2, "ab")) != -1)
        printf("getopt2 %c\n", c);
    printf("optind2 %d %s\n", optind, av2[optind]);

    optind = 1;
    c = getopt(2, av3, ":o:");
    printf("getopt3 %c %c\n", c, optopt);

    errno = 2;
    perror("perror");
    perror(NULL);
    return 0;
}
