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

/* ==== テンプレートの表現 (処理は cxxtmpl.h) ==== */

#define MAXTARG 16

enum { TA_NONE, TA_TYPE, TA_VAL, TA_TMPL, TA_PVAL, TA_OPAQUE };

/* テンプレートの実引数。TA_PVAL は値の仮引数の番号 (型紙だけに現れる) */
struct targ {
    int kind;
    struct type *ty;
    i64 val;
    struct sym *sym;        /* 関数を指す値 */
    struct tmpl *tmpl;
    long pos, end;          /* TA_OPAQUE の字句 */
};

/* 型紙の型の中身 (type.dep) */
struct tdep {
    struct tmpl *tmpl;      /* TY_TID。仮引数のテンプレートなら 0 */
    int tparm;              /* その番号 */
    struct targ *args;
    int n;
    long pos, end;          /* TY_OPAQUE の字句 */
    struct type *prefix;    /* TY_OPAQUE: 最初の :: の前の型 */
    struct targ len;        /* TY_ARRAY: 仮引数に依る長さ */
};

struct tparam {
    struct name *name;
    int kind;               /* TA_TYPE・TA_VAL・TA_TMPL */
    long tpos;              /* TA_VAL: 型の位置 */
    long defpos;            /* 既定の実引数 (0 なら無い) */
    struct tdecl *defin;    /* 既定の実引数を書いた宣言 */
};

/* template <...> に続く宣言の 1 つ */
struct tdecl {
    struct tparam p[MAXTARG];
    int np;
    struct scope *psc;      /* 仮引数を TY_TPARM などに束縛した範囲 */
    struct scope *lex;      /* 宣言のあった範囲 */
    long ord;               /* 宣言の通し番号 */
    long pos;               /* template <...> の次 */
    long npos;              /* 宣言子の名前 (~ か operator のこともある) */
    int special;            /* 1 構築子，2 解体子，3 変換関数 */
    int hasbody;
    int isvar;
    int isstatic, isexplicit;   /* クラスの中の宣言の指定 (外の定義には書かない) */
    struct targ *pat;       /* 部分特殊化・クラスの外の定義の X<...> */
    int npat;
    struct param *params;   /* 関数の仮引数の型紙 */
    struct type *ret;       /* 戻り値の型紙 */
    int variadic;
    struct tdecl *inner;    /* template <...> template <...> の内側 */
    struct name *mname, *nest;      /* クラスの外の定義: メンバの名前と，入れ子のクラス */
    struct tdecl *next;
};

struct inst {
    struct tmpl *tmpl;
    struct targ *args;
    int n;
    struct sym *sym;        /* クラスなら型の名前，関数ならその記号 */
    int explicit_;          /* 明示的な特殊化 */
    struct inst *next;
};

/* 書かれたままの実引数 (既定を補う前) から具体化を引く表 */
struct instkey {
    struct targ *args;
    int n;
    struct inst *in;
    struct instkey *next;
};

struct tmpl {
    struct name *name;
    struct scope *sc;
    int isclass;
    int kind;
    struct type *cls;       /* メンバ関数テンプレートのクラス */
    struct tdecl *def;
    struct tdecl *fwd;      /* 既定の実引数を書いた前の宣言 */
    struct tdecl *partials, *outs;
    struct inst *insts;
    struct instkey *keys;
};

static struct scope *declscope;
static int patmode;             /* 型紙を読んでいる */
static int nogt;                /* > を実引数の並びの終わりとして読む */
static int lazybody;            /* メンバ関数の本体を，使われる時まで読まない */
static int inspec;              /* 明示的な特殊化の宣言子を読んでいる */
static struct targ specargs[MAXTARG];   /* その f<...> の実引数 */
static int nspecargs;
static long lookord;            /* 修飾の無い名前の探索で見る宣言の番号の上限 (0 は無し) */

