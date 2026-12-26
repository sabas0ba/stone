/* sfdec1.h --- 数の字句を binary32 / binary64 のビット列にする
 * (docs/stage020-cxx.md 2 章)
 *
 * 10 進は多倍長の整数の割り算で，16 進はそのまま，正しく丸めた値にする。
 * sf1.h の後に取り込む。
 */

#define SFD_WORDS 420                   /* 32 bit の語。10^1200 が収まる */

struct sfbig {
    int n;
    unsigned int w[SFD_WORDS];
};

/* b = b * m + a */
static void sfd_muladd(struct sfbig *b, unsigned int m, unsigned int a)
{
    u64 c = a;
    int i;
    for (i = 0; i < b->n; i++) {
        c += (u64)b->w[i] * m;
        b->w[i] = (unsigned int)(c & 0xffffffffU);
        c >>= 32;
    }
    if (c && b->n < SFD_WORDS)
        b->w[b->n++] = (unsigned int)c;
}

static int sfd_bits(struct sfbig *b)
{
    int k = 0;
    unsigned int t;
    if (b->n == 0)
        return 0;
    for (t = b->w[b->n - 1]; t; t >>= 1)
        k++;
    return (b->n - 1) * 32 + k;
}

static void sfd_shl(struct sfbig *b, int s)
{
    int ws = s / 32, bs = s % 32, i;
    if (b->n == 0 || s <= 0)
        return;
    if (bs)
        sfd_muladd(b, (unsigned int)1 << bs, 0);
    if (ws) {
        for (i = b->n - 1; i >= 0; i--)
            b->w[i + ws] = b->w[i];
        for (i = 0; i < ws; i++)
            b->w[i] = 0;
        b->n += ws;
    }
}

/* a >= b なら引いて 1 */
static int sfd_cmpsub(struct sfbig *a, struct sfbig *b)
{
    int i;
    u64 br = 0;
    if (a->n < b->n)
        return 0;
    if (a->n == b->n) {
        for (i = a->n - 1; i >= 0 && a->w[i] == b->w[i]; i--)
            ;
        if (i >= 0 && a->w[i] < b->w[i])
            return 0;
    }
    for (i = 0; i < a->n; i++) {
        u64 y = (i < b->n ? b->w[i] : 0) + br;
        br = a->w[i] < y;
        a->w[i] = (unsigned int)((a->w[i] - y) & 0xffffffffU);
    }
    while (a->n > 0 && a->w[a->n - 1] == 0)
        a->n--;
    return 1;
}

static int sfd_hex(int c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

/* s を符号なしの数として読む。end に読み終えた位置を返す。10 進の数字は
 * 900 桁まで正確に使い，その先は 0 でないものがあるかだけを見る */
static u64 sf_parse(const char *s, const char **end, int fmt)
{
    static struct sfbig num, den;
    struct sfn x;
    int hex = 0, dot = 0, nd = 0, sticky = 0, any = 0, c, i, sh;
    long e10 = 0, ex = 0;
    x.sign = 0;
    x.exp = 0;
    x.m = 0;
    num.n = 0;
    den.n = 1;
    den.w[0] = 1;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        hex = 1;
        s += 2;
    }
    for (;; s++) {
        c = sfd_hex((unsigned char)*s);
        if (*s == '.' && !dot) {
            dot = 1;
            continue;
        }
        if (c < 0 || (!hex && c > 9))
            break;
        any = 1;
        if (hex) {
            if (x.m >> 58) {
                sticky |= c != 0;
                e10 += dot ? 0 : 4;
            } else {
                x.m = x.m << 4 | (u64)c;
                e10 -= dot ? 4 : 0;
            }
            continue;
        }
        if (nd >= 900) {
            sticky |= c != 0;
            e10 += dot ? 0 : 1;
            continue;
        }
        if (nd > 0 || c != 0)
            nd++;
        sfd_muladd(&num, 10, (unsigned int)c);
        e10 -= dot ? 1 : 0;
    }
    if (any && (hex ? (*s == 'p' || *s == 'P') : (*s == 'e' || *s == 'E'))) {
        const char *q = s + 1;
        int neg = 0;
        if (*q == '+' || *q == '-')
            neg = *q++ == '-';
        if (*q >= '0' && *q <= '9') {
            for (; *q >= '0' && *q <= '9'; q++)
                if (ex < 100000)
                    ex = ex * 10 + (*q - '0');
            s = q;
            e10 += neg ? -ex : ex;
        }
    }
    if (end)
        *end = s;
    if (hex) {
        x.cls = x.m ? SF_FIN : SF_ZERO;
        if (x.m) {
            if (e10 > 100000)
                e10 = 100000;
            if (e10 < -100000)
                e10 = -100000;
            x.exp = 62 + (int)e10;
            sf_norm(&x);
            x.m |= (u64)sticky;
        }
        return sf_pack(x, fmt);
    }
    if (num.n == 0) {
        x.cls = SF_ZERO;
        return sf_pack(x, fmt);
    }
    if (nd + e10 > 400) {
        x.cls = SF_INF;
        return sf_pack(x, fmt);
    }
    if (nd + e10 < -400) {
        x.cls = SF_ZERO;
        return sf_pack(x, fmt);
    }
    /* 桁を捨てた時は，下に 1 桁足して 0 でないことを残す */
    if (sticky) {
        sfd_muladd(&num, 10, 1);
        e10--;
    }
    for (; e10 > 0; e10--)
        sfd_muladd(&num, 10, 0);
    for (; e10 < 0; e10++)
        sfd_muladd(&den, 10, 0);
    /* 商が 2^61 以上 2^63 未満になるようにずらして割る */
    sh = 62 - (sfd_bits(&num) - sfd_bits(&den));
    if (sh > 0)
        sfd_shl(&num, sh);
    else
        sfd_shl(&den, -sh);
    /* den を 2^62 倍し，1 ビットずつ下ろす代わりに，余りを倍にしていく */
    sfd_shl(&den, 62);
    for (i = 0; i < 63; i++) {
        x.m = x.m << 1 | (u64)sfd_cmpsub(&num, &den);
        sfd_muladd(&num, 2, 0);
    }
    x.exp = 62 - sh;
    x.cls = SF_FIN;
    sf_norm(&x);
    x.m |= num.n != 0;
    return sf_pack(x, fmt);
}
