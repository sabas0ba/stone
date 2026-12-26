/* cxxname.h --- ncc2 の C++ の側: 有効範囲・名前の探索・型の同一・記号の名前
 * (docs/stage020-cxx.md 3.1・3.2 章)
 *
 * ncc2.c が構文解析の前方宣言の後に取り込む。ncc2 は 1 つの翻訳単位であり，
 * このファイルは見通しのために分けただけである。
 *
 * C では名前ごとに今の束縛を 1 つだけ持つ (name.ord / name.tag)。C++ では
 * 名前ごとに，どこかの有効範囲にある宣言をすべて name.decls に並べ，今の
 * 有効範囲から外へ向かって，その範囲に属するものを探す。
 */

/* ==== 型の同一 ==== */

/* 列挙・クラスを区別する。C の compatible は列挙を整数と同じとみなすので，
 * 多重定義の区別には使えない。最上位の修飾は ign が 1 なら見ない */
static int sametype(struct type *a, struct type *b, int ign)
{
    struct param *p, *q;
    if (a == b)
        return 1;
    if (a->kind != b->kind || (!ign && a->qual != b->qual))
        return 0;
    switch (a->kind) {
    case TY_PTR: case TY_REF:
        return sametype(a->base, b->base, 0);
    case TY_ARRAY:
        return (a->len == b->len || a->len < 0 || b->len < 0) && sametype(a->base, b->base, 0);
    case TY_STRUCT: case TY_UNION: case TY_ENUM:
        return a->sd == b->sd;
    case TY_FUNC:
        if (!sametype(a->base, b->base, 0) || a->variadic != b->variadic || a->memq != b->memq)
            return 0;
        for (p = a->params, q = b->params; p && q; p = p->next, q = q->next)
            if (!sametype(p->ty, q->ty, 1))
                return 0;
        return !p && !q;
    }
    return 1;
}

/* 仮引数の並びが同じか (戻り値は見ない) */
static int sameparams(struct type *a, struct type *b)
{
    struct param *p, *q;
    if (a->variadic != b->variadic)
        return 0;
    for (p = a->params, q = b->params; p && q; p = p->next, q = q->next)
        if (!sametype(p->ty, q->ty, 1))
            return 0;
    return !p && !q;
}

static struct type *refto(struct type *t)
{
    struct type *r;
    if (t->kind == TY_REF)
        return t;
    r = newtype(TY_REF, 4, 4);
    r->base = t;
    return r;
}

/* ==== 有効範囲 ==== */

static int istypesym(struct sym *s)
{
    return s && (s->kind == SY_TYPEDEF || (cxx && s->kind == SY_TAG));
}

/* 有効範囲 sc にある n の宣言。変数・関数・typedef を先に，無ければタグを
 * 返す (C++98 3.3.7: 同じ範囲ではタグが隠れる)。tagonly はタグだけを探す */
static struct sym *lookup_in(struct scope *sc, struct name *n, int tagonly)
{
    struct sym *s, *tag = 0, *r = 0;
    for (s = n->decls; s; s = s->ndecl) {
        if (s->sc != sc)
            continue;
        if (s->kind == SY_TAG)
            tag = s;
        else if (!tagonly)
            r = s;      /* 並びは新しい順なので，最初に宣言されたものが残る */
        else if (s->kind == SY_TYPEDEF && isclassy(s->ty))
            tag = s;
    }
    return r ? r : tag;
}

/* 有効範囲 sc と，そこで using namespace されたもの */
static struct sym *lookup_ns(struct scope *sc, struct name *n, int tagonly)
{
    struct sym *s = lookup_in(sc, n, tagonly);
    struct usingns *u;
    if (!s && sc->kind == SCP_CLASS) {
        i64 off;
        struct type *in;
        s = lookup_class(sc->cls, n, &off, &in);    /* 基底の中 */
        return tagonly && s && !istypesym(s) ? 0 : s;
    }
    for (u = sc->usings; u && !s; u = u->next)
        s = lookup_in(u->ns, n, tagonly);
    return s;
}

/* 修飾の無い名前 */
static struct sym *lookup(struct name *n, int tagonly)
{
    struct scope *sc;
    struct sym *s;
    for (sc = curscope; sc; sc = sc->up) {
        s = lookup_ns(sc, n, tagonly);
        if (s)
            return s;
    }
    return 0;
}

