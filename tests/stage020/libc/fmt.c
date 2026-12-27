/* printf の書式の試験: フラグ・幅・精度・変換の組を総当たりにし，変換とフラグごとの
 * 照合値を出す (docs/stage020-cxx.md 5 章) */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const char *const widths[] = { "", "1", "8", "13" };
static const char *const precs[] = { "", ".0", ".1", ".5", ".11" };
static const int ints[] = { 0, 1, -1, 42, 255, -40000, 2147483647, -2147483647 - 1 };
/* 整数の部分が 18 桁を超える %f は，libc30 が 18 桁で打ち切るので使わない */
static const double dbls[] = { 0.0, 1.0, -1.5, 0.1, 2.5, 123456.789, 1e-7, 1e15, 7654.25 };

static unsigned sum;
static int count;

static void add(const char *s)
{
    while (*s)
        sum = sum * 31 + (unsigned char)*s++;
    sum = sum * 31 + 10;
    count++;
}

static void one(const char *conv, const char *flags, const char *w, const char *p)
{
    char f[40], b[400];
    int i, c = conv[strlen(conv) - 1];
    sprintf(f, "%%%s%s%s%s", flags, w, p, conv);
    if (strchr("efgEG", c)) {
        for (i = 0; i < 9; i++) {
            sprintf(b, f, dbls[i]);
            add(b);
        }
    } else if (c == 's') {
        sprintf(b, f, "");
        add(b);
        sprintf(b, f, "abcdefgh");
        add(b);
    } else if (conv[0] == 'l') {
        for (i = 0; i < 8; i++) {
            sprintf(b, f, (long long)ints[i] * 4294967299LL);
            add(b);
        }
    } else {
        for (i = 0; i < 8; i++) {
            sprintf(b, f, ints[i]);
            add(b);
        }
    }
}

int main()
{
    static const char *const convs[] = {
        "d", "u", "o", "x", "X", "hd", "hu", "hx", "hhd", "hhu", "hhx",
        "lld", "llu", "llo", "llx", "llX", "e", "f", "g", "E", "G", "s", 0
    };
    static const char all[] = "-+ #0";
    int i, k, w, p;
    for (i = 0; convs[i]; i++) {
        int c = convs[i][strlen(convs[i]) - 1];
        for (k = 0; k < 32; k++) {
            char flags[8];
            int n = 0, b;
            for (b = 0; b < 5; b++)
                if (k >> b & 1)
                    flags[n++] = all[b];
            flags[n] = 0;
            /* 組合せの意味が決まっていないフラグは使わない */
            if ((k & 8) && strchr("dus", c))
                continue;
            if ((k & 16) && c == 's')
                continue;
            sum = 0;
            count = 0;
            for (w = 0; w < 4; w++)
                for (p = 0; p < 5; p++)
                    one(convs[i], flags, widths[w], precs[p]);
            printf("%-4s [%-5s] %d %08x\n", convs[i], flags, count, sum);
        }
    }
    printf("[%zu][%zx][%td][%jd]\n", (size_t)4000000000u, (size_t)255, (char *)0 + 5 - (char *)0, (intmax_t)-5000000000LL);
    printf("[%#x][%#llx][%#8x][%#o][%*d][%-*d][%.*s]\n", 0, 0LL, 0, 0, 6, 42, 6, 42, 2, "xyz");
    return 0;
}
