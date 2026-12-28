/* bc1.c --- bc の部分集合 (Stage 19 の S4 第 3 段。docs/stage019-linux.md 11.8 節)
 *
 * Linux 5.4 の Kbuild は kernel/time/timeconst.bc を
 * `echo $(CONFIG_HZ) | bc -q kernel/time/timeconst.bc` で走らせて
 * include/generated/timeconst.h を作る。bc1 はこの台本が使う範囲の bc を
 * GNU bc 1.07.1 と同じ出力になるように持つ。小数は持たない (scale は 0 のみ)。
 *
 * 持つもの
 *   整数の多倍長 (2^16 進の桁の列。符号と絶対値)。+ - * / % ^ と単項の -
 *   比較 < <= > >= == !=，! && || (&& と || は短絡する)
 *   代入 = += -= *= /= %= ^=，前置と後置の ++ --
 *   ibase・obase (2 から 16)，scale (読むと 0。0 以外の代入は誤り)
 *   define・auto・return，関数の呼出し (変数は動的な有効範囲)
 *   if・else・while・for・break・continue・{ }
 *   print (文字列の脱出 \a \b \f \n \q \r \t \\ と式)，文字列だけの文
 *   halt (実行した時に終わる)，quit (読んだ時に終わる)，read()
 *   註 (C の形と # から行末)，行末の \ による継続
 *   出力の折返し (BC_LINE_LENGTH。既定は 70 で，1 行に 68 字と \ を置く)
 *   引数のファイルを順に読み，最後に標準入力を読む。-q は受けて捨てる
 *
 * 持たないもの: 小数と scale の 0 以外の値，配列，length・sqrt・-l の
 * 数学関数，obase と ibase の 17 以上。これらは誤りとして止まる。
 *
 * GNU bc と同じにしたこと (ホストの bc 1.07.1 で確かめた)
 *   - 入力は行ごとに訳してから実行する。定数は実行する時の ibase で
 *     値にする (`ibase=16; 10` は同じ行でも 16)
 *   - 1 桁の定数は ibase に依らずその字の値，2 桁以上では ibase 以上の
 *     字は ibase-1 として読む
 *   - 代入はすぐ左の名前に結び付く (`2*a=4` は 2*(a=4))。代入の右辺は
 *     比較より強い演算子までを取る (`a=2<3` は (a=2)<3)
 *   - 式の文は値を印字する。ただし最も外が括弧の無い代入 (単項の -
 *     と ! を通したものも含む) なら印字しない
 *   - 割り算は 0 へ切り捨て，剰余の符号は被除数に従う
 *   - else は then の文と同じ行に置く。if・while・for の ( ) と else
 *     の後では改行してよい
 *   - auto は関数の頭に 1 文だけ置ける
 *   - 文字列の未知の脱出は 2 字とも出さない
 *
 * GNU bc と違うこと
 *   - 構文の誤りでは診断を出して状態 1 で止まる (GNU は行を飛ばして
 *     続け，状態は 0)
 *   - 実行時の誤りでは診断を出してその行を捨て，続ける。終わりの状態
 *     は 1 になる (GNU は 0)。診断の文面は GNU と違う
 *   - ibase・obase の範囲外の代入は誤り (GNU は丸めて警告する)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- 多倍長の整数 ---- */

/* 桁は下位から d[0..n-1]。値 0 は n == 0 (neg は 0) */
typedef struct {
    int neg;
    int n;
    unsigned *d;
} Num;

#define BASE 65536UL
#define MASK 65535UL

static void die(char *msg)
{
    fflush(stdout);
    fprintf(stderr, "bc1: %s\n", msg);
    exit(2);
}

static void *xmalloc(unsigned long size)
{
    void *p;
    p = malloc(size ? size : 1);
    if (!p)
        die("out of memory");
    return p;
}

static Num *nalloc(int n)
{
    Num *r;
    r = (Num *)xmalloc(sizeof(Num));
    r->neg = 0;
    r->n = n;
    r->d = (unsigned *)xmalloc((unsigned long)(n > 0 ? n : 1) * sizeof(unsigned));
    memset(r->d, 0, (n > 0 ? n : 1) * sizeof(unsigned));
    return r;
}

static void nfree(Num *a)
{
    if (a) {
        free(a->d);
        free(a);
    }
}

static void nnorm(Num *a)
{
    while (a->n > 0 && a->d[a->n - 1] == 0)
        a->n--;
    if (a->n == 0)
        a->neg = 0;
}

static Num *ncopy(Num *a)
{
    Num *r;
    int i;
    r = nalloc(a->n);
    r->neg = a->neg;
    for (i = 0; i < a->n; i++)
        r->d[i] = a->d[i];
    return r;
}

/* 0 以上の小さな値 */
static Num *nsmall(unsigned long v)
{
    Num *r;
    r = nalloc(2);
    r->d[0] = (unsigned)(v & MASK);
    r->d[1] = (unsigned)((v >> 16) & MASK);
    nnorm(r);
    return r;
}

static int iszero(Num *a)
{
    return a->n == 0;
}

static int cmpabs(Num *a, Num *b)
{
    int i;
    if (a->n != b->n)
        return a->n < b->n ? -1 : 1;
    for (i = a->n - 1; i >= 0; i--)
        if (a->d[i] != b->d[i])
            return a->d[i] < b->d[i] ? -1 : 1;
    return 0;
}

static int ncmp(Num *a, Num *b)
{
    int c;
    if (a->neg != b->neg)
        return a->neg ? -1 : 1;
    c = cmpabs(a, b);
    return a->neg ? -c : c;
}

static Num *addabs(Num *a, Num *b)
{
    Num *r;
    int i, n;
    unsigned long t, carry;
    n = (a->n > b->n ? a->n : b->n) + 1;
    r = nalloc(n);
    carry = 0;
    for (i = 0; i < n; i++) {
        t = carry;
        if (i < a->n)
            t += a->d[i];
        if (i < b->n)
            t += b->d[i];
        r->d[i] = (unsigned)(t & MASK);
        carry = t >> 16;
    }
    nnorm(r);
    return r;
}

