/* cxxexpr.h --- ncc2 の C++ の側: 式と多重定義の解決
 * (docs/stage020-cxx.md 3.4 章)
 */

static struct node *cast_expr(void);
static struct node *expr(void);
static struct node *stmt(void);
static struct node *mkstmt(int op);
static struct node *binop(int op, struct node *a, struct node *b);
static struct node *promote(struct node *n);
static void add_local(struct sym *s);
static struct node *mknode(int op, struct type *ty);
static int isclassy(struct type *t);
static struct type *elemtype(struct type *t);
static struct node *mkcallee(struct name *nm, struct sym *s, int isqualified);

/* ==== 宣言子の補助 (実体は cxxdecl.h) ==== */

static int is_paramlist(long i);
static void exception_spec(void);
static struct name *declname(void);
static struct scope *linkage_scope(struct scope *sc);
static struct sym *cxx_redecl(struct name *n, int kind, struct type *ty);
static void merge_defaults(struct type *a, struct type *b);
static void cxx_decls(int inbrace);
static int isconstobj(struct type *t);
static struct name *operator_name(void);
static struct type *simple_type(void);
static struct type *declarator(struct type *base, struct name **name);
static int is_declstart(struct token *t);
static int loopdepth;           /* 入れ子のループと switch の深さ */
static long condend;
struct cleanup;
static struct cleanup *curclean, *loopclean;
static struct sym *global_sym(struct name *n, int kind, struct type *ty, int sclass,
                              struct attrs *at);
static struct node *mkvoid(struct node *e);
static struct node *pick_overload(struct node *n, struct type *lt);
static int derives(struct type *d, struct type *b, i64 *off);
static int derive_depth(struct type *d, struct type *b);
static struct node *subobject(struct node *e, struct type *t, i64 off);
static struct node *adjust_ptr(struct node *p, struct type *to, i64 off);
static struct sym *find_conversion(struct type *c, struct type *t, int *rank);
static struct node *call_conversion(struct node *e, struct sym *s);
static int converting_ctor(struct node *a, struct type *t);
static struct node *to_scalar(struct node *e);
static struct node *to_scalar_for(struct node *e, struct type *want);
static int nontrivial(struct type *t);
static int has_dtor(struct type *t);
static struct node *make_object(struct type *t, struct node **av, int n);
static struct node *mkobj(struct type *t, struct node *call, int isctor);
static struct node *virtual_fn(struct node *lv, struct sym *s);
static struct node *method_ref(struct sym *s);
static struct node *member_of(struct node *obj, struct sym *s, struct type *in, i64 off,
                              int isqualified);
static struct node *implicit_member(struct sym *s, int isq);
static struct node *this_object(void);
static struct node *full_expr(struct node *e);
static struct node *builtin_fn(const char *name);
static struct sym *vtable_sym(struct type *c);
static struct node *construct_base(struct node *lv, struct node **av, int n);
static struct node *assign_object(struct node *l, struct node *r);
static struct node *field_ref(struct node *self, struct member *m);
static void inherit_virtual(struct type *c, struct sym *s);
static void destroy_members(struct type *c, struct node *self, struct node ***tail);
static struct member *find_member(struct type *t, struct name *n, i64 *off);
static void mark_ref(struct sym *s);

static int externc;             /* 今の結合が C か */
static int externone;           /* extern "C" T x; の形 (波括弧の無いもの) の中 */

/* 使い捨ての局所の変数 */
static struct sym *newtemp(struct type *t)
{
    struct sym *s;
    if (!curscope || level == 0)
        perr("関数の外で一時オブジェクトが要る");
    s = xmalloc(sizeof(struct sym));
    s->name = intern(".tmp", 4);
    s->kind = SY_VAR;
    s->ty = unqual(t);
    s->level = level;
    s->file = curfile;
    s->line = curline;
    add_local(s);
    return s;
}

static struct node *mkcomma(struct node *a, struct node *b)
{
    struct node *n = mknode(N_COMMA, b->ty);
    n->a = a;
    n->b = b;
    return n;
}

static struct node *mkassign(struct node *l, struct node *r)
{
    struct node *n = mknode(N_ASSIGN, unqual(l->ty));
    n->a = l;
    n->b = r;
    return n;
}

static struct node *unconst(struct node *lv)
{
    struct node *n;
    if (!lv->ty->qual)
        return lv;
    n = xmalloc(sizeof(struct node));
    *n = *lv;
    n->ty = unqual(lv->ty);
    return n;
}

static struct node *mkcast(struct node *e, struct type *t)
{
    struct node *c = mknode(N_CAST, unqual(t));
    c->a = decay(e);
    return c;
}

/* クラス t が代入演算子のテンプレートを持ち，t でも派生でもない型 r を受けるか。
 * テンプレートは複写の代入にならないので，暗黙の代入とは別に見る (C++98 12.8 の 9) */
