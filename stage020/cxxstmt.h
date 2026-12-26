/* cxxstmt.h --- ncc2 の C++ の側: 文と変数の初期化 (docs/stage020-cxx.md 4 章) */

static struct cleanup *breakclean;      /* 今のループか switch に入った時の後始末 */

static int declscope_is_class(void)
{
    return cxx && declscope && declscope->kind == SCP_CLASS;
}

static struct node *full_expr_or0(struct node *e)
{
    return e ? full_expr(e) : 0;
}

/* C の結合の memcpy・memset を引く */
static struct node *builtin_fn(const char *name)
{
    struct name *n = intern(name, (long)strlen(name));
    if (!n->gsym || !n->gsym->externc) {
        struct node *f = runtime_fn(name, ptrto(&ty_void), 3);
        struct param *p = f->sym->ty->params->next;
        if (strcmp(name, "memset") == 0)
            p->ty = &ty_int;
        else
            p->ty = ptrto(qualify(&ty_void, Q_CONST));
        p->next->ty = &ty_uint;
        return f;
    }
    return mkvar(n->gsym);
}

/* ==== クラスの並び ==== */

static struct type **allclasses;
static long nallclasses, capallclasses;

static void allclasses_add(struct type *t)
{
    if (nallclasses == capallclasses) {
        capallclasses = capallclasses ? capallclasses * 2 : 256;
        allclasses = xrealloc(allclasses, capallclasses * (long)sizeof(struct type *));
    }
    allclasses[nallclasses++] = t;
}

/* 使われた仮想関数表の中身を作る。1 つでも作れば 1 */
static int finish_vtables(void)
{
    long i;
    int k = 0;
    for (i = 0; i < nallclasses; i++)
        if (allclasses[i]->sd->poly)
            k |= finish_vtable(allclasses[i]);
    return k;
}

/* ==== 式の補い ==== */

/* 番地を取る関数の名前 (& の後ろの N_OVL) */
static struct node *mkfuncname1(struct node *n)
{
    struct sym *s = n->sym ? next_overload(n->sym, 0) : 0;
    if (!s)
        error_tok(tok(), "宣言されていない名前", n->lname ? n->lname->s : 0);
    if (n->targs)
        s = explicit_fn(n);
    else if (next_overload(n->sym, s))
        s = 0;
    if (!s || s->kind == SY_TEMPLATE)
        perr("多重定義された関数のどれを指すか決まらない");
    s = real_sym(s);
    if (s->cls && !s->isstaticmem)
        perr("メンバ関数へのポインタは扱わない");
    return mkvar(s);
}

/* 後始末の要るクラスの ?: 。両方の側が同じ置き場に作る */
static struct node *cond_object(struct node *c, struct node *a, struct node *b)
{
    struct type *t = unqual(a->ty);
    struct sym *v = newtemp(t);
    struct node *n = mknode(N_COND, &ty_void), *l;
    n->a = c;
    l = construct(mkvar(v), &a, 1, 1);
    n->b = mkvoid(l);
    l = construct(mkvar(v), &b, 1, 1);
    n->c = mkvoid(l);
    if (has_dtor(t)) {
        add_temp(v);
        if (temps->flag)
            n = mkcomma(n, mkassign(mkvar(temps->flag), mknum(1, &ty_int)));
    }
    return mkcomma(n, mkvar(v));
}

/* ==== 文 ==== */

/* 今の位置から to までの後始末をしてから，s (break・continue) で出る */
static struct node *leave(struct node *s, struct cleanup *to)
{
    struct node *b, **t;
    if (!cxx || curclean == to)
        return s;
    b = mkstmt(S_BLOCK);
    b->a = cleanups_to(curclean, to);
    for (t = &b->a; *t; t = &(*t)->next)
        ;
    *t = s;
    return b;
}

static struct node *loop_body(void)
{
    struct cleanup *sl = loopclean, *sb = breakclean;
    struct node *s;
    loopclean = breakclean = curclean;
    s = stmt();
    loopclean = sl;
    breakclean = sb;
    return s;
}

static struct node *switch_body(void)
{
    struct cleanup *sb = breakclean;
    struct node *s;
    breakclean = curclean;
    s = stmt();
    breakclean = sb;
    return s;
}

/* return の後。値を求めてから，生きているものを内側から壊す */
static struct node *cxx_return(struct node *s, struct type *rt)
{
    if (!ispunct_(';')) {
        struct node *e = expr();
        if (rt->kind == TY_VOID)
            s->a = full_expr(mkvoid(e));
        else if (nontrivial(rt)) {
            /* 呼ぶ側の用意した置き場に直に作る */
            i64 off;
            if (!isclassy(e->ty) || !derives(e->ty, rt, &off))
                e = assign_conv(e, unqual(rt));
            s->a = full_expr(mkvoid(construct(mknode(N_RETOBJ, unqual(rt)), &e, 1, 1)));
        } else
            s->a = full_expr(assign_conv(e, rt));
    }
    expect_p(';');
    s->b = cleanups_to(curclean, 0);
    return s;
}