/* |a| >= |b| のとき |a| - |b| */
static Num *subabs(Num *a, Num *b)
{
    Num *r;
    int i;
    unsigned long sub, borrow;
    r = nalloc(a->n);
    borrow = 0;
    for (i = 0; i < a->n; i++) {
        sub = borrow + (i < b->n ? b->d[i] : 0);
        if (a->d[i] >= sub) {
            r->d[i] = (unsigned)(a->d[i] - sub);
            borrow = 0;
        } else {
            r->d[i] = (unsigned)(a->d[i] + BASE - sub);
            borrow = 1;
        }
    }
    nnorm(r);
    return r;
}

/* a + (bneg ? -|b| : |b|) の符号付きの和 */
static Num *addsigned(Num *a, Num *b, int bneg)
{
    Num *r;
    if (a->neg == bneg) {
        r = addabs(a, b);
        r->neg = a->neg;
    } else if (cmpabs(a, b) >= 0) {
        r = subabs(a, b);
        r->neg = a->neg;
    } else {
        r = subabs(b, a);
        r->neg = bneg;
    }
    nnorm(r);
    return r;
}

static Num *nadd(Num *a, Num *b)
{
    return addsigned(a, b, b->neg);
}

static Num *nsub(Num *a, Num *b)
{
    return addsigned(a, b, b->n ? !b->neg : 0);
}

static Num *nmul(Num *a, Num *b)
{
    Num *r;
    int i, j;
    unsigned long t, carry;
    r = nalloc(a->n + b->n);
    for (i = 0; i < a->n; i++) {
        carry = 0;
        for (j = 0; j < b->n; j++) {
            t = (unsigned long)a->d[i] * b->d[j] + r->d[i + j] + carry;
            r->d[i + j] = (unsigned)(t & MASK);
            carry = t >> 16;
        }
        r->d[i + b->n] = (unsigned)carry;
    }
    r->neg = a->neg != b->neg;
    nnorm(r);
    return r;
}

/* |a| を 1 から 65535 の m で割り，商を返して余りを *rem に置く */
static Num *divsmall(Num *a, unsigned long m, unsigned long *rem)
{
    Num *q;
    int i;
    unsigned long t, r;
    q = nalloc(a->n);
    r = 0;
    for (i = a->n - 1; i >= 0; i--) {
        t = (r << 16) | a->d[i];
        q->d[i] = (unsigned)(t / m);
        r = t % m;
    }
    nnorm(q);
    *rem = r;
    return q;
}

/* |a| を |b| (2 桁以上) で割る。Knuth の算法 D (TAOCP 4.3.1) */
static void divlong(Num *a, Num *b, Num **qp, Num **rp)
{
    unsigned *u, *v;
    Num *q, *r;
    int n, m, i, j, s;
    unsigned long top, num, qhat, rhat, p, carry, sub, borrow, t;

    n = b->n;
    m = a->n - n;
    s = 0;
    for (top = b->d[n - 1]; top < 0x8000UL; top <<= 1)
        s++;
    u = (unsigned *)xmalloc((unsigned long)(a->n + 1) * sizeof(unsigned));
    v = (unsigned *)xmalloc((unsigned long)n * sizeof(unsigned));
    carry = 0;
    for (i = 0; i < n; i++) {
        t = ((unsigned long)b->d[i] << s) | carry;
        v[i] = (unsigned)(t & MASK);
        carry = t >> 16;
    }
    carry = 0;
    for (i = 0; i < a->n; i++) {
        t = ((unsigned long)a->d[i] << s) | carry;
        u[i] = (unsigned)(t & MASK);
        carry = t >> 16;
    }
    u[a->n] = (unsigned)carry;
    q = nalloc(m + 1);
    for (j = m; j >= 0; j--) {
        num = ((unsigned long)u[j + n] << 16) | u[j + n - 1];
        qhat = num / v[n - 1];
        rhat = num % v[n - 1];
        while (qhat >= BASE ||
               qhat * v[n - 2] > ((rhat << 16) | u[j + n - 2])) {
            qhat--;
            rhat += v[n - 1];
            if (rhat >= BASE)
                break;
        }
        /* u[j..j+n] から qhat * v を引く */
        carry = 0;
        borrow = 0;
        for (i = 0; i < n; i++) {
            p = qhat * v[i] + carry;
            carry = p >> 16;
            sub = (p & MASK) + borrow;
            if (u[i + j] >= sub) {
                u[i + j] = (unsigned)(u[i + j] - sub);
                borrow = 0;
            } else {
                u[i + j] = (unsigned)(u[i + j] + BASE - sub);
                borrow = 1;
            }
        }
        sub = carry + borrow;
        if (u[j + n] >= sub) {
            u[j + n] = (unsigned)(u[j + n] - sub);
            borrow = 0;
        } else {
            u[j + n] = (unsigned)((u[j + n] + BASE - sub) & MASK);
            borrow = 1;
        }
        if (borrow) {
            /* 引き過ぎたので v を 1 回足し戻す。最上位の桁上りは捨てる */
            qhat--;
            carry = 0;
            for (i = 0; i < n; i++) {
                t = (unsigned long)u[i + j] + v[i] + carry;
                u[i + j] = (unsigned)(t & MASK);
                carry = t >> 16;
            }
            u[j + n] = (unsigned)((u[j + n] + carry) & MASK);
        }
        q->d[j] = (unsigned)qhat;
    }
    nnorm(q);
    r = nalloc(n);
    for (i = 0; i < n; i++) {
        t = u[i] >> s;
        if (s && i + 1 < n + 1)
            t |= ((unsigned long)u[i + 1] << (16 - s)) & MASK;
        r->d[i] = (unsigned)t;
    }
    nnorm(r);
    free(u);
    free(v);
    *qp = q;
    *rp = r;
}

