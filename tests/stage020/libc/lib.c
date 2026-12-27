/* libc30 の試験: 文字列・数・書式・整列・時刻・非局所ジャンプ・終わり方
 * (docs/stage020-cxx.md 5 章)。期待はホストの libc で作るので，C89 と POSIX が
 * 決めている値だけを出す */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <setjmp.h>
#include <limits.h>
#include <float.h>
#include <math.h>
#include <time.h>
#include <ctype.h>
#include <strings.h>

static int sgn(int v) { return v < 0 ? -1 : v > 0; }

static void strings(void)
{
    char b[64], *p, *q;
    memset(b, 'x', sizeof b);
    printf("len %d %d\n", (int)strlen("hello"), (int)strnlen("hello", 3));
    strcpy(b, "abc");
    strcat(b, "def");
    strncat(b, "ghijk", 2);
    printf("%s %s\n", b, strcpy(b + 20, "tail"));
    strncpy(b, "xy", 6);
    printf("%d %d %d\n", b[1], b[2], b[5]);
    printf("cmp %d %d %d %d\n", sgn(strcmp("a", "b")), sgn(strcmp("b\xff", "b\x01")),
           sgn(strncmp("abc", "abd", 2)), sgn(memcmp("a\0c", "a\0b", 3)));
    printf("case %d %d\n", strcasecmp("HeLLo", "hEllO"), sgn(strncasecmp("abX", "aBy", 3)));
    printf("chr %s %s %d\n", strchr("a/b/c", '/'), strrchr("a/b/c", '/'), strchr("abc", 'z') == 0);
    printf("str %s %d %d\n", strstr("one two", "tw"), (int)strspn("aabbc", "ab"),
           (int)strcspn("hello, world", " ,"));
    printf("pbrk %s high %d\n", strpbrk("foo\xe3" "bar", "\xe3"), (int)strcspn("ab\xf0", "\xf0"));
    strcpy(b, ",a,,b;c");
    for (p = strtok(b, ",;"); p; p = strtok(0, ",;"))
        printf("[%s]", p);
    p = strdup("dup");
    q = strndup("dupdup", 4);
    printf(" %s %s\n", p, q);
    free(p);
    free(q);
    strcpy(b, "0123456789");
    memmove(b + 2, b, 6);
    printf("%s %d %s\n", b, isalnum('_') || !isxdigit('F'), (char *)memchr("abc", 'b', 3));
}

static void numbers(void)
{
    static const char *t[] = {
        "42", "-17", "0x1F", "077", "  +9z", "99999999999", "zz", "-0x80000000", "4294967295", "", 0
    };
    static const char *d[] = {
        "0.1", "-2.5e-3", "1e23", "9007199254740993", "0x1.8p3", "inf", "-Infinity", "nanx", ".5.",
        "1e400", "4.9e-324", "abc", "1e", "123456789012345678901234567890", 0
    };
    int i;
    char *e;
    for (i = 0; t[i]; i++) {
        long v = strtol(t[i], &e, 0);
        printf("%s: %d [%s] %u", t[i], (int)(v > INT_MAX ? INT_MAX : v < INT_MIN ? INT_MIN : v), e,
               (unsigned)strtoull(t[i], 0, 10));
        printf(" %lld\n", strtoll(t[i], 0, 16));
    }
    for (i = 0; d[i]; i++) {
        union { double d; unsigned long long u; } v;
        v.d = strtod(d[i], &e);
        printf("%s: %016llx [%s] %.9g\n", d[i], v.u, e, (double)strtof(d[i], 0));
    }
    printf("abs %d %ld %d\n", abs(-5), labs(-7L), atoi("12x"));
    {
        volatile long long a = 1234567890123456789LL, b = -987654321LL, c = 40000;
        volatile unsigned long long u = 0xfedcba9876543210ULL, w = 0x8000000000000001ULL;
        printf("%lld %lld %lld %lld\n", a / b, a % b, -a / c, -a % c);
        printf("%llu %llu %llu %llu\n", u / w, u % w, u / 3, u % 0x100000001ULL);
    }
}

