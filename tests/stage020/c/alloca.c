/* ncc2 の試験: __builtin_alloca (docs/stage020-cxx.md 5 章) */
int printf(const char *, ...);

static int many(int a, int b, int c, int d, int e, int f, int g, int h, int i, int j, double k)
{
    return a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6 + g * 7 + h * 8 + i * 9 + j * 10 + (int)k;
}

static unsigned fill(int n)
{
    char *p[8], *big = __builtin_alloca(3000);
    int i, k;
    unsigned s = 0;
    for (i = 0; i < 8; i++) {
        p[i] = __builtin_alloca(n * i + 1);
        s |= (unsigned)(unsigned long)p[i] & 15;
        for (k = 0; k <= n * i; k++)
            p[i][k] = (char)(i * 16 + k);
        /* スタック引数の領域が alloca の領域に重ならないこと */
        s += (unsigned)many(1, 2, 3, 4, 5, 6, 7, 8, 9, 10 + i, 0.5 + i) * 256;
    }
    for (i = 0; i < 3000; i++)
        big[i] = (char)i;
    for (i = 0; i < 8; i++)
        for (k = 0; k <= n * i; k++)
            s = s * 31 + (unsigned char)p[i][k];
    return s;
}

int main(void)
{
    int i;
    unsigned s = 0;
    for (i = 0; i < 1000; i++)          /* 出口で戻らなければ溢れる */
        s += fill(i % 40);
    printf("%u %u %u\n", fill(0), fill(17), s);
    return 0;
}