/* 0 へ切り捨てる商と，被除数の符号を持つ余り。b が 0 なら -1 */
static int ndivmod(Num *a, Num *b, Num **qp, Num **rp)
{
    Num *q, *r;
    unsigned long rem;
    if (iszero(b))
        return -1;
    if (cmpabs(a, b) < 0) {
        q = nalloc(0);
        r = ncopy(a);
    } else if (b->n == 1) {
        q = divsmall(a, b->d[0], &rem);
        r = nsmall(rem);
    } else {
        divlong(a, b, &q, &r);
    }
    q->neg = q->n ? a->neg != b->neg : 0;
    r->neg = r->n ? a->neg : 0;
    *qp = q;
    *rp = r;
    return 0;
}

/* |a| が long に収まれば *v に置いて 1 を返す */
static int tolong(Num *a, long *v)
{
    unsigned long m;
    if (a->n > 2)
        return 0;
    m = a->n > 0 ? a->d[0] : 0;
    if (a->n > 1)
        m |= (unsigned long)a->d[1] << 16;
    if (m > 0x7fffffffUL)
        return 0;
    *v = a->neg ? -(long)m : (long)m;
    return 1;
}

/* ---- 出力 ---- */

static int linesize = 70;
static int outcol;

/* GNU bc の out_char と同じ: 列が linesize-1 に達したら \ と改行を挟む */
static void outc(int c)
{
    if (c == '\n') {
        outcol = 0;
        putchar('\n');
        return;
    }
    if (linesize) {
        outcol++;
        if (outcol == linesize - 1) {
            putchar('\\');
            putchar('\n');
            outcol = 1;
        }
    }
    putchar(c);
}

static long obase = 10, ibase = 10;

static void outnum(Num *a)
{
    static char digs[] = "0123456789ABCDEF";
    char *buf;
    int k, i;
    Num *t, *q;
    unsigned long rem;
    if (iszero(a)) {
        outc('0');
        return;
    }
    if (a->neg)
        outc('-');
    /* 2 進でも 1 桁あたり 16 字で足りる */
    buf = (char *)xmalloc((unsigned long)a->n * 16 + 1);
    k = 0;
    t = ncopy(a);
    while (!iszero(t)) {
        q = divsmall(t, (unsigned long)obase, &rem);
        buf[k++] = digs[rem];
        nfree(t);
        t = q;
    }
    nfree(t);
    for (i = k - 1; i >= 0; i--)
        outc(buf[i]);
    free(buf);
}

/* ---- 字句 ---- */

enum {
    T_EOF = 256, T_NL, T_NUM, T_STR, T_NAME,
    T_LE, T_GE, T_EQ, T_NE, T_AND, T_OR, T_INC, T_DEC,
    T_ADDEQ, T_SUBEQ, T_MULEQ, T_DIVEQ, T_MODEQ, T_POWEQ,
    K_DEFINE, K_AUTO, K_RETURN, K_WHILE, K_FOR, K_IF, K_ELSE, K_BREAK,
    K_CONTINUE, K_PRINT, K_HALT, K_QUIT, K_READ, K_IBASE, K_OBASE, K_SCALE
};

static struct {
    char *s;
    int t;
} kwtab[] = {
    {"define", K_DEFINE}, {"auto", K_AUTO}, {"return", K_RETURN},
    {"while", K_WHILE}, {"for", K_FOR}, {"if", K_IF}, {"else", K_ELSE},
    {"break", K_BREAK}, {"continue", K_CONTINUE}, {"print", K_PRINT},
    {"halt", K_HALT}, {"quit", K_QUIT}, {"read", K_READ},
    {"ibase", K_IBASE}, {"obase", K_OBASE}, {"scale", K_SCALE},
    {0, 0}
};

/* GNU bc の語のうち bc1 が持たないもの */
static char *unsupported[] = {
    "length", "sqrt", "last", "limits", "warranty", 0
};

static char **files;
static int nfiles, fileix;
static FILE *src;
static char *srcname;
static int lineno = 1;
static int pushc = -1;
static int status;

static int tok;
static char *tokstr;
static int toklen, tokcap;

static void finish(int st)
{
    fflush(stdout);
    exit(st);
}

static void synerr(char *what)
{
    fflush(stdout);
    fprintf(stderr, "bc1: %s:%d: %s\n", srcname, lineno, what);
    finish(1);
}

static void opennext(void)
{
    if (fileix < nfiles) {
        srcname = files[fileix++];
        src = fopen(srcname, "r");
        if (!src) {
            fflush(stdout);
            fprintf(stderr, "bc1: cannot open %s\n", srcname);
            finish(2);
        }
    } else {
        srcname = "(standard_in)";
        src = stdin;
    }
    lineno = 1;
}

/* 1 字読む。ファイルの終わりでは次の入力へ移り，改行を 1 つ返す */
static int rawc(void)
{
    int c;
    if (pushc >= 0) {
        c = pushc;
        pushc = -1;
        return c;
    }
    if (!src)
        return EOF;
    c = fgetc(src);
    if (c == EOF) {
        if (src == stdin) {
            src = 0;
            return EOF;
        }
        fclose(src);
        opennext();
        return '\n';
    }
    return c;
}

static void unc(int c)
{
    pushc = c;
}

static void tokadd(int c)
{
    if (toklen + 1 >= tokcap) {
        tokcap = tokcap ? tokcap * 2 : 64;
        tokstr = (char *)realloc(tokstr, (unsigned long)tokcap);
        if (!tokstr)
            die("out of memory");
    }
    tokstr[toklen++] = (char)c;
    tokstr[toklen] = 0;
}

static int isdig(int c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F');
}

static int islow(int c)
{
    return c >= 'a' && c <= 'z';
}

/* 次の字が c なら読んで 1 */
static int eat(int c)
{
    int d;
    d = rawc();
    if (d == c)
        return 1;
    unc(d);
    return 0;
}