static int has_dep(struct type *t);
static int samedep(struct type *a, struct type *b);
static int same_targ(struct targ *a, struct targ *b);
static long angle_end(long i);
static long skip_arg(long i, int inangle);
static int dep_value(struct targ *a, int inangle);
static int parse_targs(long i, long *end, struct targ *out);
static struct sym *template_id(struct tmpl *t, int tparm, long i, long *end);
static struct sym *opaque_chain(long start, long i, long *end, struct type *prefix);
static int iscomplete(struct type *t);
static void goto_tok(long i);
static struct sym *explicit_fn(struct node *n);
static struct sym *deduce_fntype(struct tmpl *t, struct targ *ea, int ne, struct type *ft);
static struct sym *deduce_call(struct tmpl *t, struct targ *ea, int ne, struct node **av, int n);
static struct sym *deduce_conv(struct tmpl *t, struct type *to);
static int more_special(struct tmpl *a, struct tmpl *b);
static void read_fn_targs(struct node *n);
static struct node *default_arg(struct param *p);
static int from_template(struct type *c);
static void template_decl(struct type *cls);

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
    case TY_TPARM: case TY_TID: case TY_OPAQUE:
        return samedep(a, b);
    case TY_PTR: case TY_REF:
        return sametype(a->base, b->base, 0);
    case TY_ARRAY:
        if (a->dep || b->dep)
            return samedep(a, b) && sametype(a->base, b->base, 0);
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
static long ordlim;             /* この番号より後の宣言を見ない (0 は無し) */