static void formats(void)
{
    char b[80];
    int n, i;
    static const double v[] = { 0, 1, -1.5, 3.14159265358979, 1e10, 1.5e-7, 123456.789, 0.5, 2.5, 99.995 };
    printf("[%5d][%-5d][%05d][%+d][% d][%x][%#X][%o][%#o]\n", 42, 42, -42, 7, 7, 255, 255, 8, 8);
    printf("[%8.3s][%-8s][%c][%%][%.0s][%*d][%-*d]\n", "abcdef", "ab", 'z', "no", 6, 5, 4, 3);
    printf("[%lld][%llx][%hd][%u][%.5d]\n", -1234567890123LL, 0xabcdef0123ULL, 7, 4000000000u, 42);
    for (i = 0; i < 10; i++)
        printf("%g %e %f %.3g %10.2f|%-9.1e|%+.0f\n", v[i], v[i], v[i], v[i], v[i], v[i], v[i]);
    n = snprintf(b, 8, "%s-%d", "truncate", 9);
    printf("%d %s", n, b);
    n = sprintf(b, "%s%n", "", &i);
    printf(" %d\n", n);
}

static int bykey(const void *a, const void *b)
{
    return ((const int *)a)[0] / 10 - ((const int *)b)[0] / 10;
}

static void sorting(void)
{
    int a[500], i, k = 57, *p, bad = 0;
    unsigned s = 1;
    for (i = 0; i < 500; i++) {
        s = s * 1103515245 + 12345;
        a[i] = (int)(s >> 16) % 1000;
    }
    qsort(a, 500, sizeof a[0], bykey);
    for (i = 1; i < 500; i++)
        bad += a[i - 1] / 10 > a[i] / 10;
    for (i = 0; i < 500; i += 50)
        printf("%d ", a[i]);
    p = bsearch(&k, a, 500, sizeof a[0], bykey);
    printf("bad %d found %d\n", bad, p ? *p / 10 : -1);
}

static jmp_buf jb;
static void deep(int n)
{
    volatile char pad[100];
    pad[0] = (char)n;
    if (n == 0)
        longjmp(jb, 7);
    deep(n - 1);
    pad[1] = pad[0];
}

static void jumps(void)
{
    volatile int count = 0;
    int r = setjmp(jb);
    count++;
    if (r == 0)
        deep(20);
    printf("jmp %d %d", r, count);
    if (count < 3)
        longjmp(jb, 0);
    printf("\n");
}

static void times_(void)
{
    static const long t[] = { 0, 951782400L, 1709164800L, 1767225599L, -1, -1104494400L, 2147483647L };
    int i;
    for (i = 0; i < 7; i++) {
        time_t v = t[i];
        struct tm *m = gmtime(&v);
        printf("%d %d %s", m->tm_yday, m->tm_wday, asctime(m));
    }
}

static void maths(void)
{
    static const double v[] = { 1, 2, 10, 0.5, 1e-10, 1e10, 7.25, 0.9999, 1.0001, 3e-300 };
    int i, e;
    for (i = 0; i < 10; i++)
        printf("%.13g %.13g %.13g\n", log(v[i]), exp(-v[i] / 16), exp(log(v[i]) / 3));
    printf("%g", frexp(48.0, &e));
    printf(" %d %g %g\n", e, ldexp(0.75, 10), fabs(-2.5));
    printf("%d %d\n", exp(1e4) > DBL_MAX, exp(-1e4) == 0);
}

static void memory(void)
{
    char *p[200];
    int i, r, bad = 0;
    for (i = 0; i < 200; i++)
        p[i] = 0;
    for (r = 0; r < 5000; r++) {
        i = (r * 7919) % 200;
        if (p[i])
            bad += p[i][0] != (char)i || p[i][(i * 37) % 900] != (char)i;
        p[i] = realloc(p[i], (size_t)(i * 37) % 900 + 1 + (size_t)(r % 5) * 100);
        bad += ((unsigned long)p[i] & 7) != 0;
        p[i][0] = p[i][(i * 37) % 900] = (char)i;
    }
    for (i = 0; i < 200; i++)
        free(p[i]);
    printf("mem %d\n", bad);
}

static void bye1(void) { printf("bye 1\n"); }
static void bye2(void) { printf("bye 2\n"); }
static void bye3(void) { fprintf(stderr, ""); if (fflush(stdout) != 0) printf("flush\n"); }

int main(int argc, char **argv)
{
    printf("args %d %s\n", argc, argc > 1 ? argv[1] : "-");
    atexit(bye1);
    atexit(bye2);
    atexit(bye3);
    strings();
    numbers();
    formats();
    sorting();
    jumps();
    times_();
    maths();
    memory();
    exit(argc);
}