static void next(void)
{
    int c, d, i;
    toklen = 0;
    tokadd(0);
    toklen = 0;
again:
    c = rawc();
    if (c == ' ' || c == '\t' || c == '\r')
        goto again;
    if (c == '\\') {
        d = rawc();
        if (d == '\n') {
            lineno++;
            goto again;
        }
        synerr("syntax error");
    }
    if (c == '#') {
        do
            c = rawc();
        while (c != '\n' && c != EOF);
    }
    if (c == '/') {
        d = rawc();
        if (d == '*') {
            d = 0;
            for (;;) {
                c = rawc();
                if (c == EOF)
                    synerr("comment is not closed");
                if (c == '\n')
                    lineno++;
                if (d == '*' && c == '/')
                    break;
                d = c;
            }
            goto again;
        }
        if (d == '=') {
            tok = T_DIVEQ;
            return;
        }
        unc(d);
        tok = '/';
        return;
    }
    if (c == EOF) {
        tok = T_EOF;
        return;
    }
    if (c == '\n') {
        lineno++;
        tok = T_NL;
        return;
    }
    if (isdig(c)) {
        while (isdig(c)) {
            tokadd(c);
            c = rawc();
        }
        if (c == '.')
            synerr("fractions are not supported");
        if (c >= 'G' && c <= 'Z')
            synerr("digits above F are not supported");
        unc(c);
        tok = T_NUM;
        return;
    }
    if (c == '.')
        synerr("fractions are not supported");
    if (islow(c)) {
        while (islow(c) || (c >= '0' && c <= '9') || c == '_') {
            tokadd(c);
            c = rawc();
        }
        unc(c);
        for (i = 0; kwtab[i].s; i++)
            if (strcmp(kwtab[i].s, tokstr) == 0) {
                tok = kwtab[i].t;
                return;
            }
        for (i = 0; unsupported[i]; i++)
            if (strcmp(unsupported[i], tokstr) == 0)
                synerr("this keyword is not supported");
        tok = T_NAME;
        return;
    }
    if (c == '"') {
        for (;;) {
            c = rawc();
            if (c == EOF)
                synerr("string is not closed");
            if (c == '"')
                break;
            if (c == '\n')
                lineno++;
            tokadd(c);
        }
        tok = T_STR;
        return;
    }
    switch (c) {
    case '<': tok = eat('=') ? T_LE : '<'; return;
    case '>': tok = eat('=') ? T_GE : '>'; return;
    case '=': tok = eat('=') ? T_EQ : '='; return;
    case '!': tok = eat('=') ? T_NE : '!'; return;
    case '&':
        if (eat('&')) {
            tok = T_AND;
            return;
        }
        break;
    case '|':
        if (eat('|')) {
            tok = T_OR;
            return;
        }
        break;
    case '+': tok = eat('+') ? T_INC : eat('=') ? T_ADDEQ : '+'; return;
    case '-': tok = eat('-') ? T_DEC : eat('=') ? T_SUBEQ : '-'; return;
    case '*': tok = eat('=') ? T_MULEQ : '*'; return;
    case '%': tok = eat('=') ? T_MODEQ : '%'; return;
    case '^': tok = eat('=') ? T_POWEQ : '^'; return;
    case '[':
        synerr("arrays are not supported");
        break;
    case '(': case ')': case '{': case '}': case ',': case ';':
        tok = c;
        return;
    default:
        break;
    }
    synerr("syntax error");
}

static void expect(int t)
{
    if (tok != t)
        synerr("syntax error");
    next();
}

static void skipnl(void)
{
    while (tok == T_NL)
        next();
}

/* ---- 名前の表 ---- */

typedef struct {
    char *name;
    Num **st;           /* 値の積み重ね。top が見える値 (動的な有効範囲) */
    int sp, cap;
} Var;

struct node;

typedef struct {
    char *name;
    int defined;
    int np, na;
    int *pidx, *aidx;
    struct node *body;
} Func;

static Var *vars;
static int nvars, capvars;
static Func *fns;
static int nfns, capfns;

static char *sdup(char *s)
{
    char *r;
    r = (char *)xmalloc(strlen(s) + 1);
    strcpy(r, s);
    return r;
}

static int varix(char *name)
{
    int i;
    for (i = 0; i < nvars; i++)
        if (strcmp(vars[i].name, name) == 0)
            return i;
    if (nvars == capvars) {
        capvars = capvars ? capvars * 2 : 32;
        vars = (Var *)realloc(vars, (unsigned long)capvars * sizeof(Var));
        if (!vars)
            die("out of memory");
    }
    vars[nvars].name = sdup(name);
    vars[nvars].cap = 4;
    vars[nvars].st = (Num **)xmalloc(4 * sizeof(Num *));
    vars[nvars].st[0] = nalloc(0);
    vars[nvars].sp = 1;
    return nvars++;
}

static int fnix(char *name)
{
    int i;
    for (i = 0; i < nfns; i++)
        if (strcmp(fns[i].name, name) == 0)
            return i;
    if (nfns == capfns) {
        capfns = capfns ? capfns * 2 : 16;
        fns = (Func *)realloc(fns, (unsigned long)capfns * sizeof(Func));
        if (!fns)
            die("out of memory");
    }
    memset(&fns[nfns], 0, sizeof(Func));
    fns[nfns].name = sdup(name);
    return nfns++;
}

static void vpush(int ix, Num *v)
{
    Var *p;
    p = &vars[ix];
    if (p->sp == p->cap) {
        p->cap *= 2;
        p->st = (Num **)realloc(p->st, (unsigned long)p->cap * sizeof(Num *));
        if (!p->st)
            die("out of memory");
    }
    p->st[p->sp++] = v;
}

static void vpop(int ix)
{
    Var *p;
    p = &vars[ix];
    nfree(p->st[--p->sp]);
}

/* ---- 構文木 ---- */

enum {
    N_NUM, N_VAR, N_IBASE, N_OBASE, N_SCALE, N_READ, N_CALL,
    N_NEG, N_NOT, N_AND, N_OR, N_BIN, N_ASSIGN,
    N_PREINC, N_PREDEC, N_POSTINC, N_POSTDEC,
    S_EXPR, S_STR, S_PRINT, S_BLOCK, S_IF, S_WHILE, S_FOR,
    S_BREAK, S_CONTINUE, S_RETURN, S_HALT, S_EMPTY
};

typedef struct node {
    int k;
    int op;
    int paren;
    int ix;
    long base;          /* N_NUM: num を作った時の ibase */
    Num *num;
    char *s;
    struct node *a, *b, *c, *d;
    struct node *next;
} Node;