static int template_assign(struct type *t, struct type *r)
{
    struct sym *s;
    i64 off;
    if (!iscomplete(t) || !t->sd->sc || (isclassy(r) && derives(r, t, &off)))
        return 0;
    s = lookup_in(t->sd->sc, intern("operator=", 9), 0);
    return s && isfntmpl(s);
}

/* ==== 参照 ==== */

/* 式 r を参照の型 lt に束縛し，指す先への番地を返す。左辺値でないか，型の
 * 変換が要れば，一時オブジェクトを作ってそれを指す (C++98 8.5.3) */
static struct node *bind_ref(struct node *r, struct type *lt)
{
    struct type *t = lt->base;
    struct sym *tmp;
    i64 off;
    if (r->op == N_OVL)
        r = pick_overload(r, t);
    if (isclassy(t) && isclassy(r->ty) && derives(r->ty, t, &off)) {
        if (!is_lvalue(r) && !(t->qual & Q_CONST))
            perr("const でない参照を，左辺値でない式に束縛した");
        return conv(mkaddr(subobject(r, t, off)), ptrto(t));
    }
    if (is_lvalue(r) && sametype(r->ty, t, 1) && !(r->op == N_MEMBER && r->mem->bw >= 0))
        return conv(mkaddr(r), ptrto(t));
    if (t->kind == TY_FUNC && r->ty->kind == TY_FUNC)
        return conv(mkaddr(r), ptrto(t));
    if (isclassy(r->ty)) {
        /* 左辺値参照を返す変換関数は，そのまま束縛できる */
        int rank;
        struct sym *c = find_conversion(r->ty, t, &rank);
        if (c && c->ty->base->kind == TY_REF && sametype(c->ty->base->base, t, 1))
            return conv(mkaddr(call_conversion(r, c)), ptrto(t));
    }
    if (!(t->qual & Q_CONST))
        perr("const でない参照を，左辺値でないか型の違う式に束縛した");
    if (isclassy(t))
        return conv(mkaddr(assign_conv(r, unqual(t))), ptrto(t));
    tmp = newtemp(t);
    return mkcomma(mkassign(mkvar(tmp), assign_conv(r, unqual(t))),
                   conv(mkaddr(mkvar(tmp)), ptrto(t)));
}

/* ==== 多重定義 ==== */

/* s と同じ有効範囲にある同じ名前の関数を順に返す (prev が 0 なら最初) */
static struct sym *next_overload(struct sym *first, struct sym *prev)
{
    struct sym *s;
    if (first->sc && first->sc->kind == SCP_TPARM)
        return prev ? 0 : first;        /* 関数を指す値の仮引数 */
    for (s = prev ? prev->ndecl : first->name->decls; s; s = s->ndecl)
        if (s->sc == first->sc && isfnsym(s))
            return s;
    return 0;
}

static struct sym *real_sym(struct sym *s)
{
    return s->alias_of ? s->alias_of : s;
}

/* 関数の名前を式にする。1 つしか無ければその関数，複数なら N_OVL */
static struct node *mkfuncname(struct sym *s, int isqualified)
{
    struct sym *a = next_overload(s, 0);
    struct node *n;
    if (ispunct_('('))
        return mkcallee(s->name, s, isqualified);
    if (a && !next_overload(s, a) && a->kind == SY_FUNC)
        return mkvar(real_sym(a));
    n = mknode(N_OVL, &ty_void);
    n->sym = s;
    n->val2 = isqualified;
    return n;
}

/* 呼出しの頭に現れた名前。引数依存の探索のために，1 つでも N_OVL にする */
static struct node *mkcallee(struct name *nm, struct sym *s, int isqualified)
{
    struct node *n = mknode(N_OVL, &ty_void);
    n->sym = s;
    n->lname = nm;
    n->val2 = isqualified;
    return n;
}

/* 多重定義の集まり n のうち，関数の型 t に合うもの。無ければ 0 */
static struct sym *match_overload(struct node *n, struct type *t)
{
    struct sym *s, *best = 0;
    if (!n->sym)
        return 0;
    if (!n->targs)
        for (s = next_overload(n->sym, 0); s; s = next_overload(n->sym, s))
            if (s->kind == SY_FUNC && sametype(s->ty, t, 1))
                return real_sym(s);
    if (t->kind != TY_FUNC)
        return 0;
    for (s = next_overload(n->sym, 0); s; s = next_overload(n->sym, s)) {
        struct sym *r = real_sym(s), *f;
        if (r->kind != SY_TEMPLATE)
            continue;
        f = deduce_fntype(r->tmpl, n->targs, n->ntargs, t);
        if (f && sametype(f->ty, t, 1)
            && (!best || more_special(f->finst->tmpl, best->finst->tmpl)))
            best = f;
    }
    return best;
}

