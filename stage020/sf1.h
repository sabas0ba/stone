/* sf1.h --- 整数だけで計算する IEEE 754 の binary32 / binary64
 * (docs/stage020-cxx.md 2 章)
 *
 * ncc2 の定数の畳込みと，実行時の libsf1.c の両方がこのファイルを取り込む。
 * 同じ規則を 2 か所に書かないためである。値はビット列を u64 に入れて持ち，
 * 形式は fmt (0 は binary32，1 は binary64) で渡す。
 *
 * 丸めは最も近い偶数だけを持つ。例外の旗は持たない。NaN は入力に依らず
 * RISC-V の正準の NaN (符号は正，仮数の最上位だけが 1) にする。整数への
 * 変換で範囲を超える値は，RISC-V の命令と同じく端の値にする。
 *
 * 取り込む側が i64 (long long) と u64 (unsigned long long) を定義しておく。
 */

#define SF_ZERO 0
#define SF_FIN 1
#define SF_INF 2
#define SF_NAN 3

/* 有限の値は m * 2^(exp - 62)。m は 2^62 以上 2^63 未満 */
struct sfn {
    int cls;
    int sign;
    int exp;
    u64 m;
};

/* 右へずらし，落ちたビットがあれば最下位を 1 にする */
static u64 sf_jam(u64 m, int n)
{
    if (n <= 0)
        return m;
    if (n > 63)
        return m != 0;
    return (m >> n) | ((m & (((u64)1 << n) - 1)) != 0);
}

/* m (0 でない) を正規の位置に揃える */
static void sf_norm(struct sfn *x)
{
    if (x->m >> 63) {
        x->m = sf_jam(x->m, 1);
        x->exp++;
    }
    while (!((x->m >> 62) & 1)) {
        x->m <<= 1;
        x->exp--;
    }
}

static struct sfn sf_unpack(u64 b, int fmt)
{
    struct sfn x;
    int p = fmt ? 52 : 23, emax = fmt ? 2047 : 255, bias = fmt ? 1023 : 127, e;
    u64 f = b & (((u64)1 << p) - 1);
    x.sign = (int)((b >> (fmt ? 63 : 31)) & 1);
    e = (int)((b >> p) & (u64)emax);
    x.exp = 0;
    x.m = 0;
    if (e == emax) {
        x.cls = f ? SF_NAN : SF_INF;
        return x;
    }
    if (e == 0 && f == 0) {
        x.cls = SF_ZERO;
        return x;
    }
    x.cls = SF_FIN;
    if (e == 0)
        e = 1;                          /* 非正規化数 */
    else
        f |= (u64)1 << p;
    x.exp = e - bias;
    x.m = f << (62 - p);
    sf_norm(&x);
    return x;
}

static u64 sf_pack(struct sfn x, int fmt)
{
    int p = fmt ? 52 : 23, emax = fmt ? 2047 : 255, bias = fmt ? 1023 : 127;
    int e, sh;
    u64 s = (u64)x.sign << (fmt ? 63 : 31), q, rem, half;
    u64 inf = (u64)emax << p;
    if (x.cls == SF_NAN)
        return inf | ((u64)1 << (p - 1));
    if (x.cls == SF_INF)
        return s | inf;
    if (x.cls == SF_ZERO)
        return s;
    e = x.exp + bias;
    if (e >= emax)
        return s | inf;
    sh = 62 - p;
    if (e < 1) {                        /* 非正規化数になる */
        sh += 1 - e;
        e = 1;
        if (sh > 63) {
            x.m = 1;                    /* 0 に丸まる */
            sh = 63;
        }
    }
    q = x.m >> sh;
    rem = x.m & (((u64)1 << sh) - 1);
    half = (u64)1 << (sh - 1);
    if (rem > half || (rem == half && (q & 1)))
        q++;
    /* q は隠れた 1 を含む。桁上がりは指数部へそのまま入り，最大を超えれば
     * 無限大のビット列になる */
    return s | (((u64)(e - 1) << p) + q);
}

static u64 sf_add(u64 a, u64 b, int fmt)
{
    struct sfn x = sf_unpack(a, fmt), y = sf_unpack(b, fmt), t;
    if (x.cls == SF_NAN || y.cls == SF_NAN
        || (x.cls == SF_INF && y.cls == SF_INF && x.sign != y.sign)) {
        x.cls = SF_NAN;
        return sf_pack(x, fmt);
    }
    if (x.cls == SF_INF)
        return a;
    if (y.cls == SF_INF)
        return b;
    if (x.cls == SF_ZERO) {
        if (y.cls == SF_ZERO)
            y.sign &= x.sign;           /* -0 + -0 だけが -0 */
        return sf_pack(y, fmt);
    }
    if (y.cls == SF_ZERO)
        return a;
    if (x.exp < y.exp || (x.exp == y.exp && x.m < y.m)) {
        t = x;
        x = y;
        y = t;
    }
    y.m = sf_jam(y.m, x.exp - y.exp);
    if (x.sign == y.sign)
        x.m += y.m;
    else {
        x.m -= y.m;
        if (x.m == 0) {
            x.cls = SF_ZERO;
            x.sign = 0;
            return sf_pack(x, fmt);
        }
    }
    sf_norm(&x);
    return sf_pack(x, fmt);
}