static Node *mk(int k)
{
    Node *n;
    n = (Node *)xmalloc(sizeof(Node));
    memset(n, 0, sizeof(Node));
    n->k = k;
    return n;
}

static void freetree(Node *n)
{
    Node *nx;
    while (n) {
        nx = n->next;
        freetree(n->a);
        freetree(n->b);
        freetree(n->c);
        freetree(n->d);
        nfree(n->num);
        free(n->s);
        free(n);
        n = nx;
    }
}

/* 定数の字の列を ibase で値にする (GNU bc と同じ規則。頭の註) */
static Num *conv(char *s, long base)
{
    Num *r, *t, *bn, *dn;
    int dv;
    if (s[0] && !s[1]) {
        dv = s[0] <= '9' ? s[0] - '0' : s[0] - 'A' + 10;
        return nsmall((unsigned long)dv);
    }
    r = nalloc(0);
    bn = nsmall((unsigned long)base);
    for (; *s; s++) {
        dv = *s <= '9' ? *s - '0' : *s - 'A' + 10;
        if (dv >= base)
            dv = (int)base - 1;
        t = nmul(r, bn);
        nfree(r);
        dn = nsmall((unsigned long)dv);
        r = nadd(t, dn);
        nfree(t);
        nfree(dn);
    }
    nfree(bn);
    return r;
}

/* ---- 構文解析 ---- */

/* 演算子の強さ (GNU bc の bc.y と同じ順。弱い方から) */
enum { P_OR = 1, P_AND, P_NOT, P_REL, P_ASSIGN, P_ADD, P_MUL, P_POW, P_UNARY };

static int loopdepth, infunc;

static int binprec(int t)
{
    switch (t) {
    case T_OR: return P_OR;
    case T_AND: return P_AND;
    case '<': case '>': case T_LE: case T_GE: case T_EQ: case T_NE:
        return P_REL;
    case '+': case '-': return P_ADD;
    case '*': case '/': case '%': return P_MUL;
    case '^': return P_POW;
    default: return 0;
    }
}

static int isassign(int t)
{
    return t == '=' || t == T_ADDEQ || t == T_SUBEQ || t == T_MULEQ ||
           t == T_DIVEQ || t == T_MODEQ || t == T_POWEQ;
}

static Node *parse_expr(int minp);

/* 名前 (変数・ibase・obase・scale) を読む。それ以外なら 0 */
static Node *parse_lvalue(void)
{
    Node *n;
    if (tok == T_NAME) {
        n = mk(N_VAR);
        n->ix = varix(tokstr);
    } else if (tok == K_IBASE) {
        n = mk(N_IBASE);
    } else if (tok == K_OBASE) {
        n = mk(N_OBASE);
    } else if (tok == K_SCALE) {
        n = mk(N_SCALE);
    } else {
        return 0;
    }
    next();
    return n;
}

static Node *parse_primary(void)
{
    Node *n, *e, **tail;
    char *name;
    int op;
    if (tok == T_NUM) {
        n = mk(N_NUM);
        n->s = sdup(tokstr);
        next();
        return n;
    }
    if (tok == '(') {
        next();
        n = parse_expr(P_OR);
        expect(')');
        n->paren = 1;
        return n;
    }
    if (tok == K_READ) {
        next();
        expect('(');
        expect(')');
        return mk(N_READ);
    }
    if (tok == T_INC || tok == T_DEC) {
        op = tok;
        next();
        e = parse_lvalue();
        if (!e)
            synerr("syntax error");
        n = mk(op == T_INC ? N_PREINC : N_PREDEC);
        n->a = e;
        return n;
    }
    if (tok == T_NAME) {
        name = sdup(tokstr);
        next();
        if (tok == '(') {
            next();
            n = mk(N_CALL);
            n->ix = fnix(name);
            free(name);
            tail = &n->a;
            if (tok != ')') {
                for (;;) {
                    *tail = parse_expr(P_OR);
                    tail = &(*tail)->next;
                    if (tok != ',')
                        break;
                    next();
                }
            }
            expect(')');
            return n;
        }
        e = mk(N_VAR);
        e->ix = varix(name);
        free(name);
    } else {
        e = parse_lvalue();
        if (!e)
            synerr("syntax error");
    }
    /* 名前の後の ++ -- と代入 */
    if (tok == T_INC || tok == T_DEC) {
        n = mk(tok == T_INC ? N_POSTINC : N_POSTDEC);
        n->a = e;
        next();
        return n;
    }
    if (isassign(tok)) {
        n = mk(N_ASSIGN);
        n->op = tok;
        n->a = e;
        next();
        n->b = parse_expr(P_ASSIGN);
        return n;
    }
    return e;
}

static Node *parse_prefix(void)
{
    Node *n;
    if (tok == '!') {
        next();
        n = mk(N_NOT);
        n->a = parse_expr(P_REL);
        return n;
    }
    if (tok == '-') {
        next();
        n = mk(N_NEG);
        n->a = parse_expr(P_UNARY);
        return n;
    }
    return parse_primary();
}

static Node *parse_expr(int minp)
{
    Node *l, *n;
    int p, op;
    l = parse_prefix();
    for (;;) {
        p = binprec(tok);
        if (p == 0 || p < minp)
            break;
        op = tok;
        next();
        n = mk(op == T_AND ? N_AND : op == T_OR ? N_OR : N_BIN);
        n->op = op;
        n->a = l;
        n->b = parse_expr(op == '^' ? p : p + 1);
        l = n;
    }
    return l;
}

static Node *parse_stmt(void);

/* end ('}' か T_NL) までの文の並び。区切りは ; と改行 (end が '}' のとき) */
static Node *parse_list(int end)
{
    Node *head, **tail, *s;
    head = 0;
    tail = &head;
    for (;;) {
        if (end == '}')
            skipnl();
        if (tok == end || tok == T_EOF)
            break;
        if (tok == ';') {
            next();
            continue;
        }
        s = parse_stmt();
        *tail = s;
        tail = &s->next;
        if (tok == ';') {
            next();
            continue;
        }
        if (tok == T_NL && end == '}')
            continue;
        if (tok != end && tok != T_EOF)
            synerr("syntax error");
    }
    return head;
}