/* 型 lt (関数へのポインタか参照) に合うものを選ぶ */
static struct node *pick_overload(struct node *n, struct type *lt)
{
    struct sym *s;
    struct type *t = lt->kind == TY_PTR || lt->kind == TY_REF ? lt->base : lt;
    if (!n->sym)
        error_tok(tok(), "宣言されていない名前", n->lname->s);
    s = next_overload(n->sym, 0);
    if (s && !next_overload(n->sym, s) && s->kind == SY_FUNC)
        return mkvar(real_sym(s));      /* 1 つしか無い */
    s = match_overload(n, t);
    if (!s && n->targs)
        s = explicit_fn(n);
    if (!s)
        error_tok(tok(), "多重定義された関数のどれを指すか決まらない", n->sym->name->s);
    return mkvar(s);
}

/* 実引数 a を仮引数の型 t に渡す時の変換の悪さ。小さいほど良く，-1 は渡せない。
 * 上から: 0 そのまま，1 修飾を足す，4 昇格，8 標準の変換 (C++98 13.3.3.1) */
#define ICS_EXACT 0
#define ICS_QUAL 1
#define ICS_PROMO 4
#define ICS_CONV 8              /* + 派生の深さ (20 まで) の 2 倍 + 修飾を足すなら 1 */
#define ICS_VOIDPTR 60          /* + 修飾を足すなら 1 */
#define ICS_PTRBOOL 64
#define ICS_USER 100            /* 利用者定義の変換 */
#define ICS_ELLIPSIS 400

static int userconv;            /* 利用者定義の変換の中 (2 度は使わない) */
static int noexplicit;          /* explicit の構築子を候補にしない */

static int ics(struct node *a, struct type *t)
{
    struct type *f = a->ty;
    int k, rank;
    if (a->op == N_OVL) {
        struct type *b = t->kind == TY_PTR || t->kind == TY_REF ? t->base : t;
        return match_overload(a, b) ? ICS_EXACT : -1;
    }
    if (t->kind == TY_REF) {
        struct type *b = t->base;
        int lv = is_lvalue(a);
        if (!lv && !(b->qual & Q_CONST)) {
            struct sym *c = isclassy(f) && !userconv ? find_conversion(f, b, &rank) : 0;
            return c && c->ty->base->kind == TY_REF ? ICS_USER : -1;
        }
        if (isclassy(b) && isclassy(f) && (k = derive_depth(f, b)) >= 0) {
            if (f->qual & ~b->qual)
                return -1;
            return k ? ICS_CONV + 2 * k + (f->qual != b->qual) : f->qual == b->qual ? ICS_EXACT : ICS_QUAL;
        }
        if (lv && sametype(f, b, 1)) {
            if (f->qual & ~b->qual)
                return -1;
            return f->qual == b->qual ? ICS_EXACT : ICS_QUAL;
        }
        if (b->kind == TY_FUNC && f->kind == TY_FUNC)
            return sametype(f, b, 1) ? ICS_EXACT : -1;
        if (!(b->qual & Q_CONST))
            return -1;
        return ics(a, unqual(b));
    }
    if (f->kind == TY_ARRAY)
        f = ptrto(f->base);
    else if (f->kind == TY_FUNC)
        f = ptrto(f);
    if (isclassy(t)) {
        if (isclassy(f)) {
            k = derive_depth(f, t);
            if (k >= 0)
                return k ? ICS_CONV + 2 * k : ICS_EXACT;
        }
        if (userconv)
            return -1;
        if (converting_ctor(a, t) >= 0)
            return ICS_USER;
        if (isclassy(f) && find_conversion(f, t, &rank))
            return ICS_USER;
        return -1;
    }
    if (isclassy(f)) {
        if (userconv || !find_conversion(f, t, &rank))
            return -1;
        return ICS_USER + rank;
    }
    if (sametype(f, t, 1))
        return ICS_EXACT;
    if (isarith(f) && t->kind == TY_ENUM)
        return -1;
    if (isarith(f) && isarith(t)) {
        if (isint(f) && sametype(promoted(f), t, 1))
            return ICS_PROMO;
        if (f->kind == TY_FLOAT && t->kind == TY_DOUBLE)
            return ICS_PROMO;
        return ICS_CONV;
    }
    if (t->kind == TY_BOOL)
        return isptr(f) ? ICS_PTRBOOL : -1;
    if (isptr(t)) {
        if (isint(f))
            return is_nullptr(a) ? ICS_CONV : -1;
        if (!isptr(f))
            return -1;
        if (sametype(f->base, t->base, 1))
            return (f->base->qual & ~t->base->qual) == 0 ? ICS_QUAL : -1;
        if (f->base->qual & ~t->base->qual)
            return -1;
        if (isclassy(f->base) && isclassy(t->base)
            && (k = derive_depth(f->base, t->base)) >= 0)
            return ICS_CONV + 2 * k + (f->base->qual != t->base->qual);
        if (t->base->kind == TY_VOID && f->base->kind != TY_FUNC)
            return ICS_VOIDPTR + (f->base->qual != t->base->qual);
        /* T ** から T *const * など，2 段めの修飾を足す変換 */
        if (isptr(f->base) && isptr(t->base) && sametype(f->base->base, t->base->base, 1)
            && (t->base->qual & Q_CONST)
            && (f->base->base->qual & ~t->base->base->qual) == 0)
            return ICS_QUAL;
        return -1;
    }
    return -1;
}