/* 通常の名前とタグの今の束縛 (C と C++ の両方で使う) */
static struct sym *ordof(struct name *n)
{
    return cxx ? lookup(n, 0) : n->ord;
}

static struct sym *tagof(struct name *n)
{
    return cxx ? lookup(n, 1) : n->tag;
}

/* 位置 i から [::] 名前 (:: 名前)* を読む。最後の名前の記号を返し，*end に
 * 次の位置を置く。読み進めない。最後の名前の探索が失敗すれば 0 で，*last と
 * *lastsc に名前と探した範囲を残す (範囲が 0 なら修飾が無い) */
static struct sym *qualified(long i, long *end, struct name **last, struct scope **lastsc)
{
    struct scope *in = 0;
    struct sym *s;
    int first = 1;
    if (toks[i].kind == T_PUNCT && toks[i].punct == P_SCOPE) {
        in = globscope;
        i++;
    }
    for (;;) {
        if (toks[i].kind != T_IDENT) {
            *end = i;
            *last = 0;
            *lastsc = in;
            return 0;
        }
        *last = toks[i].id;
        *lastsc = in;
        s = in ? lookup_ns(in, *last, 0) : lookup(*last, 0);
        first = 0;
        i++;
        if (!(toks[i].kind == T_PUNCT && toks[i].punct == P_SCOPE)) {
            *end = i;
            return s;
        }
        if (!s)
            error_tok(&toks[i - 1], "宣言されていない有効範囲", (*last)->s);
        if (s->kind == SY_NAMESPACE)
            in = s->nsscope;
        else if (istypesym(s) && isclassy(s->ty) && s->ty->sd->sc)
            in = s->ty->sd->sc;
        else
            error_tok(&toks[i - 1], "有効範囲でない名前の後ろの ::", (*last)->s);
        i++;
        (void)first;
    }
}

/* 位置 i から始まるのが型の名前なら，その記号を返す (*end は次の位置) */
static struct sym *type_at(long i, long *end)
{
    struct name *n;
    struct scope *sc;
    struct sym *s;
    if (toks[i].kind != T_IDENT && !(toks[i].kind == T_PUNCT && toks[i].punct == P_SCOPE))
        return 0;
    if (toks[i].kind == T_IDENT
        && !(toks[i + 1].kind == T_PUNCT && toks[i + 1].punct == P_SCOPE)) {
        *end = i + 1;
        s = lookup(toks[i].id, 0);
    } else
        s = qualified(i, end, &n, &sc);
    return istypesym(s) ? s : 0;
}

/* ==== 記号の名前の符号化 (Itanium C++ ABI 5.1) ====
 *
 * 2 度目に現れた成分は S_ / S0_ ... に置き換える。成分の同一は，置換えを
 * しない符号化の文字列で比べる */

#define MAXSUBST 64

struct mangler {
    struct buf out;
    char *subst[MAXSUBST];
    int nsubst;
    int full;               /* 置換えをしない (成分の鍵を作る時) */
};

static void mang_type(struct mangler *m, struct type *t);