static int isend(int t)
{
    return t == T_NL || t == ';' || t == '}' || t == T_EOF;
}

static Node *parse_stmt(void)
{
    Node *n, **tail;
    switch (tok) {
    case '{':
        next();
        n = mk(S_BLOCK);
        n->a = parse_list('}');
        expect('}');
        return n;
    case K_IF:
        next();
        n = mk(S_IF);
        expect('(');
        n->a = parse_expr(P_OR);
        expect(')');
        skipnl();
        n->b = parse_stmt();
        if (tok == K_ELSE) {
            next();
            skipnl();
            n->c = parse_stmt();
        }
        return n;
    case K_WHILE:
        next();
        n = mk(S_WHILE);
        expect('(');
        n->a = parse_expr(P_OR);
        expect(')');
        skipnl();
        loopdepth++;
        n->b = parse_stmt();
        loopdepth--;
        return n;
    case K_FOR:
        next();
        n = mk(S_FOR);
        expect('(');
        if (tok != ';')
            n->a = parse_expr(P_OR);
        expect(';');
        if (tok != ';')
            n->b = parse_expr(P_OR);
        expect(';');
        if (tok != ')')
            n->c = parse_expr(P_OR);
        expect(')');
        skipnl();
        loopdepth++;
        n->d = parse_stmt();
        loopdepth--;
        return n;
    case K_BREAK:
    case K_CONTINUE:
        if (!loopdepth)
            synerr("break or continue outside a loop");
        n = mk(tok == K_BREAK ? S_BREAK : S_CONTINUE);
        next();
        return n;
    case K_RETURN:
        if (!infunc)
            synerr("return outside a function");
        next();
        n = mk(S_RETURN);
        if (!isend(tok))
            n->a = parse_expr(P_OR);
        return n;
    case K_HALT:
        next();
        return mk(S_HALT);
    case K_QUIT:
        finish(status);
        return 0;
    case K_PRINT:
        next();
        n = mk(S_PRINT);
        tail = &n->a;
        for (;;) {
            if (tok == T_STR) {
                *tail = mk(S_STR);
                (*tail)->s = sdup(tokstr);
                next();
            } else {
                *tail = parse_expr(P_OR);
            }
            tail = &(*tail)->next;
            if (tok != ',')
                break;
            next();
        }
        return n;
    case T_STR:
        n = mk(S_STR);
        n->s = sdup(tokstr);
        next();
        return n;
    default:
        if (isend(tok))
            return mk(S_EMPTY);
        n = mk(S_EXPR);
        n->a = parse_expr(P_OR);
        return n;
    }
}

static void parse_define(void)
{
    Func *f;
    int fi, cap, ix;
    Node *body;
    next();
    if (tok != T_NAME)
        synerr("syntax error");
    fi = fnix(tokstr);
    next();
    expect('(');
    f = &fns[fi];
    /* 定義し直す。関数の定義は行の間でしか読まないので，古い本体を
     * 実行している途中ということは無い */
    freetree(f->body);
    f->body = 0;
    f->defined = 0;
    free(f->pidx);
    free(f->aidx);
    f->aidx = 0;
    f->np = 0;
    f->na = 0;
    cap = 8;
    f->pidx = (int *)xmalloc(cap * sizeof(int));
    if (tok != ')') {
        for (;;) {
            if (tok != T_NAME)
                synerr("syntax error");
            if (f->np == cap) {
                cap *= 2;
                f->pidx = (int *)realloc(f->pidx, cap * sizeof(int));
                if (!f->pidx)
                    die("out of memory");
            }
            ix = varix(tokstr);
            f = &fns[fi];
            f->pidx[f->np++] = ix;
            next();
            if (tok != ',')
                break;
            next();
        }
    }
    expect(')');
    skipnl();
    expect('{');
    skipnl();
    cap = 8;
    f->aidx = (int *)xmalloc(cap * sizeof(int));
    if (tok == K_AUTO) {
        next();
        for (;;) {
            if (tok != T_NAME)
                synerr("syntax error");
            if (f->na == cap) {
                cap *= 2;
                f->aidx = (int *)realloc(f->aidx, cap * sizeof(int));
                if (!f->aidx)
                    die("out of memory");
            }
            ix = varix(tokstr);
            f = &fns[fi];
            f->aidx[f->na++] = ix;
            next();
            if (tok != ',')
                break;
            next();
        }
        if (tok != T_NL && tok != ';')
            synerr("syntax error");
    }
    infunc = 1;
    body = parse_list('}');
    infunc = 0;
    if (tok != '}')
        synerr("syntax error");
    f = &fns[fi];
    f->body = body;
    f->defined = 1;
}

/* ---- 実行 ---- */

enum { X_OK, X_BREAK, X_CONT, X_RET, X_ERR };

#define MAXDEPTH 1000

static Num *retval;
static int depth;

static Num *rterr(char *msg)
{
    fflush(stdout);
    fprintf(stderr, "bc1: runtime error: %s\n", msg);
    status = 1;
    return 0;
}

static Num *eval(Node *n);
static int exec(Node *s);

static Num *getlv(Node *n)
{
    switch (n->k) {
    case N_VAR: return ncopy(vars[n->ix].st[vars[n->ix].sp - 1]);
    case N_IBASE: return nsmall((unsigned long)ibase);
    case N_OBASE: return nsmall((unsigned long)obase);
    default: return nalloc(0);
    }
}

/* 値 v (所有を移す) を名前に置く。誤りなら 0 を返し v を捨てる */
static int setlv(Node *n, Num *v)
{
    Var *p;
    long b;
    switch (n->k) {
    case N_VAR:
        p = &vars[n->ix];
        nfree(p->st[p->sp - 1]);
        p->st[p->sp - 1] = v;
        return 1;
    case N_IBASE:
    case N_OBASE:
        if (!tolong(v, &b) || b < 2 || b > 16) {
            nfree(v);
            rterr(n->k == N_IBASE ? "ibase must be from 2 to 16"
                                  : "obase must be from 2 to 16");
            return 0;
        }
        if (n->k == N_IBASE)
            ibase = b;
        else
            obase = b;
        nfree(v);
        return 1;
    default:
        if (!iszero(v)) {
            nfree(v);
            rterr("scale other than 0 is not supported");
            return 0;
        }
        nfree(v);
        return 1;
    }
}