/* ==== 変数の初期化 ==== */

/* 初期化子の式で作った使い捨てのオブジェクトの始末。参照に束縛したものは
 * 区間の終わりまで生かす (C++98 12.2)。同じ式の他の一時オブジェクトも
 * 一緒に生かす */
static void wrap_temps(struct node *in, int isref)
{
    struct ient *e;
    if (!temps)
        return;
    if (isref) {
        struct temp *t, *r = 0, *next;
        for (t = temps; t; t = next) {  /* 作った順に積む */
            next = t->next;
            if (t->flag)
                perr("参照の初期化子の条件式の中の一時オブジェクトは扱わない");
            t->next = r;
            r = t;
        }
        temps = 0;
        for (t = r; t; t = t->next)
            push_cleanup(call_dtor(mkvar(t->v), 0));
        return;
    }
    for (e = in->init; e && e->next; e = e->next)
        ;
    if (e)
        e->expr = full_expr(e->expr);
}

/* 変数 lv の「( 実引数 )」か「= 式」か，何もない場合の構築。作る式を返す。
 * 不要なら 0。中括弧の初期化子は呼ぶ側が扱う */
static struct node *init_object(struct node *lv)
{
    struct type *t = unqual(lv->ty);
    if (t->kind == TY_ARRAY)
        return default_construct(lv);
    if (accept_p('(')) {
        struct node *av[MAXARG];
        int n = read_args(av);
        return construct(lv, av, n, 0);
    }
    if (accept_p('=')) {
        struct node *e = assign_expr();
        i64 off;
        if (!isclassy(e->ty) || !derives(e->ty, t, &off))
            e = assign_conv(e, t);
        return construct(lv, &e, 1, 1);
    }
    return default_construct(lv);
}

static int brace_init(void)
{
    return ispunct_('=') && peekn(1)->kind == T_PUNCT && peekn(1)->punct == '{';
}

/* 局所の変数 s の，C には無い形の初期化。扱えば 1 */
static int cxx_local_init(struct sym *s, struct node ***tail)
{
    struct type *t = s->ty;
    struct node *lv = mkvar(s), *e;
    if (isclassy(elemtype(t))) {
        if (brace_init()) {
            struct type *it = t;
            struct node *in = mkstmt(S_INIT);
            advance();
            in->init = parse_initializer(&it, 0);
            s->ty = it;
            wrap_temps(in, 0);
            in->sym = s;
            **tail = in;
            *tail = &in->next;
        } else if ((e = full_expr_or0(init_object(lv))) != 0)
            append(tail, e);
        if (has_dtor(s->ty))
            push_cleanup(call_dtor(mkvar(s), 0));
        return 1;
    }
    if (!accept_p('('))
        return 0;
    if (t->kind == TY_REF) {
        struct node *p = mknode(N_VAR, ptrto(t->base));
        p->sym = s;
        e = mkassign(p, bind_ref(assign_expr(), t));
        wrap_temps(0, 1);
    } else
        e = full_expr(mkassign(unconst(lv), assign_conv(assign_expr(), unqual(t))));
    expect_p(')');
    append(tail, e);
    return 1;
}

/* 単位の動的な初期化をまとめる関数 */
static struct sym *initfn;
static struct node **inittail;

static void in_initfn(struct sym **savefn, int *savelevel)
{
    if (!initfn) {
        struct type *ft = newtype(TY_FUNC, 1, 1);
        ft->base = &ty_void;
        ft->proto = 1;
        initfn = xmalloc(sizeof(struct sym));
        initfn->name = intern("(global init)", 13);
        initfn->label = xstrdup("_GLOBAL__sub_I");
        initfn->kind = SY_FUNC;
        initfn->ty = initfn->fty = ft;
        initfn->sc = globscope;
        initfn->global = 1;
        initfn->sclass = SC_STATIC;
        initfn->defined = 1;
        initfn->file = curfile;
        initfn->line = curline;
        initfn->at.used = 1;
        initfn->body = mkstmt(S_BLOCK);
        inittail = &initfn->body->a;
    }
    if (initfn->emitted)
        perr("動的な初期化が，まとめる関数を出した後に増えた");
    *savefn = curfn;
    *savelevel = level;
    if (!curfn) {
        curfn = initfn;
        level = 1;
    }
}

static int ient_const(struct ient *e)
{
    const char *l;
    i64 v;
    if (e->expr->op == N_STR && e->ty->kind == TY_ARRAY)
        return 1;
    if (isclassy(e->ty))
        return 0;
    if (e->expr->op == N_NUM || eval_int(e->expr, &v))
        return 1;
    return !e->bf && tsize(e->ty) == 4 && eval_addr(e->expr, &l, &v);
}