static int mang_find(struct mangler *m, const char *key)
{
    int i;
    char b[32];
    if (m->full)
        return 0;
    for (i = 0; i < m->nsubst; i++)
        if (strcmp(m->subst[i], key) == 0) {
            static const char dg[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
            if (i == 0)
                bputs(&m->out, "S_");
            else if (i <= 36) {
                sprintf(b, "S%c_", dg[i - 1]);
                bputs(&m->out, b);
            } else {
                sprintf(b, "S%c%c_", dg[(i - 1) / 36], dg[(i - 1) % 36]);
                bputs(&m->out, b);
            }
            return 1;
        }
    return 0;
}

static void mang_add(struct mangler *m, const char *key)
{
    if (m->full)
        return;
    if (m->nsubst >= MAXSUBST)
        fatal_at(curfile, curline, "記号の名前の成分が多すぎる", 0);
    m->subst[m->nsubst++] = xstrdup(key);
}

static void mang_src(struct mangler *m, struct name *n)
{
    bprintf(&m->out, "%d%s", n->len, n->s);
}

/* 有効範囲を前置きとして出す (外側から)。グローバルは何も出さない */
static int isstd(struct scope *sc)
{
    return sc->kind == SCP_NS && sc->up == globscope && sc->name
        && strcmp(sc->name->s, "std") == 0;
}

static char *scope_key(struct scope *sc);

static void mang_scope(struct mangler *m, struct scope *sc)
{
    char *key = 0;
    if (sc == globscope || !sc)
        return;
    if (isstd(sc)) {
        bputs(&m->out, "St");
        return;
    }
    if (!m->full) {
        key = scope_key(sc);
        if (mang_find(m, key))
            return;
    }
    mang_scope(m, sc->up);
    if (sc->kind == SCP_NS && !sc->name)
        bputs(&m->out, "12_GLOBAL__N_1");
    else
        mang_src(m, sc->name);
    if (key)
        mang_add(m, key);
}

/* 成分の鍵: 前置きを置換えなしで並べたもの。クラスの型の鍵も同じ形にする */
static char *scope_key(struct scope *sc)
{
    struct mangler k;
    memset(&k, 0, sizeof k);
    k.full = 1;
    mang_scope(&k, sc);
    return k.out.p ? k.out.p : xstrdup("");
}

static int memq;                /* 符号化しているメンバ関数の修飾 */

/* 有効範囲 sc の名前 n */
static void mang_name(struct mangler *m, struct scope *sc, struct name *n, int local)
{
    while (sc && sc->kind == SCP_BLOCK)
        sc = sc->up;
    if (!sc || sc == globscope || isstd(sc)) {
        if (sc && sc != globscope)
            bputs(&m->out, "St");
        if (local)
            bputs(&m->out, "L");
        mang_src(m, n);
        return;
    }
    bputs(&m->out, memq & Q_CONST ? "NK" : "N");
    mang_scope(m, sc);
    if (local)
        bputs(&m->out, "L");
    mang_src(m, n);
    bputs(&m->out, "E");
}

static void mang_params(struct mangler *m, struct type *f)
{
    struct param *p;
    if (!f->params && !f->variadic)
        bputs(&m->out, "v");
    for (p = f->params; p; p = p->next)
        mang_type(m, unqual(p->ty));
    if (f->variadic)
        bputs(&m->out, "z");
}

static void mang_type(struct mangler *m, struct type *t)
{
    static const char *const bn[] = {
        "v", "b", "c", "a", "h", "s", "t", "i", "j", "l", "m", "x", "y", "f", "d", "e"
    };
    struct mangler k;
    if (!t->qual && t->kind >= TY_VOID && t->kind <= TY_LDOUBLE) {
        bputs(&m->out, bn[t->kind]);
        return;
    }
    if (!m->full) {
        memset(&k, 0, sizeof k);
        k.full = 1;
        mang_type(&k, t);
        if (mang_find(m, k.out.p))
            return;
    }
    if (t->qual) {
        if (t->qual & Q_VOLATILE)
            bputs(&m->out, "V");
        if (t->qual & Q_CONST)
            bputs(&m->out, "K");
        mang_type(m, unqual(t));
    } else
        switch (t->kind) {
        case TY_PTR:
            bputs(&m->out, "P");
            mang_type(m, t->base);
            break;
        case TY_REF:
            bputs(&m->out, "R");
            mang_type(m, t->base);
            break;
        case TY_ARRAY:
            if (t->len >= 0)
                bprintf(&m->out, "A%L_", t->len);
            else
                bputs(&m->out, "A_");
            mang_type(m, t->base);
            break;
        case TY_FUNC:
            bputs(&m->out, "F");
            mang_type(m, t->base);
            mang_params(m, t);
            bputs(&m->out, "E");
            break;
        case TY_STRUCT: case TY_UNION: case TY_ENUM: {
            struct scope *in = t->sd->in;
            struct name *n = t->sd->tag;
            static struct name *anon;
            if (!n) {
                if (!anon)
                    anon = intern("._anon", 6);
                n = anon;
            }
            while (in && in->kind == SCP_BLOCK)
                in = in->up;
            if (m->full) {
                /* 前置きとして現れた時と同じ鍵にする (scope_key) */
                mang_scope(m, in);
                mang_src(m, n);
                return;
            }
            mang_name(m, in, n, 0);
            break;
        }
        default:
            fatal_at(curfile, curline, "符号化できない型", 0);
        }
    if (!m->full)
        mang_add(m, k.out.p);
}

/* 演算子の名前の符号化。nargs は (メンバなら this を含む) 被演算子の数 */
static const char *opcode(const char *op, int nargs)
{
    static const struct { const char *s; const char *one; const char *two; } t[] = {
        { "new", "nw", "nw" }, { "new[]", "na", "na" }, { "delete", "dl", "dl" },
        { "delete[]", "da", "da" }, { "+", "ps", "pl" }, { "-", "ng", "mi" },
        { "*", "de", "ml" }, { "/", 0, "dv" }, { "%", 0, "rm" }, { "^", 0, "eo" },
        { "&", "ad", "an" }, { "|", 0, "or" }, { "~", "co", 0 }, { "!", "nt", 0 },
        { "=", 0, "aS" }, { "<", 0, "lt" }, { ">", 0, "gt" }, { "+=", 0, "pL" },
        { "-=", 0, "mI" }, { "*=", 0, "mL" }, { "/=", 0, "dV" }, { "%=", 0, "rM" },
        { "^=", 0, "eO" }, { "&=", 0, "aN" }, { "|=", 0, "oR" }, { "<<", 0, "ls" },
        { ">>", 0, "rs" }, { "<<=", 0, "lS" }, { ">>=", 0, "rS" }, { "==", 0, "eq" },
        { "!=", 0, "ne" }, { "<=", 0, "le" }, { ">=", 0, "ge" }, { "&&", 0, "aa" },
        { "||", 0, "oo" }, { "++", "pp", "pp" }, { "--", "mm", "mm" }, { ",", 0, "cm" },
        { "->*", 0, "pm" }, { "->", "pt", 0 }, { "()", "cl", "cl" }, { "[]", 0, "ix" },
        { 0, 0, 0 }
    };
    int i;
    for (i = 0; t[i].s; i++)
        if (strcmp(t[i].s, op) == 0) {
            const char *r = nargs == 1 ? t[i].one : t[i].two;
            if (r)
                return r;
        }
    fatal_at(curfile, curline, "符号化できない演算子", op);
    return 0;
}

/* 関数・変数の記号の名前。C の結合のもの・main・グローバルの変数は綴りの
 * まま。それ以外は _Z で始める */
static char *mangle(struct sym *s)
{
    struct mangler m;
    struct name *n = s->name;
    struct scope *sc = s->sc;
    int local = s->sclass == SC_STATIC && sc && sc->kind != SCP_CLASS;
    if (s->isctor || s->isdtor || s->isconv) {
        memset(&m, 0, sizeof m);
        bputs(&m.out, "_ZN");
        if (s->ty->memq & Q_CONST)
            bputs(&m.out, "K");
        mang_scope(&m, sc);
        if (s->isconv) {
            bputs(&m.out, "cv");
            mang_type(&m, s->ty->base);
        } else
            bputs(&m.out, s->isctor ? "C1" : s->isdeleting ? "D0" : "D1");
        bputs(&m.out, "E");
        mang_params(&m, s->ty);
        return m.out.p;
    }
    memset(&m, 0, sizeof m);
    if (s->externc)
        return n->s;
    if (sc == globscope && s->kind == SY_VAR && !local)
        return n->s;
    if (sc == globscope && s->kind == SY_FUNC && strcmp(n->s, "main") == 0)
        return n->s;
    bputs(&m.out, "_Z");
    memq = s->kind == SY_FUNC ? s->ty->memq : 0;
    if (strncmp(n->s, "operator", 8) == 0 && !isidc((unsigned char)n->s[8])) {
        /* 名前を演算子の符号に置き換えて出す */
        struct param *p;
        const char *op = n->s + 8;
        int k = s->cls && !s->isstaticmem;
        for (p = s->ty->params; p; p = p->next)
            k++;
        if (*op == ' ')
            op++;
        if (sc && sc != globscope && !isstd(sc)) {
            bputs(&m.out, memq & Q_CONST ? "NK" : "N");
            mang_scope(&m, sc);
            bputs(&m.out, opcode(op, k));
            bputs(&m.out, "E");
        } else {
            if (sc && sc != globscope)
                bputs(&m.out, "St");
            if (local)
                bputs(&m.out, "L");
            bputs(&m.out, opcode(op, k));
        }
    } else
        mang_name(&m, sc, n, local);
    memq = 0;
    if (s->kind == SY_FUNC)
        mang_params(&m, s->ty);
    return m.out.p;
}

/* 型 t に付く特別な記号 (仮想関数表など) の名前 */
static char *mangle_special(const char *prefix, struct type *t)
{
    struct mangler m;
    memset(&m, 0, sizeof m);
    bputs(&m.out, "_Z");
    bputs(&m.out, prefix);
    mang_type(&m, unqual(t));
    return m.out.p;
}