#define MAXARG 64
#define MAXCAND 256

/* 候補 s を n 個の実引数で呼ぶ時の変換の列を r に入れる。呼べなければ 0 */
static int viable(struct sym *s, struct node **av, int n, int *r)
{
    struct param *p = s->ty->params;
    int i;
    if (noexplicit && s->isexplicit)
        return 0;
    for (i = 0; i < n; i++) {
        if (!p) {
            if (!s->ty->variadic)
                return 0;
            r[i] = ICS_ELLIPSIS;
            continue;
        }
        r[i] = ics(av[i], p->ty);
        if (r[i] < 0)
            return 0;
        p = p->next;
    }
    return !p || p->defpos;
}

/* 暗黙の仮引数 (this) にオブジェクト obj を渡す時の変換の悪さ */
static int ics_object(struct sym *s, struct node *obj)
{
    if (s->isstaticmem || s->isctor || !obj)
        return ICS_EXACT;
    if (obj->ty->qual & ~s->ty->memq)
        return -1;
    return obj->ty->qual == s->ty->memq ? ICS_EXACT : ICS_QUAL;
}

/* 変換の列 a が b より良いか: どれも悪くなく，1 つは良い */
static int better(const int *a, const int *b, int n)
{
    int i, win = 0;
    for (i = 0; i < n; i++) {
        if (a[i] > b[i])
            return 0;
        if (a[i] < b[i])
            win = 1;
    }
    return win;
}

/* 候補 s (変換の列 r) が t (同 q) より良いか (C++98 13.3.3)。変換が同じなら，
 * テンプレートでない方，より特殊なテンプレートの方を取る */
static int beats(struct sym *s, const int *r, struct sym *t, const int *q, int n)
{
    int i;
    if (better(r, q, n))
        return 1;
    for (i = 0; i < n; i++)
        if (r[i] != q[i])
            return 0;
    if (!s->finst)
        return t->finst != 0;
    return t->finst && more_special(s->finst->tmpl, t->finst->tmpl);
}

struct cands {
    struct sym *s[MAXCAND];
    int n;
};

/* 候補の並びの中のテンプレートを，実引数で決まる具体化に置き換える */
static void expand_cands(struct cands *c, struct targ *ta, int nt, struct node **av, int n)
{
    int i, k = 0;
    for (i = 0; i < c->n; i++) {
        struct sym *s = c->s[i];
        if (s->kind == SY_TEMPLATE)
            s = deduce_call(s->tmpl, ta, nt, av, n);
        else if (ta)
            s = 0;
        if (s)
            c->s[k++] = s;
    }
    c->n = k;
}

/* first と同じ範囲の同じ名前の関数を候補に足す。lim があれば，その番号より後の
 * 宣言は見ない (テンプレートの中の，引数依存でない探索) */
static void add_cands(struct cands *c, struct sym *first, long lim)
{
    struct sym *s;
    int i;
    for (s = next_overload(first, 0); s; s = next_overload(first, s)) {
        struct sym *t = real_sym(s);
        if (lim && s->sc->kind == SCP_NS && s->ord > lim)
            continue;
        for (i = 0; i < c->n && c->s[i] != t; i++)
            ;
        if (i < c->n)
            continue;           /* using や引数依存の探索で 2 度見えた */
        if (c->n >= MAXCAND)
            perr("多重定義の候補が多すぎる");
        c->s[c->n++] = t;
    }
}

/* 引数依存の名前探索 (C++98 3.4.2): 実引数の型のクラスと列挙が宣言された
 * 名前空間を見る */
