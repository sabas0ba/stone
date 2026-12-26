/* sfdec1.h の数の読みをホストの strtod / strtof と突き合わせる
 * (docs/stage020-cxx.md 5 章)。 sfdechost [<組の数>] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef long long i64;
typedef unsigned long long u64;

#include "sf1.h"
#include "sfdec1.h"

float strtof(const char *, char **);

static long bad, count;

static void one(const char *s)
{
    const char *e;
    char *he;
    double d = strtod(s, &he);
    float f = strtof(s, 0);
    u64 w, g = sf_parse(s, &e, 1);
    unsigned int wf;
    memcpy(&w, &d, 8);
    count++;
    if ((g != w || e != he) && bad++ < 20)
        printf("%s: %016llx / host %016llx\n", s, g, w);
    g = sf_parse(s, 0, 0);
    memcpy(&wf, &f, 4);
    if (g != wf && bad++ < 20)
        printf("%s (f): %08llx / host %08x\n", s, g, wf);
}

static u64 seed = 88172645463325252ULL;
static u64 rnd(void)
{
    seed ^= seed << 13;
    seed ^= seed >> 7;
    seed ^= seed << 17;
    return seed;
}

int main(int argc, char **argv)
{
    static const char *t[] = {
        "0", "0.0", ".5", "1.", "1", "0.1", "3.14159265358979323846", "1e10", "1e22", "1e23",
        "1.7976931348623157e308", "1.7976931348623159e308", "2.2250738585072014e-308",
        "2.2250738585072011e-308", "4.9406564584124654e-324", "2.4703282292062327e-324",
        "2.4703282292062328e-324", "1e-400", "1e400", "1e-99999", "9007199254740993",
        "9007199254740992.99999999999999999999", "3.4028235677973366e38", "3.4028235e38",
        "1.4012984643e-45", "0x1p3", "0x1.8p1", "0x.8p-3", "0x1.fffffffffffff8p0",
        "0x1.fffffffffffff7ffffffp0", "0x123456789abcdef123p-20", "0x1p-1074", "0x1p-1075",
        "0x1.8p-1075", "0x1p1024", "0x1.fffffep127", "0x1.ffffffp127", "1e", "1e+", "12abc", 0
    };
    char b[1200];
    long n = argc > 1 ? atol(argv[1]) : 100000, i;
    int k;
    for (i = 0; t[i]; i++)
        one(t[i]);
    /* 長い桁: 2^53 + 1 のちょうど中間とその前後 */
    strcpy(b, "9007199254740993.");
    for (k = 0; k < 1000; k++)
        strcat(b, "0");
    one(b);
    strcat(b, "1");
    one(b);
    for (i = 0; i < n; i++) {
        u64 r = rnd();
        double d;
        memcpy(&d, &r, 8);
        if (d != d || d - d != 0)
            continue;
        if (d < 0)
            d = -d;
        sprintf(b, "%.*e", (int)(rnd() % 20), d);
        one(b);
        sprintf(b, "%llu.%06llue%d", rnd() >> (rnd() & 63), rnd() % 1000000, (int)(rnd() % 80) - 40);
        one(b);
    }
    printf("compared %ld, different %ld\n", count, bad);
    return bad != 0;
}