static struct sym *lookup_in(struct scope *sc, struct name *n, int tagonly)
{
    struct sym *s, *tag = 0, *r = 0;
    if (sc->kind == SCP_TPARM) {
        for (s = sc->syms; s && s->name != n; s = s->scopenext)
            ;
        return tagonly && s && s->kind != SY_TYPEDEF ? 0 : s;
    }
    for (s = n->decls; s; s = s->ndecl) {
        if (s->sc != sc || (ordlim && s->ord > ordlim))
            continue;
        if (s->kind == SY_TAG || s->isinjected)
            tag = s;            /* クラス自身の名前も，同名のメンバに隠れる */
        else if (!tagonly)
            r = s;      /* 並びは新しい順なので，最初に宣言されたものが残る */
        else if (s->kind == SY_TYPEDEF && isclassy(s->ty))
            tag = s;
        else if (s->kind == SY_NAMESPACE && tagonly == 2)
            tag = s;            /* :: の前 */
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
        ordlim = sc->kind == SCP_NS && !tagonly ? lookord : 0;
        s = lookup_ns(sc, n, tagonly);
        ordlim = 0;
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

static int isfntmpl(struct sym *s)
{
    return s->kind == SY_TEMPLATE && s->tmpl && !s->tmpl->isclass;
}

/* 関数か関数テンプレートの名前か */
static int isfnsym(struct sym *s)
{
    return s->kind == SY_FUNC || isfntmpl(s);
}

/* 位置 i から [::] 名前[<...>] (:: 名前[<...>])* を読む。最後の名前の記号を
 * 返し，*end に次の位置を置く。読み進めない。最後の名前の探索が失敗すれば 0 で，
 * *last と *lastsc に名前と探した範囲を残す (範囲が 0 なら修飾が無い)。
 * 関数テンプレートの <...> は読まない */
static struct sym *qualified(long i, long *end, struct name **last, struct scope **lastsc)
{
    struct scope *in = 0;
    struct sym *s;
    long start = i;
    if (toks[i].kind == T_PUNCT && toks[i].punct == P_SCOPE) {
        in = globscope;
        i++;
    }
    for (;;) {
        if (toks[i].kind == T_KW && toks[i].id->kw == K_TEMPLATE)
            i++;
        if (toks[i].kind != T_IDENT) {
            *end = i;
            *last = 0;
            *lastsc = in;
            return 0;
        }
        *last = toks[i].id;
        *lastsc = in;
        s = in ? lookup_ns(in, *last, 0) : lookup(*last, 0);
        i++;
        if (s && toks[i].kind == T_PUNCT && toks[i].punct == P_SCOPE
            && s->kind != SY_NAMESPACE && !istypesym(s))
            /* :: の前では，変数や関数の名前を見ない (C++98 3.4.3) */
            s = in ? lookup_ns(in, *last, 2) : lookup(*last, 2);
        if (s && toks[i].kind == T_PUNCT && toks[i].punct == '<') {
            if (s->kind == SY_TEMPLATE && (!s->tmpl || s->tmpl->isclass))
                s = template_id(s->tmpl, (int)s->val, i, &i);
            else if (s->isinjected && s->ty->sd->inst)
                s = template_id(s->ty->sd->inst->tmpl, 0, i, &i);
        }
        if (!(toks[i].kind == T_PUNCT && toks[i].punct == P_SCOPE)) {
            *end = i;
            return s;
        }
        if (!s)
            error_tok(&toks[i - 1], "宣言されていない有効範囲", (*last)->s);
        if (patmode && istypesym(s) && has_dep(s->ty)) {
            s = opaque_chain(start, i, end, s->ty);
            return start > 0 && toks[start - 1].kind == T_KW
                && toks[start - 1].id->kw == K_TYPENAME ? s : 0;
        }
        if (s->kind == SY_NAMESPACE)
            in = s->nsscope;
        else if (istypesym(s) && isclassy(s->ty)) {
            iscomplete(s->ty);
            in = s->ty->sd->sc;
            if (!in)
                error_tok(&toks[i - 1], "不完全なクラスの後ろの ::", (*last)->s);
        } else
            error_tok(&toks[i - 1], "有効範囲でない名前の後ろの ::", (*last)->s);
        i++;
    }
}

/* 位置 i から始まるのが型の名前なら，その記号を返す (*end は次の位置) */
static struct sym *type_at(long i, long *end)
{
    struct name *n;
    struct scope *sc;
    struct sym *s;
    struct token *t = &toks[i], *u = t + 1;
    if (t->kind != T_IDENT && !(t->kind == T_PUNCT && t->punct == P_SCOPE))
        return 0;
    if (t->kind == T_IDENT && !(u->kind == T_PUNCT && u->punct == P_SCOPE)) {
        *end = i + 1;
        s = lookup(t->id, 0);
        if (s && u->kind == T_PUNCT && u->punct == '<'
            && ((s->kind == SY_TEMPLATE && !isfntmpl(s)) || (s->isinjected && s->ty->sd->inst)))
            s = qualified(i, end, &n, &sc);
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
static void mang_targs(struct mangler *m, struct targ *a, int n);
static void mang_tname(struct mangler *m, struct scope *sc, const char *comp);
static char *mangle(struct sym *s);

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

/* 前置きになる範囲まで外へ出る。テンプレートの仮引数と区間は現れない */
static struct scope *mang_up(struct scope *sc)
{
    sc = sc->kind == SCP_CLASS ? sc->cls->sd->in : sc->up;
    while (sc && (sc->kind == SCP_BLOCK || sc->kind == SCP_TPARM))
        sc = sc->up;
    return sc;
}

static char *src_comp(struct name *n)
{
    struct buf b;
    memset(&b, 0, sizeof b);
    bprintf(&b, "%d%s", n->len, n->s);
    return b.p;
}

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
    if (sc->kind == SCP_CLASS && sc->cls->sd->inst) {
        mang_tname(m, mang_up(sc), src_comp(sc->name));
        mang_targs(m, sc->cls->sd->inst->args, sc->cls->sd->inst->n);
    } else {
        mang_scope(m, mang_up(sc));
        if (sc->kind == SCP_NS && !sc->name)
            bputs(&m->out, "12_GLOBAL__N_1");
        else
            mang_src(m, sc->name);
    }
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

/* テンプレートの名前 (実引数の前まで)。comp は最後の成分の符号 */
static void mang_tname(struct mangler *m, struct scope *sc, const char *comp)
{
    struct buf b;
    char *k = sc ? scope_key(sc) : xstrdup("");
    memset(&b, 0, sizeof b);
    bputs(&b, k);
    bputs(&b, comp);
    if (mang_find(m, b.p))
        return;
    mang_scope(m, sc);
    bputs(&m->out, comp);
    mang_add(m, b.p);
}

static void mang_num(struct mangler *m, i64 v)
{
    char b[32];
    if (v < 0) {
        bputs(&m->out, "n");
        v = -v;
    }
    bputs(&m->out, i64str(v, b));
}

/* 番号 i のテンプレートの仮引数 (T_・T0_・...) */
static void mang_tparm(struct mangler *m, i64 i)
{
    bputs(&m->out, "T");
    if (i > 0)
        mang_num(m, i - 1);
    bputs(&m->out, "_");
}

/* 式の字句の列を，そのまま名前にする。GCC は式を木として符号化するので，この形の
 * 名前だけは GCC と一致しない (docs/stage020-cxx.md 3.2) */
static void mang_toks(struct mangler *m, long i, long end)
{
    struct buf b;
    const char *p;
    memset(&b, 0, sizeof b);
    for (; i < end; i++) {
        char d[48];
        switch (toks[i].kind) {
        case T_IDENT: case T_KW:
            sprintf(d, "%d", toks[i].id->len);
            bputs(&b, d);
            bputs(&b, toks[i].id->s);
            break;
        case T_PUNCT:
            sprintf(d, "_%x", (unsigned)toks[i].punct);
            bputs(&b, d);
            break;
        default:
            sprintf(d, "_L%lx", (unsigned long)toks[i].val);
            bputs(&b, d);
        }
    }
    p = b.p ? b.p : "";
    bprintf(&m->out, "u%d%s", (int)strlen(p), p);
}

static void mang_targs(struct mangler *m, struct targ *a, int n)
{
    int i;
    bputs(&m->out, "I");
    for (i = 0; i < n; i++, a++)
        switch (a->kind) {
        case TA_TYPE:
            mang_type(m, a->ty);
            break;
        case TA_VAL:
            if (a->sym) {
                bprintf(&m->out, "XadL_Z%sEE", mangle(a->sym) + 2);
                break;
            }
            bputs(&m->out, "L");
            mang_type(m, unqual(a->ty));
            mang_num(m, a->val);
            bputs(&m->out, "E");
            break;
        case TA_TMPL:
            if (m->full || a->tmpl->sc == globscope || isstd(a->tmpl->sc))
                mang_tname(m, a->tmpl->sc, src_comp(a->tmpl->name));
            else {
                bputs(&m->out, "N");
                mang_tname(m, a->tmpl->sc, src_comp(a->tmpl->name));
                bputs(&m->out, "E");
            }
            break;
        case TA_PVAL:
            bputs(&m->out, "X");
            mang_tparm(m, a->val);
            bputs(&m->out, "E");
            break;
        default:
            mang_toks(m, a->pos, a->end);
        }
    bputs(&m->out, "E");
}

static int memq;                /* 符号化しているメンバ関数の修飾 */

/* 有効範囲 sc の，符号 comp の名前。in があればその実引数を付ける */
static void mang_name(struct mangler *m, struct scope *sc, const char *comp, int local,
                      struct inst *in)
{
    struct buf b;
    int nested;
    while (sc && (sc->kind == SCP_BLOCK || sc->kind == SCP_TPARM))
        sc = sc->up;
    nested = sc && sc != globscope && !isstd(sc);
    memset(&b, 0, sizeof b);
    if (local)
        bputs(&b, "L");
    bputs(&b, comp);
    if (nested)
        bputs(&m->out, memq & Q_CONST ? "NK" : "N");
    if (in) {
        mang_tname(m, sc, b.p);
        mang_targs(m, in->args, in->n);
    } else {
        mang_scope(m, sc);
        bputs(&m->out, b.p);
    }
    if (nested)
        bputs(&m->out, "E");
}

static void mang_params(struct mangler *m, struct param *p, int variadic)
{
    if (!p && !variadic)
        bputs(&m->out, "v");
    for (; p; p = p->next)
        mang_type(m, unqual(p->ty));
    if (variadic)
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
            if (t->dep) {
                /* 仮引数に依る長さ */
                bputs(&m->out, "A");
                if (t->dep->len.kind == TA_PVAL)
                    mang_tparm(m, t->dep->len.val);
                else
                    mang_toks(m, t->dep->len.pos, t->dep->len.end);
                bputs(&m->out, "_");
            } else if (t->len >= 0)
                bprintf(&m->out, "A%L_", t->len);
            else
                bputs(&m->out, "A_");
            mang_type(m, t->base);
            break;
        case TY_FUNC:
            bputs(&m->out, "F");
            mang_type(m, t->base);
            mang_params(m, t->params, t->variadic);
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
                if (t->sd->inst)
                    mang_targs(m, t->sd->inst->args, t->sd->inst->n);
                return;
            }
            {
                int q = memq;
                memq = 0;
                mang_name(m, in, src_comp(n), 0, t->sd->inst);
                memq = q;
            }
            break;
        }
        case TY_TPARM:
            mang_tparm(m, t->dep->tparm);
            break;
        case TY_TID:
            if (!t->dep->tmpl) {
                mang_tparm(m, t->dep->tparm);
                mang_targs(m, t->dep->args, t->dep->n);
            } else {
                struct tmpl *tm = t->dep->tmpl;
                int nested = !m->full && tm->sc != globscope && !isstd(tm->sc);
                if (nested)
                    bputs(&m->out, "N");
                mang_tname(m, tm->sc, src_comp(tm->name));
                mang_targs(m, t->dep->args, t->dep->n);
                if (nested)
                    bputs(&m->out, "E");
            }
            break;
        case TY_OPAQUE: {
            /* typename X<T>::a::b */
            long i = t->dep->pos;
            int simple = 1;
            while (!(toks[i].kind == T_PUNCT && toks[i].punct == P_SCOPE && i > t->dep->pos))
                i = toks[i + 1].kind == T_PUNCT && toks[i + 1].punct == '<' ? angle_end(i + 1)
                    : i + 1;
            {
                long k;
                for (k = i; k < t->dep->end; k += 2)
                    if (toks[k + 1].kind != T_IDENT || k + 2 > t->dep->end)
                        simple = 0;
            }
            if (!simple) {
                mang_toks(m, t->dep->pos, t->dep->end);
                break;
            }
            bputs(&m->out, "N");
            mang_type(m, t->dep->prefix);
            for (; i < t->dep->end; i += 2)
                mang_src(m, toks[i + 1].id);
            bputs(&m->out, "E");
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

static int mang_base;           /* 構築子・解体子を，基底のための入口の名前にする */

/* 関数・変数の記号の名前。C の結合のもの・main・グローバルの変数は綴りの
 * まま。それ以外は _Z で始める */
static char *mangle(struct sym *s)
{
    struct mangler m;
    struct name *n = s->name;
    struct scope *sc = s->sc;
    int local = s->sclass == SC_STATIC && sc && sc->kind != SCP_CLASS;
    memset(&m, 0, sizeof m);
    if (s->isconv) {
        bputs(&m.out, "_ZN");
        if (s->ty->memq & Q_CONST)
            bputs(&m.out, "K");
        mang_scope(&m, sc);
        bputs(&m.out, "cv");
        mang_type(&m, s->ty->base);
        bputs(&m.out, "E");
        mang_params(&m, s->ty->params, s->ty->variadic);
        return m.out.p;
    }
    if (s->externc)
        return n->s;
    if (sc == globscope && s->kind == SY_VAR && !local)
        return n->s;
    if (sc == globscope && s->kind == SY_FUNC && strcmp(n->s, "main") == 0)
        return n->s;
    bputs(&m.out, "_Z");
    memq = s->kind == SY_FUNC ? s->ty->memq : 0;
    if (s->isctor || s->isdtor)
        mang_name(&m, sc, s->isctor ? mang_base ? "C2" : "C1"
                  : s->isdeleting ? "D0" : mang_base ? "D2" : "D1", 0, s->finst);
    else if (strncmp(n->s, "operator", 8) == 0 && !isidc((unsigned char)n->s[8])) {
        /* 名前を演算子の符号に置き換えて出す */
        struct param *p;
        const char *op = n->s + 8;
        int k = s->cls && !s->isstaticmem;
        for (p = s->ty->params; p; p = p->next)
            k++;
        if (*op == ' ')
            op++;
        mang_name(&m, sc, opcode(op, k), local, s->finst);
    } else
        mang_name(&m, sc, src_comp(n), local, s->finst);
    memq = 0;
    if (s->kind == SY_FUNC && s->finst) {
        /* テンプレートの具体化は，戻り値の型と，仮引数のままの型を持つ
         * (Itanium C++ ABI 5.1.5) */
        struct tdecl *d = s->finst->tmpl->def;
        if (!s->isctor)
            mang_type(&m, d->ret);
        mang_params(&m, d->params, d->variadic);
    } else if (s->kind == SY_FUNC)
        mang_params(&m, s->ty->params, s->ty->variadic);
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