static void adl_type(struct cands *c, struct name *n, struct type *t, int depth)
{
    struct scope *sc;
    struct sym *s;
    struct base *b;
    while (t->kind == TY_PTR || t->kind == TY_REF || t->kind == TY_ARRAY)
        t = t->base;
    if (!(isclassy(t) || t->kind == TY_ENUM) || depth > 16)
        return;
    for (sc = t->sd->in; sc && sc->kind != SCP_NS; sc = sc->up)
        ;
    s = sc ? lookup_in(sc, n, 0) : 0;
    if (s && isfnsym(s))
        add_cands(c, s, 0);
    if (isclassy(t) && t->sd->inst) {
        int i;
        for (i = 0; i < t->sd->inst->n; i++)
            if (t->sd->inst->args[i].kind == TA_TYPE)
                adl_type(c, n, t->sd->inst->args[i].ty, depth + 1);
    }
    if (isclassy(t))
        for (b = t->sd->bases; b; b = b->next)
            adl_type(c, n, b->ty, depth + 1);
}

static struct sym *pick_best(struct cands *c, struct node *obj, struct node **av, int n,
                             struct name *nm)
{
    struct sym *best = 0;
    int r[MAXARG + 1], br[MAXARG + 1], i, tie = 0;
    memset(br, 0, sizeof br);
    for (i = 0; i < c->n; i++) {
        struct sym *s = c->s[i];
        if (!viable(s, av, n, r + 1) || (r[0] = ics_object(s, obj)) < 0)
            continue;
        if (!best || beats(s, r, best, br, n + 1)) {
            best = s;
            memcpy(br, r, sizeof r);
            tie = 0;
        } else if (!beats(best, br, s, r, n + 1))
            tie = 1;
    }
    if (!best || !tie)
        return best;
    /* 途中で並んだものより後の候補が良いことがあるので，最良を確かめる */
    for (i = 0; i < c->n; i++) {
        struct sym *s = c->s[i];
        if (s != best && viable(s, av, n, r + 1) && (r[0] = ics_object(s, obj)) >= 0
            && !beats(best, br, s, r, n + 1))
            error_tok(tok(), "多重定義の解決があいまい", nm->s);
    }
    return best;
}

/* 多重定義の解決 (C++98 13.3)。f は N_OVL */
static struct sym *resolve(struct node *f, struct node **av, int n)
{
    struct cands *c = xmalloc(sizeof(struct cands));
    struct name *nm = f->sym ? f->sym->name : f->lname;
    struct sym *best;
    int i;
    if (f->sym)
        add_cands(c, f->sym, lookord);
    /* 区間の中で宣言した関数が見つかれば，引数依存の探索はしない (GCC と同じ) */
    if (!f->val && !f->val2 && !(f->sym && f->sym->isblockfn))
        for (i = 0; i < n; i++)
            adl_type(c, nm, av[i]->ty, 0);
    i = c->n;
    expand_cands(c, f->targs, f->ntargs, av, n);
    best = pick_best(c, f->val ? f->a : 0, av, n, nm);
    if (!best)
        error_tok(tok(), i ? "呼べる関数が無い" : "宣言されていない関数", nm->s);
    free(c);
    return best;
}

/* 関数 f (関数か関数へのポインタの式) を実引数の列で呼ぶ */
static struct node *build_call(struct node *f, struct node **av, int n)
{
    struct type *ft;
    struct node *c, head, *tail = &head;
    struct param *p;
    int i;
    f = decay(f);
    if (!isptr(f->ty) || f->ty->base->kind != TY_FUNC)
        perr("関数でないものを呼んだ");
    ft = f->ty->base;
    head.next = 0;
    p = ft->params;
    for (i = 0; i < n; i++) {
        struct node *a = av[i], *w;
        if (p) {
            if (nontrivial(p->ty)) {
                /* 呼ぶ側が写しを作り，その番地を渡す */
                a = mkaddr(make_object(p->ty, &a, 1));
            } else {
                a = assign_conv(a, p->ty);
                if (isclassy(p->ty) && isclassy(a->ty) && a->ty->sd != p->ty->sd) {
                    i64 off;
                    derives(a->ty, p->ty, &off);
                    a = subobject(a, unqual(p->ty), off);
                }
            }
            p = p->next;
        } else {
            if (!ft->variadic)
                perr("引数が多すぎる");
            a = decay(a);
            if (isint(a->ty))
                a = promote(a);
            else if (a->ty->kind == TY_FLOAT)
                a = conv(a, &ty_double);
        }
        /* 同じ節が 2 度並ばないように (既定の実引数は使い回す)，包んで並べる */
        w = xmalloc(sizeof(struct node));
        *w = *a;
        w->next = 0;
        tail->next = w;
        tail = w;
    }
    for (; p; p = p->next) {
        struct node *w, *a;
        if (!p->defpos)
            perr("引数が少なすぎる");
        a = default_arg(p);
        if (nontrivial(p->ty))
            a = mkaddr(make_object(p->ty, &a, 1));
        else
            a = assign_conv(a, p->ty);
        w = xmalloc(sizeof(struct node));
        *w = *a;
        w->next = 0;
        tail->next = w;
        tail = w;
    }
    c = mknode(N_CALL, ft->base);
    c->a = f;
    c->b = head.next;
    if (ft->base->kind == TY_REF) {
        c->ty = ptrto(ft->base->base);
        return mkderef(c);
    }
    if (nontrivial(ft->base))
        return mkobj(ft->base, c, 0);
    return c;
}