/* 静的な記憶域の変数 s の初期化。定数で済まない分を文の列にして tail に足す */
static void static_init(struct sym *s, struct node ***tail)
{
    struct node *lv, *c = 0;
    struct type *t = s->ty;
    s->defined = 1;
    if (isclassy(elemtype(t)) && !brace_init()) {
        lv = mkvar(s);
        s->tentative = 1;
        c = full_expr_or0(init_object(lv));
        append(tail, c);
    } else if (ispunct_('=') || ispunct_('(')) {
        struct type *it = t;
        struct ient **p, *rest = 0, **rt = &rest, *e;
        int paren = accept_p('(');
        if (!paren)
            advance();
        if (s->hasinit)
            error_tok(tok(), "変数の再定義", s->name->s);
        s->init = parse_initializer(&it, 1);
        if (paren)
            expect_p(')');
        s->ty = it;
        for (p = &s->init; *p;) {
            e = *p;
            if (ient_const(e)) {
                p = &e->next;
                continue;
            }
            *p = e->next;
            e->next = 0;
            *rt = e;
            rt = &e->next;
        }
        s->hasinit = 1;
        if (!rest)
            s->constinit = s->init;
        else if (temps && t->kind == TY_REF) {
            /* 参照に束縛した一時オブジェクトは，終わりまで生きる。壊さない */
            temps = 0;
        }
        for (e = rest; e; e = e->next) {
            struct node *a = mknode(N_ADDR, ptrto(&ty_uchar)), *d;
            if (e->bf)
                perr("ビットフィールドの動的な初期化は扱わない");
            a->a = mknode(N_VAR, s->ty->kind == TY_REF ? ptrto(s->ty->base) : s->ty);
            a->a->sym = s;
            d = mkderef(mkcast(binop(N_ADD, a, mknum(e->off, &ty_int)), ptrto(unqual(e->ty))));
            c = isclassy(e->ty) ? construct(d, &e->expr, 1, 1) : mkassign(d, e->expr);
            append(tail, full_expr_or0(c));
        }
    } else
        s->tentative = 1;
    if (t->kind != TY_REF && has_dtor(s->ty)) {
        /* 終わりに壊す */
        struct sym *d = special(elemtype(s->ty), SP_DTOR);
        if (s->ty->kind == TY_ARRAY)
            perr("静的なクラスの配列の解体は扱わない");
        append(tail, mkcall(runtime_fn("__cxa_atexit", &ty_int, 3),
                            voidptr(mkaddr(method_ref(d))), voidptr(mkaddr(mkvar(s))),
                            mknum(0, ptrto(&ty_void)), 0, 0));
    }
}

static void cxx_global_init(struct sym *s)
{
    struct sym *savefn;
    struct scope *savesc = curscope;
    int savelevel;
    if (s->sc && s->sc->kind == SCP_CLASS)
        curscope = s->sc;       /* static メンバの初期化子はクラスの中から探す */
    in_initfn(&savefn, &savelevel);
    static_init(s, &inittail);
    curfn = savefn;
    level = savelevel;
    curscope = savesc;
}

/* 局所の static。動的な初期化が要れば，1 度だけ走らせる文を返す */
static struct node *cxx_static_init(struct sym *s)
{
    struct node *b = mkstmt(S_BLOCK), **tail = &b->a, *st, *c;
    struct sym *g;
    char lab[256];
    static_init(s, &tail);
    if (!b->a)
        return 0;
    g = xmalloc(sizeof(struct sym));
    g->name = intern("(guard)", 7);
    g->kind = SY_VAR;
    g->ty = &ty_uchar;
    g->sclass = SC_STATIC;
    g->isstaticlocal = 1;
    g->tentative = g->defined = 1;
    g->file = curfile;
    g->line = curline;
    sprintf(lab, "guard.%.200s", s->label);
    g->label = xstrdup(lab);
    *gtail = g;
    gtail = &g->gnext;
    append(&tail, mkassign(mkvar(g), mknum(1, &ty_uchar)));
    st = mkstmt(S_IF);
    c = mknode(N_EQ, &ty_int);
    c->a = conv(mkvar(g), &ty_int);
    c->b = mknum(0, &ty_int);
    st->a = c;
    st->b = b;
    return st;
}

/* 動的な初期化があれば，それをまとめる関数を出力の対象にする。具体化で増える
 * ことがあるので，ほかの関数をすべて出した後に呼ぶ。足せば 1 */
static int finish_globals(void)
{
    if (!initfn || !initfn->body->a || initfn->referenced)
        return 0;
    *gtail = initfn;
    gtail = &initfn->gnext;
    initfn->referenced = 1;
    return 1;
}
