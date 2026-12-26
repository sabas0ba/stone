/* ncc2 の試験: 浮動小数点の演算・比較・変換・初期化子・引数と戻り値
 * (docs/stage020-cxx.md 5 章)。値はビット列で出す */
int printf(const char *, ...);

typedef unsigned long long u64;

union d { double d; u64 u; };
union f { float f; unsigned u; };

static void pd(const char *s, double x)
{
    union d v;
    v.d = x;
    printf("%s %08x %08x\n", s, (unsigned)(v.u >> 32), (unsigned)v.u);
}

static void pf(const char *s, float x)
{
    union f v;
    v.f = x;
    printf("%s %08x\n", s, v.u);
}

struct s { char c; double d; float f; };

double gd = 1.5;
float gf = -0.1f;
double gi = 3;                  /* 整数の定数から */
int gn = (int)(2.9 * 3);        /* 定数の畳込み */
const double tab[] = { 1.0 / 3, -2e-310, 1e308 * 10, 0x1.8p-3, .5e1, 100. };
struct s gs = { 'x', 2.25, 1e-3f };
int garr[(int)(3.7)];

double dadd(double a, double b) { return a + b; }
float fmix(int a, float b, double c, char d) { return a * b + c - d; }
double many(int a, double b, int c, double d, float e, double f) { return a + b * c - d / e + f; }
long long toll(double x) { return x; }
unsigned long long toull(float x) { return x; }
unsigned tou(double x) { return x; }
short tosh(double x) { return x; }
struct s mk(double d, float f) { struct s r; r.c = 'q'; r.d = d; r.f = f; return r; }

static double va(int n, ...)
{
    __builtin_va_list ap;
    double s = 0;
    __builtin_va_start(ap, n);
    while (n--) {
        s += __builtin_va_arg(ap, int);
        s += __builtin_va_arg(ap, double);
    }
    __builtin_va_end(ap);
    return s;
}

static void cmp(double a, double b)
{
    float x = a, y = b;
    printf("cmp %d%d%d%d%d%d", a < b, a <= b, a > b, a >= b, a == b, a != b);
    printf(" %d%d%d%d%d%d", x < y, x <= y, x > y, x >= y, x == y, x != y);
    printf(" %d%d%d%d\n", !a, a && b, a || b, a ? 1 : 0);
}

int main(void)
{
    double zero = 0, a, b;
    float f;
    int i;
    double (*fp)(double, double) = dadd;
    struct s q;
    pd("gd", gd);
    pf("gf", gf);
    pd("gi", gi);
    printf("gn %d %d\n", gn, (int)(sizeof garr / sizeof garr[0]));
    for (i = 0; i < 6; i++)
        pd("tab", tab[i]);
    pd("gs", gs.d);
    pf("gs", gs.f);
    pd("add", dadd(0.1, 0.2));
    pd("fp", fp(1e16, 1));
    pf("fmix", fmix(3, 1.25f, 1e-9, 'a'));
    pd("many", many(1, 2.5, 3, 4.5, 0.7f, 1e-3));
    pd("va", va(4, 1, 0.5, 2, 0.25f, 3, 1e10, -4, -0.125));
    printf("toll %08x %08x\n", (unsigned)(toll(-1e15) >> 32), (unsigned)toll(-1e15));
    printf("toull %08x %08x\n", (unsigned)(toull(1e19f) >> 32), (unsigned)toull(1e19f));
    printf("tou %u tosh %d\n", tou(4e9), tosh(-1234.9));
    i = -7;
    pd("i", i);
    pd("u", 4000000000u);
    pd("ll", -1234567890123456789LL);
    pd("ull", 0xfffffffffffffc01ULL);
    pf("ullf", 0xffffff7fffffffffULL);
    pf("c", (signed char)-3);
    a = 3.5;
    pd("post", a++);
    pd("pre", --a);
    a += 1;
    a *= 1.1;
    a -= 0.25f;
    a /= 3;
    pd("op", a);
    i = 10;
    i *= 1.75;
    printf("iop %d\n", i);
    f = 1;
    f /= 3;
    pf("f/", f);
    f += 1e-9;
    pf("f+", f);
    pd("fd", f * 3);
    pd("neg", -a);
    pf("negf", -f);
    pd("neg0", -zero);
    pd("0-0", zero - zero);
    pd("inf", 1 / zero);
    pd("-inf", -1 / zero);
    b = zero / zero;
    printf("nan %d %d %d\n", b != b, b == b, !b);
    cmp(1, 2);
    cmp(2, 1);
    cmp(-1, -1);
    cmp(0.0, -zero);
    cmp(b, 1);
    cmp(1, b);
    cmp(b, b);
    cmp(-1 / zero, 1);
    q = mk(9.75, 0.5f);
    printf("mk %c ", q.c);
    pd("", q.d + q.f);
    a = i > 5 ? i : 0.5;
    pd("cond", a);
    a = 1;
    for (i = 0; i < 100; i++)
        a = a * 1.0000001 + 1.0 / (i + 1);
    pd("loop", a);
    if (zero || -zero)
        printf("bad\n");
    while (a > 1)
        a /= 2;
    pd("while", a);
    printf("bool %d %d\n", (_Bool)0.25, (_Bool)-0.0);
    pd("hex", 0x1.921fb54442d18p+1);
    pd("den", 4.9406564584124654e-324 * 3);
    return 0;
}