/* メンバ関数 s (式 f) を，this と実引数で呼ぶ */
static struct node *build_method_call(struct node *f, struct sym *s, struct node *self,
                                      struct node **av, int n)
{
    struct node *v[MAXARG + 1];
    int i;
    v[0] = conv(self, s->fty->params->ty);
    for (i = 0; i < n; i++)
        v[i + 1] = av[i];
    return build_call(f, v, n + 1);
}

/* 解決した関数 s を，N_OVL f の持つオブジェクトで呼ぶ */
static struct node *call_member(struct node *f, struct sym *s, struct node **av, int n)
{
    struct node *obj = f->a;
    i64 off = 0;
    if (s->isstaticmem)
        return build_call(mkvar(s), av, n);
    if (!obj)
        error_tok(tok(), "オブジェクトの無いメンバ関数の呼出し", s->name->s);
    derives(obj->ty, s->cls, &off);
    obj = subobject(obj, s->cls, off);
    return build_method_call(s->isvirt && !f->val2 ? virtual_fn(obj, s) : method_ref(s), s,
                             mkaddr(obj), av, n);
}

/* ==== 演算子の多重定義 ==== */

/* 演算子 op を利用者定義の関数で計算する。当たるものが無ければ 0。
 * 単項なら b は 0。av2 は () の実引数 (n2 個) */
static struct node *try_operator(const char *op, struct node *a, struct node *b)
{
    char nb[32];
    struct name *n;
    struct cands *mc, *fc;
    struct sym *s, *ms = 0, *fs = 0;
    struct node *av[2], *f;
    struct type *in;
    i64 off;
    int na = b ? 2 : 1;
    if (a->op == N_OVL || (b && b->op == N_OVL && !isclassy(a->ty)))
        return 0;
    if (!(isclassy(a->ty) || a->ty->kind == TY_ENUM
          || (b && (isclassy(b->ty) || b->ty->kind == TY_ENUM))))
        return 0;
    sprintf(nb, "operator%s", op);
    n = intern(nb, (long)strlen(nb));
    if (!n->decls)
        return 0;
    av[0] = a;
    av[1] = b;
    mc = xmalloc(sizeof(struct cands));
    fc = xmalloc(sizeof(struct cands));
    if (isclassy(a->ty) && iscomplete(a->ty)) {
        s = lookup_class(a->ty, n, &off, &in);
        if (s && isfnsym(s)) {
            add_cands(mc, s, 0);
            expand_cands(mc, 0, 0, av + 1, na - 1);
            ms = pick_best(mc, a, av + 1, na - 1, n);
        }
    }
    {
        struct scope *sc;
        for (sc = curscope; sc; sc = sc->up)
            if (sc->kind == SCP_NS) {
                s = lookup_ns(sc, n, 0);
                if (s && isfnsym(s)) {
                    add_cands(fc, s, lookord);
                    break;
                }
            }
    }
    adl_type(fc, n, a->ty, 0);
    if (b)
        adl_type(fc, n, b->ty, 0);
    expand_cands(fc, 0, 0, av, na);
    fs = pick_best(fc, 0, av, na, n);
    free(mc);
    free(fc);
    if (ms && fs) {
        /* 両方が使える: 変換の列を比べる */
        int mr[3], fr[3];
        viable(ms, av + 1, na - 1, mr + 1);
        mr[0] = ics_object(ms, a);
        viable(fs, av, na, fr);
        if (beats(fs, fr, ms, mr, na))
            ms = 0;
        else if (!beats(ms, mr, fs, fr, na))
            error_tok(tok(), "演算子の解決があいまい", nb);
    }
    if (ms) {
        f = mknode(N_OVL, &ty_void);
        derives(a->ty, ms->cls, &off);
        f->a = subobject(a, ms->cls, off);
        f->sym = ms;
        return call_member(f, ms, av + 1, na - 1);
    }
    if (fs)
        return build_call(mkvar(fs), av, na);
    return 0;
}

static const char *opname(int op)
{
    switch (op) {
    case N_ADD: return "+";
    case N_SUB: return "-";
    case N_MUL: return "*";
    case N_DIV: return "/";
    case N_MOD: return "%";
    case N_SHL: return "<<";
    case N_SHR: return ">>";
    case N_AND: return "&";
    case N_OR: return "|";
    case N_XOR: return "^";
    case N_EQ: return "==";
    case N_NE: return "!=";
    case N_LT: return "<";
    case N_LE: return "<=";
    case N_GT: return ">";
    case N_GE: return ">=";
    case N_LAND: return "&&";
    case N_LOR: return "||";
    }
    return "?";
}