static Num *npow(Num *a, Num *b)
{
    Num *r, *x, *t;
    long e;
    if (!tolong(b, &e))
        return rterr("exponent too large");
    if (e < 0) {
        if (iszero(a))
            return rterr("divide by zero");
        /* scale が 0 なので 1/(a^-e) は |a| が 1 のときだけ 0 でない */
        if (a->n == 1 && a->d[0] == 1) {
            r = nsmall(1);
            r->neg = a->neg && (-e) % 2;
            return r;
        }
        return nalloc(0);
    }
    r = nsmall(1);
    x = ncopy(a);
    while (e > 0) {
        if (e & 1) {
            t = nmul(r, x);
            nfree(r);
            r = t;
        }
        e >>= 1;
        if (e > 0) {
            t = nmul(x, x);
            nfree(x);
            x = t;
        }
    }
    nfree(x);
    return r;
}

/* 二項の算術。a と b は借りるだけ */
static Num *arith(int op, Num *a, Num *b)
{
    Num *q, *r;
    int c;
    switch (op) {
    case '+': case T_ADDEQ: return nadd(a, b);
    case '-': case T_SUBEQ: return nsub(a, b);
    case '*': case T_MULEQ: return nmul(a, b);
    case '/': case T_DIVEQ:
    case '%': case T_MODEQ:
        if (ndivmod(a, b, &q, &r) < 0)
            return rterr(op == '/' || op == T_DIVEQ ? "divide by zero"
                                                    : "modulo by zero");
        if (op == '/' || op == T_DIVEQ) {
            nfree(r);
            return q;
        }
        nfree(q);
        return r;
    case '^': case T_POWEQ: return npow(a, b);
    default:
        c = ncmp(a, b);
        switch (op) {
        case '<': c = c < 0; break;
        case '>': c = c > 0; break;
        case T_LE: c = c <= 0; break;
        case T_GE: c = c >= 0; break;
        case T_EQ: c = c == 0; break;
        default: c = c != 0; break;
        }
        return nsmall((unsigned long)c);
    }
}

/* read(): 標準入力から数を 1 つ読み，その行の残りを捨てる */
static Num *readnum(void)
{
    int c, neg, k;
    char *buf;
    int cap;
    Num *r;
    fflush(stdout);
    do
        c = fgetc(stdin);
    while (c == ' ' || c == '\t' || c == '\n');
    neg = 0;
    if (c == '-') {
        neg = 1;
        c = fgetc(stdin);
    }
    cap = 16;
    buf = (char *)xmalloc(cap);
    k = 0;
    while (isdig(c)) {
        if (k + 1 >= cap) {
            cap *= 2;
            buf = (char *)realloc(buf, cap);
            if (!buf)
                die("out of memory");
        }
        buf[k++] = (char)c;
        c = fgetc(stdin);
    }
    buf[k] = 0;
    while (c != '\n' && c != EOF)
        c = fgetc(stdin);
    if (k == 0) {
        free(buf);
        return rterr("read: no number");
    }
    r = conv(buf, ibase);
    free(buf);
    if (neg && r->n)
        r->neg = 1;
    return r;
}

static Num *call(Node *n)
{
    Func *f;
    Num **vals;
    Node *a;
    int i, na, x;
    Num *r;
    f = &fns[n->ix];
    if (!f->defined) {
        fflush(stdout);
        fprintf(stderr, "bc1: runtime error: function %s is not defined\n",
                f->name);
        status = 1;
        return 0;
    }
    na = 0;
    for (a = n->a; a; a = a->next)
        na++;
    if (na != f->np)
        return rterr("parameter number mismatch");
    if (depth >= MAXDEPTH)
        return rterr("too deep recursion");
    vals = (Num **)xmalloc((unsigned long)(na > 0 ? na : 1) * sizeof(Num *));
    for (i = 0, a = n->a; a; a = a->next, i++) {
        vals[i] = eval(a);
        if (!vals[i]) {
            while (--i >= 0)
                nfree(vals[i]);
            free(vals);
            return 0;
        }
    }
    for (i = 0; i < na; i++)
        vpush(f->pidx[i], vals[i]);
    free(vals);
    for (i = 0; i < f->na; i++)
        vpush(f->aidx[i], nalloc(0));
    depth++;
    x = exec(f->body);
    depth--;
    for (i = f->na - 1; i >= 0; i--)
        vpop(f->aidx[i]);
    for (i = na - 1; i >= 0; i--)
        vpop(f->pidx[i]);
    if (x == X_ERR)
        return 0;
    if (x == X_RET) {
        r = retval;
        retval = 0;
        return r;
    }
    return nalloc(0);
}

