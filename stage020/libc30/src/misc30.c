/* misc30.c --- GCC 7 の生成器が使う関数 (第 30 世代。docs/stage020-cxx.md 2 章)
 *
 * fscanf (gengtype・genhooks)，asprintf / vasprintf (libiberty)，
 * gmtime / ctime (libcpp・gengtype)，exp / log (genautomata)。
 */
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>

#undef putc
#undef getc
int putc(int c, FILE *f) { return fputc(c, f); }
int getc(FILE *f) { return fgetc(f); }

/* ---- fscanf ----
 *
 * 流れから 1 文字ずつ読む。押し戻せるのは 1 文字なので，数の前置き "0x" の
 * 後に 16 進の数字が無い形は，0 を読んだことにして x は失われる (C89 は
 * 照合の失敗とする形で，ふつうの入力には現れない)。
 * 変換は d i u x o c s [ n %，旗は *，幅，長さは h l ll。浮動小数点は持たない */

struct scan {
    FILE *f;
    int n;                      /* 読んだ文字の数 */
};

static int sget(struct scan *s)
{
    int c = fgetc(s->f);
    if (c != EOF)
        s->n++;
    return c;
}

static void sunget(struct scan *s, int c)
{
    if (c != EOF) {
        ungetc(c, s->f);
        s->n--;
    }
}

static int isws(int c) { return c == ' ' || (c >= '\t' && c <= '\r'); }

static int digit(int c, int base)
{
    int d = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : 99;
    return d < base ? d : -1;
}

static void setint(va_list *ap, int len, unsigned long long v)
{
    if (len == 2)
        *va_arg(*ap, unsigned long long *) = v;
    else if (len == -1)
        *va_arg(*ap, unsigned short *) = (unsigned short)v;
    else if (len == -2)
        *va_arg(*ap, unsigned char *) = (unsigned char)v;
    else
        *va_arg(*ap, unsigned *) = (unsigned)v;
}

static int vfscanf30(FILE *f, const char *fmt, va_list *ap)
{
    struct scan s;
    int conv = 0, c;
    s.f = f;
    s.n = 0;
    for (; *fmt; fmt++) {
        int skip = 0, width = 0, len = 0, got = 0;
        if (isws(*fmt)) {
            do
                c = sget(&s);
            while (isws(c));
            sunget(&s, c);
            continue;
        }
        if (*fmt != '%') {
            c = sget(&s);
            if (c == (unsigned char)*fmt)
                continue;
            sunget(&s, c);
            return c == EOF && conv == 0 ? EOF : conv;
        }
        fmt++;
        if (*fmt == '*') {
            skip = 1;
            fmt++;
        }
        while (*fmt >= '0' && *fmt <= '9')
            width = width * 10 + (*fmt++ - '0');
        for (;; fmt++) {
            if (*fmt == 'h')
                len--;
            else if (*fmt == 'l')
                len++;
            else
                break;
        }
        if (*fmt == 'n') {
            if (!skip)
                setint(ap, len, (unsigned long long)s.n);
            continue;
        }
        if (*fmt != 'c' && *fmt != '[') {
            do
                c = sget(&s);
            while (isws(c));
            sunget(&s, c);
        }
        if (*fmt == '%') {
            c = sget(&s);
            if (c == '%')
                continue;
            sunget(&s, c);
            return c == EOF && conv == 0 ? EOF : conv;
        }
        if (*fmt == 'c' || *fmt == 's' || *fmt == '[') {
            char set[256];
            char *d = skip ? 0 : va_arg(*ap, char *);
            int i, kind = *fmt;
            if (width == 0)
                width = kind == 'c' ? 1 : 0x7fffffff;
            if (kind == '[') {
                int neg = 0, first = 1, prev = -1;
                fmt++;
                if (*fmt == '^') {
                    neg = 1;
                    fmt++;
                }
                memset(set, neg, sizeof set);
                for (; *fmt && (first || *fmt != ']'); fmt++, first = 0) {
                    int lo = (unsigned char)*fmt;
                    if (lo == '-' && prev >= 0 && fmt[1] && fmt[1] != ']') {
                        fmt++;
                        for (i = prev; i <= (unsigned char)*fmt; i++)
                            set[i] = (char)!neg;
                        prev = -1;
                        continue;
                    }
                    set[lo] = (char)!neg;
                    prev = lo;
                }
                if (!*fmt)
                    return conv;
            }
            while (got < width) {
                c = sget(&s);
                if (c == EOF || (kind == 's' && isws(c)) || (kind == '[' && !set[c])) {
                    sunget(&s, c);
                    break;
                }
                if (d)
                    d[got] = (char)c;
                got++;
            }
            if (got == 0 || (kind == 'c' && got < width))
                return c == EOF && conv == 0 ? EOF : conv;
            if (d && kind != 'c')
                d[got] = 0;
        } else {
            unsigned long long v = 0;
            int neg = 0, base = *fmt == 'x' || *fmt == 'X' ? 16 : *fmt == 'o' ? 8 : *fmt == 'i' ? 0 : 10;
            int d;
            if (!strchr("diuxXo", *fmt))
                return conv;
            if (width == 0)
                width = 0x7fffffff;
            c = sget(&s);
            if (c == EOF)
                return conv ? conv : EOF;
            if ((c == '+' || c == '-') && width > 1) {
                neg = c == '-';
                c = sget(&s);
                width--;
            }
            if (c == '0' && (base == 0 || base == 16)) {
                got = 1;
                width--;
                c = width > 0 ? sget(&s) : EOF;
                if (width > 1 && (c | 32) == 'x') {
                    base = 16;
                    width--;
                    c = sget(&s);
                } else if (base == 0)
                    base = 8;
            }
            if (base == 0)
                base = 10;
            while (width > 0 && (d = digit(c, base)) >= 0) {
                v = v * (unsigned)base + (unsigned)d;
                got = 1;
                width--;
                c = width > 0 ? sget(&s) : EOF;
            }
            sunget(&s, c);
            if (!got)
                return conv;
            if (!skip)
                setint(ap, len, neg ? 0 - v : v);
        }
        if (!skip)
            conv++;
    }
    return conv;
}