static u64 sf_neg(u64 a, int fmt)
{
    return a ^ ((u64)1 << (fmt ? 63 : 31));
}

static u64 sf_mul(u64 a, u64 b, int fmt)
{
    struct sfn x = sf_unpack(a, fmt), y = sf_unpack(b, fmt);
    u64 al, ah, bl, bh, ll, lh, hl, mid, hi, lo;
    x.sign ^= y.sign;
    if (x.cls == SF_NAN || y.cls == SF_NAN || (x.cls == SF_INF && y.cls == SF_ZERO)
        || (x.cls == SF_ZERO && y.cls == SF_INF))
        x.cls = SF_NAN;
    else if (x.cls == SF_INF || y.cls == SF_INF)
        x.cls = SF_INF;
    else if (x.cls == SF_ZERO || y.cls == SF_ZERO)
        x.cls = SF_ZERO;
    if (x.cls != SF_FIN)
        return sf_pack(x, fmt);
    /* 63 bit 同士の積 (126 bit) を 32 bit ずつで作る */
    al = x.m & 0xffffffffU;
    ah = x.m >> 32;
    bl = y.m & 0xffffffffU;
    bh = y.m >> 32;
    ll = al * bl;
    lh = al * bh;
    hl = ah * bl;
    mid = (ll >> 32) + (lh & 0xffffffffU) + (hl & 0xffffffffU);
    lo = (mid << 32) | (ll & 0xffffffffU);
    hi = ah * bh + (lh >> 32) + (hl >> 32) + (mid >> 32);
    /* 積は hi:lo * 2^(ex + ey - 124)。hi は 2^60 以上 2^62 未満 */
    x.m = (hi << 1) | (lo >> 63);
    x.m |= (lo << 1) != 0;
    x.exp = x.exp + y.exp + 1;
    sf_norm(&x);
    return sf_pack(x, fmt);
}

static u64 sf_div(u64 a, u64 b, int fmt)
{
    struct sfn x = sf_unpack(a, fmt), y = sf_unpack(b, fmt);
    u64 q = 0, r;
    int i;
    x.sign ^= y.sign;
    if (x.cls == SF_NAN || y.cls == SF_NAN || (x.cls == SF_INF && y.cls == SF_INF)
        || (x.cls == SF_ZERO && y.cls == SF_ZERO))
        x.cls = SF_NAN;
    else if (x.cls == SF_INF || y.cls == SF_ZERO)
        x.cls = SF_INF;
    else if (x.cls == SF_ZERO || y.cls == SF_INF)
        x.cls = SF_ZERO;
    if (x.cls != SF_FIN)
        return sf_pack(x, fmt);
    /* 商を 58 bit 求め，余りがあれば最下位を 1 にする */
    r = x.m;
    for (i = 0; i < 58; i++) {
        q <<= 1;
        if (r >= y.m) {
            r -= y.m;
            q |= 1;
        }
        r <<= 1;
    }
    x.m = q << 1 | (r != 0);
    x.exp = x.exp - y.exp + 4;          /* q の最初のビットは 2^57 の位 */
    sf_norm(&x);
    return sf_pack(x, fmt);
}

/* 比べる。-1 / 0 / 1，どちらかが NaN なら 2 */
static int sf_cmp(u64 a, u64 b, int fmt)
{
    struct sfn x = sf_unpack(a, fmt), y = sf_unpack(b, fmt);
    u64 mask = fmt ? ~(u64)0 >> 1 : (u64)0x7fffffffU;
    int r;
    if (x.cls == SF_NAN || y.cls == SF_NAN)
        return 2;
    if (x.cls == SF_ZERO && y.cls == SF_ZERO)
        return 0;
    if (x.sign != y.sign)
        return x.sign ? -1 : 1;
    a &= mask;
    b &= mask;
    r = a < b ? -1 : a > b;
    return x.sign ? -r : r;
}

/* 形式を替える */
static u64 sf_cvt(u64 a, int from, int to)
{
    return sf_pack(sf_unpack(a, from), to);
}

/* 64 bit の整数から。uns が 0 なら符号つきとして読む */
static u64 sf_fromint(u64 v, int uns, int fmt)
{
    struct sfn x;
    x.sign = 0;
    if (!uns && (v >> 63)) {
        x.sign = 1;
        v = 0 - v;
    }
    x.cls = v ? SF_FIN : SF_ZERO;
    x.exp = 62;
    x.m = v;
    if (v)
        sf_norm(&x);
    return sf_pack(x, fmt);
}

/* bits 幅の整数へ (0 の方へ丸める) */
static u64 sf_toint(u64 a, int fmt, int uns, int bits)
{
    struct sfn x = sf_unpack(a, fmt);
    u64 max = ~(u64)0 >> (64 - bits + (uns ? 0 : 1)), v;
    if (x.cls == SF_ZERO)
        return 0;
    if (x.cls == SF_NAN)
        return max;
    if (x.cls == SF_INF || x.exp > 63)
        return x.sign ? (uns ? 0 : (u64)0 - max - 1) : max;
    if (x.exp < 0)
        return 0;
    v = x.exp > 62 ? x.m << 1 : x.m >> (62 - x.exp);
    if (x.sign) {
        if (uns)
            return 0;
        return v > max + 1 ? (u64)0 - max - 1 : (u64)0 - v;
    }
    return v > max ? max : v;
}