/* ( の後の実引数を読む */
static int read_args(struct node **av)
{
    int n = 0, save = nogt;
    if (accept_p(')'))
        return 0;
    nogt = 0;
    for (;;) {
        if (n >= MAXARG)
            perr("実引数が多すぎる");
        av[n++] = assign_expr();
        if (!accept_p(','))
            break;
    }
    nogt = save;
    expect_p(')');
    return n;
}

static struct node *cxx_call(struct node *f)
{
    struct node *av[MAXARG], *o;
    struct sym *s;
    int n = read_args(av);
    if (f->op != N_OVL && isclassy(f->ty)) {
        /* 関数呼出しの演算子 */
        i64 off;
        struct type *in;
        s = lookup_class(f->ty, intern("operator()", 10), &off, &in);
        if (!s)
            perr("operator() を持たないオブジェクトを呼んだ");
        f = member_of(f, s, in, off, 0);
    }
    if (f->op == N_OVL) {
        s = resolve(f, av, n);
        if (f->val)
            return call_member(f, s, av, n);
        o = mkvar(s);
        return build_call(o, av, n);
    }
    return build_call(f, av, n);
}

/* ==== キャスト ==== */

/* 式 e を型 t へ明示的に変換する */
static struct node *explicit_cast(struct node *e, struct type *t)
{
    struct node *c;
    if (e->op == N_OVL)
        e = pick_overload(e, t);
    if (t->kind == TY_REF) {
        /* 左辺値の読み替え。番地の型を替えて指す */
        i64 off;
        if (!is_lvalue(e))
            return mkderef(bind_ref(e, t));
        if (isclassy(t->base) && isclassy(e->ty) && iscomplete(t->base)
            && iscomplete(e->ty) && t->base->sd != e->ty->sd) {
            if (derives(e->ty, t->base, &off))
                return subobject(e, t->base, off);
            if (derives(t->base, e->ty, &off))
                return mkderef(adjust_ptr(mkaddr(e), ptrto(t->base), -off));
        }
        c = mknode(N_CAST, ptrto(t->base));
        c->a = mkaddr(e);
        return mkderef(c);
    }
    if (isclassy(t)) {
        if (sametype(e->ty, t, 1) && !nontrivial(t))
            return e;
        return make_object(t, &e, 1);
    }
    if (t->kind != TY_VOID && isclassy(e->ty)) {
        int rank;
        struct sym *cf = find_conversion(e->ty, t, &rank);
        if (!cf)
            perr("クラスからの変換が無い");
        e = call_conversion(e, cf);
    }
    if (isptr(t) && isclassy(t->base) && iscomplete(t->base)) {
        /* クラスの階層の上下へのポインタの変換は，番地を動かす */
        i64 off;
        e = decay(e);
        if (isptr(e->ty) && isclassy(e->ty->base) && iscomplete(e->ty->base)
            && e->ty->base->sd != t->base->sd) {
            if (derives(e->ty->base, t->base, &off))
                return adjust_ptr(e, t, off);
            if (derives(t->base, e->ty->base, &off))
                return adjust_ptr(e, t, -off);
        }
    }
    e = decay(e);
    if (t->kind != TY_VOID && !isscalar(e->ty))
        perr("スカラーでないもののキャスト");
    c = conv(e, t);
    if (c == e && t->kind != TY_VOID) {
        c = mknode(N_CAST, unqual(t));
        c->a = e;
    }
    return c;
}

/* T ( の後: 関数形式のキャスト */
static struct node *functional_cast(struct type *t)
{
    struct node *e, *av[MAXARG];
    if (isclassy(t)) {
        int n = read_args(av);
        return make_object(t, av, n);
    }
    if (accept_p(')')) {
        if (t->kind == TY_VOID)
            return explicit_cast(mknum(0, &ty_int), t);
        return conv(mknum(0, &ty_int), t);
    }
    e = expr();
    expect_p(')');
    return explicit_cast(e, t);
}