static Num *eval(Node *n)
{
    Num *a, *b, *r;
    int t;
    switch (n->k) {
    case N_NUM:
        /* 定数は実行する時の ibase で読む。同じ ibase なら前の値を使う */
        if (!n->num || n->base != ibase) {
            nfree(n->num);
            n->num = conv(n->s, ibase);
            n->base = ibase;
        }
        return ncopy(n->num);
    case N_VAR:
    case N_IBASE:
    case N_OBASE:
    case N_SCALE:
        return getlv(n);
    case N_READ:
        return readnum();
    case N_CALL:
        return call(n);
    case N_NEG:
        a = eval(n->a);
        if (a && a->n)
            a->neg = !a->neg;
        return a;
    case N_NOT:
        a = eval(n->a);
        if (!a)
            return 0;
        t = iszero(a);
        nfree(a);
        return nsmall((unsigned long)t);
    case N_AND:
    case N_OR:
        a = eval(n->a);
        if (!a)
            return 0;
        t = !iszero(a);
        nfree(a);
        if ((n->k == N_AND && !t) || (n->k == N_OR && t))
            return nsmall((unsigned long)t);
        b = eval(n->b);
        if (!b)
            return 0;
        t = !iszero(b);
        nfree(b);
        return nsmall((unsigned long)t);
    case N_BIN:
        a = eval(n->a);
        if (!a)
            return 0;
        b = eval(n->b);
        if (!b) {
            nfree(a);
            return 0;
        }
        r = arith(n->op, a, b);
        nfree(a);
        nfree(b);
        return r;
    case N_ASSIGN:
        b = eval(n->b);
        if (!b)
            return 0;
        if (n->op != '=') {
            a = getlv(n->a);
            r = arith(n->op, a, b);
            nfree(a);
            nfree(b);
            if (!r)
                return 0;
            b = r;
        }
        r = ncopy(b);
        if (!setlv(n->a, b)) {
            nfree(r);
            return 0;
        }
        return r;
    case N_PREINC:
    case N_PREDEC:
    case N_POSTINC:
    case N_POSTDEC:
        a = getlv(n->a);
        b = nsmall(1);
        r = n->k == N_PREINC || n->k == N_POSTINC ? nadd(a, b) : nsub(a, b);
        nfree(b);
        if (n->k == N_PREINC || n->k == N_PREDEC) {
            nfree(a);
            a = ncopy(r);
        }
        if (!setlv(n->a, r)) {
            nfree(a);
            return 0;
        }
        return a;
    default:
        return rterr("internal error");
    }
}

/* 括弧の無い代入 (単項の - と ! を通したものも含む) は印字しない */
static int silent(Node *e)
{
    if (e->paren)
        return 0;
    if (e->k == N_ASSIGN)
        return 1;
    if (e->k == N_NEG || e->k == N_NOT)
        return silent(e->a);
    return 0;
}

/* print の文字列。\ の後の字で脱出する。知らない脱出は 2 字とも出さない */
static void outesc(char *s)
{
    for (; *s; s++) {
        if (*s != '\\') {
            outc(*s);
            continue;
        }
        s++;
        switch (*s) {
        case 'a': outc(7); break;
        case 'b': outc(8); break;
        case 'f': outc(12); break;
        case 'n': outc('\n'); break;
        case 'q': outc('"'); break;
        case 'r': outc(13); break;
        case 't': outc('\t'); break;
        case '\\': outc('\\'); break;
        case 0: return;
        default: break;
        }
    }
}

static void outraw(char *s)
{
    for (; *s; s++)
        outc(*s);
}

static int exec1(Node *s)
{
    Num *v;
    Node *a;
    int x, t;
    switch (s->k) {
    case S_EMPTY:
        return X_OK;
    case S_EXPR:
        v = eval(s->a);
        if (!v)
            return X_ERR;
        if (!silent(s->a)) {
            outnum(v);
            outc('\n');
        }
        nfree(v);
        return X_OK;
    case S_STR:
        outraw(s->s);
        return X_OK;
    case S_PRINT:
        for (a = s->a; a; a = a->next) {
            if (a->k == S_STR) {
                outesc(a->s);
                continue;
            }
            v = eval(a);
            if (!v)
                return X_ERR;
            outnum(v);
            nfree(v);
        }
        return X_OK;
    case S_BLOCK:
        return exec(s->a);
    case S_IF:
        v = eval(s->a);
        if (!v)
            return X_ERR;
        t = !iszero(v);
        nfree(v);
        if (t)
            return exec1(s->b);
        return s->c ? exec1(s->c) : X_OK;
    case S_WHILE:
    case S_FOR:
        if (s->k == S_FOR && s->a) {
            v = eval(s->a);
            if (!v)
                return X_ERR;
            nfree(v);
        }
        for (;;) {
            a = s->k == S_FOR ? s->b : s->a;
            if (a) {
                v = eval(a);
                if (!v)
                    return X_ERR;
                t = !iszero(v);
                nfree(v);
                if (!t)
                    break;
            }
            x = exec1(s->k == S_FOR ? s->d : s->b);
            if (x == X_BREAK)
                break;
            if (x == X_RET || x == X_ERR)
                return x;
            if (s->k == S_FOR && s->c) {
                v = eval(s->c);
                if (!v)
                    return X_ERR;
                nfree(v);
            }
        }
        return X_OK;
    case S_BREAK:
        return X_BREAK;
    case S_CONTINUE:
        return X_CONT;
    case S_RETURN:
        if (s->a) {
            v = eval(s->a);
            if (!v)
                return X_ERR;
        } else {
            v = nalloc(0);
        }
        nfree(retval);
        retval = v;
        return X_RET;
    case S_HALT:
        finish(status);
        return X_OK;
    default:
        rterr("internal error");
        return X_ERR;
    }
}

static int exec(Node *s)
{
    int x;
    for (; s; s = s->next) {
        x = exec1(s);
        if (x != X_OK)
            return x;
    }
    return X_OK;
}

static void usage(void)
{
    fprintf(stderr, "usage: bc1 [-q] [file ...]\n");
    exit(2);
}

int main(int argc, char **argv)
{
    int i;
    char *ll;
    Node *line;
    for (i = 1; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {
        if (strcmp(argv[i], "-q") == 0 || strcmp(argv[i], "--quiet") == 0)
            continue;
        if (strcmp(argv[i], "--") == 0) {
            i++;
            break;
        }
        usage();
    }
    files = argv + i;
    nfiles = argc - i;
    fileix = 0;
    ll = getenv("BC_LINE_LENGTH");
    if (ll) {
        linesize = atoi(ll);
        if (linesize != 0 && linesize < 3)
            linesize = 70;
    }
    opennext();
    next();
    for (;;) {
        while (tok == T_NL)
            next();
        if (tok == T_EOF)
            break;
        if (tok == K_DEFINE) {
            parse_define();
            next();
            if (tok != T_NL && tok != T_EOF)
                synerr("syntax error");
            continue;
        }
        /* 1 行を訳してから実行する。行末の改行を読んだ所で止まるので，
         * 実行中の read() はその次の行から読む */
        line = parse_list(T_NL);
        if (tok != T_NL && tok != T_EOF)
            synerr("syntax error");
        exec(line);
        freetree(line);
        nfree(retval);
        retval = 0;
    }
    finish(status);
    return 0;
}
