/* GCC の C の単位 (libiberty・zlib・GMP) に現れる C の形の試験
 * (docs/stage020-cxx.md 2 章) */
int printf (const char *, ...);

/* 仮引数を名前だけで並べた関数 (K&R の形) */
int knr (a, s, p, n)
    int a;
    const char *s;
    int p[];
{
    return a * 100 + s[0] + p[1] * 10 + n;
}

static unsigned long update (sum, buf, len)
    unsigned long sum;
    const unsigned char *buf;
    unsigned len;
{
    while (len--)
        sum = sum * 31 + *buf++;
    return sum;
}

struct pair { short k; long long v; };

/* 可変長の配列 */
int vla (int n)
{
    int i, s = 0;
    struct pair a[n > 0 ? n : 1];
    char tail[n + 3];
    int fixed[4];
    for (i = 0; i < n; i++) {
        a[i].k = i;
        a[i].v = (long long) i << 33;
    }
    for (i = 0; i < n + 3; i++)
        tail[i] = 1;
    for (i = 0; i < 4; i++)
        fixed[i] = i;
    for (i = 0; i < n; i++)
        s += a[i].k + (int) (a[i].v >> 33);
    for (i = 0; i < n + 3; i++)
        s += tail[i] * 1000;
    return s + fixed[3];
}

/* カンマ式の右の配列 */
int comma (int n)
{
    static int t[3] = { 4, 5, 6 };
    int *p = (n++, t);
    return p[n];
}

int main ()
{
    int q[2];
    q[0] = 1;
    q[1] = 2;
    printf ("%d\n", knr (3, "A", q, 4));
    printf ("%lu\n", update (7UL, (const unsigned char *) "abc", 3u));
    printf ("%d %d %d\n", vla (0), vla (5), vla (100));
    printf ("%d\n", comma (1));
    return 0;
}