int fscanf(FILE *f, const char *fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vfscanf30(f, fmt, &ap);
    va_end(ap);
    return n;
}

/* ---- asprintf ---- */

int vasprintf(char **sp, const char *fmt, va_list ap)
{
    va_list cp;
    int n;
    va_copy(cp, ap);
    n = vsnprintf(0, 0, fmt, cp);
    va_end(cp);
    *sp = (char *)malloc((size_t)n + 1);
    if (*sp == 0)
        return -1;
    return vsnprintf(*sp, (size_t)n + 1, fmt, ap);
}

int asprintf(char **sp, const char *fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vasprintf(sp, fmt, ap);
    va_end(ap);
    return n;
}

/* ---- 時刻 ---- */

/* 西暦の暦。t は 1970 年からの秒 (32 bit) */
struct tm *gmtime(const time_t *t)
{
    static struct tm r;
    static const short cum[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    long day = *t / 86400, sec = *t % 86400;
    int y = 1970, leap, m;
    if (sec < 0) {
        sec += 86400;
        day--;
    }
    r.tm_hour = (int)(sec / 3600);
    r.tm_min = (int)(sec / 60 % 60);
    r.tm_sec = (int)(sec % 60);
    r.tm_wday = (int)((day % 7 + 11) % 7);      /* 1970-01-01 は木曜 */
    for (;;) {
        leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
        if (day < 0) {
            y--;
            leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
            day += 365 + leap;
        } else if (day >= 365 + leap) {
            day -= 365 + leap;
            y++;
        } else
            break;
    }
    r.tm_year = y - 1900;
    r.tm_yday = (int)day;
    for (m = 11; day < cum[m] + (leap && m > 1); m--)
        ;
    r.tm_mon = m;
    r.tm_mday = (int)(day - cum[m] - (leap && m > 1)) + 1;
    r.tm_isdst = 0;
    return &r;
}

char *ctime(const time_t *t)
{
    return asctime(gmtime(t));
}

/* ---- 指数と対数 ---- */

/* ln 2 を，上位 32 bit ほどの値と残りに分ける。整数を掛けても上位の側に
 * 丸めが起きない */
#define LN2HI 6.93147180369123816490e-01
#define LN2LO 1.90821492927058770002e-10

/* x = k ln 2 + r，|r| <= ln 2 / 2 とし，r の級数を 2^k 倍する */
double exp(double x)
{
    double r, t, s;
    int k, i;
    if (x != x)
        return x;
    if (x > 709.782712893383973096)
        return HUGE_VAL;
    if (x < -745.133219101941108420)
        return 0;
    k = (int)(x / (LN2HI + LN2LO) + (x < 0 ? -0.5 : 0.5));
    r = (x - k * LN2HI) - k * LN2LO;
    s = 0;
    t = 1;
    for (i = 1; i < 18; i++) {
        t = t * r / i;
        s += t;
    }
    return ldexp(1 + s, k);
}

/* x = m 2^k，m は sqrt(1/2) から sqrt(2)。
 * ln m = 2 atanh(f)，f = (m - 1) / (m + 1) の級数を小さい項から足す */
double log(double x)
{
    double m, f, z, s;
    int k, i;
    if (x != x || x == HUGE_VAL)
        return x;
    if (x == 0)
        return -HUGE_VAL;
    if (x < 0)
        return (x - x) / 0.0;
    m = frexp(x, &k);
    if (m < 0.70710678118654752440) {
        m *= 2;
        k--;
    }
    f = (m - 1) / (m + 1);
    z = f * f;
    s = 0;
    for (i = 21; i >= 3; i -= 2)
        s = (s + 1.0 / i) * z;
    return k * LN2HI + (2 * f + (2 * f * s + k * LN2LO));
}