/* C++ だけの一次式。C と同じ扱いでよければ 0 */
static struct node *cxx_primary(void)
{
    struct token *t = tok();
    struct sym *s;
    struct name *n;
    struct scope *in;
    long end;
    if (t->kind == T_KW) {
        switch (t->id->kw) {
        case K_TRUE: case K_FALSE:
            advance();
            return mknum(t->id->kw == K_TRUE, &ty_bool);
        case K_STATIC_CAST: case K_CONST_CAST: case K_REINTERPRET_CAST: {
            struct type *ty;
            struct node *e;
            advance();
            expect_p('<');
            ty = typename_();
            expect_p('>');
            expect_p('(');
            e = expr();
            expect_p(')');
            return explicit_cast(e, ty);
        }
        case K_DYNAMIC_CAST: case K_TYPEID:
            perr("実行時型情報は扱わない");
            break;
        case K_THROW:
            perr("例外は扱わない");
            break;
        case K_OPERATOR:
            n = operator_name();
            s = lookup(n, 0);
            if (s && s->sc->kind == SCP_CLASS)
                return implicit_member(s, 0);
            if (!s)
                return mkcallee(n, 0, 0);
            return mkfuncname(s, 0);
        case K_THIS: {
            struct node *o = this_object();
            if (!o)
                perr("メンバ関数の外の this");
            advance();
            return conv(mkaddr(o), ptrto(o->ty));
        }
        }
        if (is_typename(t)) {
            /* int (x) や unsigned (x) など，組込みの型の名前によるキャスト */
            struct type *ty = simple_type();
            expect_p('(');
            return functional_cast(ty);
        }
        return 0;
    }
    if (t->kind != T_IDENT && !(t->kind == T_PUNCT && t->punct == P_SCOPE))
        return 0;
    if (t->kind == T_IDENT && strcmp(t->id->s, "__has_trivial_destructor") == 0) {
        struct type *ty;
        advance();
        expect_p('(');
        ty = typename_();
        expect_p(')');
        return mknum(!has_dtor(ty), &ty_bool);
    }
    s = qualified(tp, &end, &n, &in);
    if (!s && !n && in && toks[end].kind == T_KW && toks[end].id->kw == K_OPERATOR) {
        /* A::operator= (...) */
        while (tp < end)
            advance();
        n = operator_name();
        s = lookup_ns(in, n, 0);
        end = tp;
        if (!s && in->cls && strcmp(n->s, "operator=") == 0) {
            /* 宣言の無い代入演算子を名指しで呼ぶ: 暗黙の代入 */
            struct node *self = this_object();
            i64 off;
            if (!self || !derives(self->ty, in->cls, &off))
                perr("基底でないクラスの operator= を呼んだ");
            expect_p('(');
            self = assign_object(subobject(self, in->cls, off), assign_expr());
            expect_p(')');
            return self;
        }
    }
    if (!s && !in && n && strncmp(n->s, "__builtin_", 10) != 0
        && toks[end].kind == T_PUNCT && toks[end].punct == '(') {
        advance();              /* 引数依存の探索だけで見つかるかもしれない */
        return mkcallee(n, 0, 0);
    }
    if (!s) {
        if (in)
            error_tok(t, "有効範囲に無い名前", n ? n->s : 0);
        return 0;               /* 組込み関数・__func__ と，誤りの報告は C の側で */
    }
    if (s->kind == SY_NAMESPACE || (s->kind == SY_TEMPLATE && !isfntmpl(s)))
        error_tok(t, "式に使えない名前", n->s);
    while (tp < end)
        advance();
    if (istypesym(s)) {
        if (!ispunct_('('))
            error_tok(t, "型の名前を式に使った", n->s);
        advance();
        return functional_cast(s->ty);
    }
    if (s->sc && s->sc->kind == SCP_CLASS)
        return implicit_member(s, in != 0);
    if (isfnsym(s))
        return mkfuncname(s, in != 0);
    s = real_sym(s);
    if (s->kind == SY_ENUMC)
        return mknum(s->val, s->ty);
    return mkvar(s);
}

/* ==== 文 ==== */

/* if / while の ( から先。条件に宣言を書ける (C++98 6.4) */
static struct node *cond_decl_stmt(struct node *s, int kw)
{
    struct node *c;
    expect_p('(');
    push_scope();
    if (is_declstart(tok())
        && !(tok()->kind != T_KW && type_at(tp, &condend)
             && toks[condend].kind == T_PUNCT && toks[condend].punct == '(')) {
        struct type *ty = simple_type();
        struct name *n;
        struct sym *v;
        ty = declarator(ty, &n);
        if (!n)
            perr("条件の宣言に名前が無い");
        v = bind(n, SY_VAR, ty);
        add_local(v);
        expect_p('=');
        c = assign_conv(assign_expr(), ty);
        if (ty->kind == TY_REF) {
            struct node *p = mknode(N_VAR, ptrto(ty->base));
            p->sym = v;
            c = mkcomma(mkassign(p, c), mkvar(v));
        } else
            c = mkcomma(mkassign(mkvar(v), c), mkvar(v));
    } else
        c = expr();
    expect_p(')');
    c = full_expr(decay(to_scalar(c)));
    if (!isscalar(c->ty))
        perr("条件がスカラーでない");
    s->a = c;
    if (kw == K_WHILE) {
        loopdepth++;
        s->b = loop_body();
        loopdepth--;
    } else
        s->b = stmt();
    if (kw == K_WHILE)
        ;
    else if (accept_kw(K_ELSE))
        s->c = stmt();
    pop_scope();
    return s;
}
