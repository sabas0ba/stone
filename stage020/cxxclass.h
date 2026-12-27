/* cxxclass.h --- ncc2 の C++ の側: クラス (docs/stage020-cxx.md 4 章)
 *
 * クラスの値を作る式 (クラスを返す呼出し・T (...)) は，N_OBJ の節にする。
 * N_OBJ は「置き場 sym を作る呼出し a」であり，そのまま使えば使い捨ての
 * 置き場を指し，初期化に使えば置き場を行き先に差し替えて直に作る
 * (複写の省略)。
 */

/* ==== 後始末 ==== */

/* 区間を出る時に走らせる式の並び。内側のものほど前にある */
struct cleanup {
    struct node *act;
    struct cleanup *up;
};

static struct cleanup *curclean;        /* 今の位置で生きているもの */
static struct cleanup *loopclean;       /* 今のループか switch に入った時のもの */

static void push_cleanup(struct node *act)
{
    struct cleanup *c = xmalloc(sizeof(struct cleanup));
    c->act = act;
    c->up = curclean;
    curclean = c;
}

/* curclean から to までの後始末を文の列にする */
static struct node *cleanups_to(struct cleanup *from, struct cleanup *to)
{
    struct cleanup *c;
    struct node *head = 0, **tail = &head;
    for (c = from; c && c != to; c = c->up) {
        struct node *s = mkstmt(S_EXPR);
        s->a = c->act;
        *tail = s;
        tail = &s->next;
    }
    return head;
}

/* 式の途中で作った使い捨てのオブジェクト。式の全体が終わる所で壊す */
struct temp {
    struct sym *v;
    struct sym *flag;       /* ?: && || の片側で作るもの: 作ったかの旗 */
    struct temp *next;
};

static struct temp *temps;
static int condnest;        /* ?: && || の片側を読んでいる深さ */

static struct node *call_dtor(struct node *lv, int isvirtual);

static void add_temp(struct sym *v)
{
    struct temp *t = xmalloc(sizeof(struct temp));
    t->v = v;
    if (condnest > 0)
        t->flag = newtemp(&ty_int);
    t->next = temps;
    temps = t;
}

static void drop_temp(struct sym *v)
{
    struct temp **p;
    for (p = &temps; *p; p = &(*p)->next)
        if ((*p)->v == v) {
            *p = (*p)->next;
            return;
        }
}

/* 式の全体 e を，使い捨てのオブジェクトの後始末で包む */
static struct node *full_expr(struct node *e)
{
    struct node *n, **bt, **ct;
    struct temp *t;
    if (!cxx || !temps)
        return e;
    n = mknode(N_CLEANUP, e->ty);
    n->a = e;
    bt = &n->b;
    ct = &n->c;
    for (t = temps; t; t = t->next) {
        struct node *d = call_dtor(mkvar(t->v), 0), *s = mkstmt(S_EXPR);
        if (!d)
            continue;
        if (t->flag) {
            struct node *z = mkstmt(S_EXPR), *c = mkstmt(S_IF);
            z->a = mkassign(mkvar(t->flag), mknum(0, &ty_int));
            *ct = z;
            ct = &z->next;
            s->a = d;
            c->a = mkvar(t->flag);
            c->b = s;
            s = c;
        } else
            s->a = d;
        *bt = s;
        bt = &s->next;
    }
    temps = 0;
    return n->b ? n : e;
}

/* ==== クラスの中の探索 ==== */

/* クラス t とその基底から n を探す。*off に基底までの位置，*in に見つけた
 * クラスを置く */
static struct sym *lookup_class(struct type *t, struct name *n, i64 *off, struct type **in)
{
    struct sym *s;
    struct base *b;
    i64 o;
    iscomplete(t);
    if (!t->sd->sc)
        return 0;
    s = lookup_in(t->sd->sc, n, 0);
    if (s) {
        *off = 0;
        *in = t;
        return s;
    }
    for (b = t->sd->bases; b; b = b->next) {
        s = lookup_class(b->ty, n, &o, in);
        if (s) {
            *off = b->off + o;
            return s;
        }
    }
    return 0;
}

/* d が b と同じか，b から派生したクラスなら 1。*off に b の位置 */
static int derives(struct type *d, struct type *b, i64 *off)
{
    struct base *p;
    i64 o;
    if (d->sd == b->sd) {
        *off = 0;
        return 1;
    }
    iscomplete(d);
    for (p = d->sd->bases; p; p = p->next)
        if (derives(p->ty, b, &o)) {
            *off = p->off + o;
            return 1;
        }
    return 0;
}

/* 派生の深さ (変換の良し悪しに使う)。派生していなければ -1 */
static int derive_depth(struct type *d, struct type *b)
{
    struct base *p;
    if (d->sd == b->sd)
        return 0;
    iscomplete(d);
    for (p = d->sd->bases; p; p = p->next) {
        int k = derive_depth(p->ty, b);
        if (k >= 0)
            return k + 1;
    }
    return -1;
}

/* 左辺値 e (クラス) の，位置 off にある型 t の部分 */
static struct node *subobject(struct node *e, struct type *t, i64 off)
{
    static struct member basemem;
    struct node *n;
    if (off == 0 && sametype(e->ty, t, 1) && e->ty->qual == t->qual)
        return e;
    basemem.bw = -1;
    n = mknode(N_MEMBER, qualify(t, e->ty->qual));
    n->a = e;
    n->mem = &basemem;
    n->val = off;
    return n;
}

/* 派生クラスへのポインタ p を基底 (か，off が負なら派生) へのポインタにする。
 * 0 は 0 のまま */
static struct node *adjust_ptr(struct node *p, struct type *to, i64 off)
{
    struct node *n;
    if (off == 0) {
        n = mknode(N_CAST, unqual(to));
        n->a = p;
        return n;
    }
    n = mknode(N_ADJPTR, unqual(to));
    n->a = p;
    n->val = off;
    return n;
}

/* ==== this ==== */

static struct name *thisname(void)
{
    static struct name *n;
    if (!n)
        n = intern("this", 4);
    return n;
}

/* メンバ関数の中の *this。外なら 0 */
static struct node *this_object(void)
{
    struct sym *s;
    if (!curfn || !curfn->cls || curfn->isstaticmem)
        return 0;
    for (s = curfn->params; s; s = s->pnext)
        if (s->name == thisname())
            return mkderef(mkvar(s));
    return 0;
}

/* ==== メンバの参照 ==== */

/* メンバ関数の式。型は this を最初の仮引数に持つもの */
static struct node *method_ref(struct sym *s)
{
    struct node *n = mknode(N_VAR, s->fty);
    n->sym = s;
    return n;
}

/* オブジェクト obj (左辺値かクラスの値) の，クラス in の位置 off にある記号 s */
static struct node *member_of(struct node *obj, struct sym *s, struct type *in, i64 off,
                              int isqualified)
{
    struct node *n;
    if (s->alias_of && s->alias_of->sc && s->alias_of->sc->kind == SCP_CLASS)
        s = s->alias_of;
    switch (s->kind) {
    case SY_ENUMC:
        return mknum(s->val, s->ty);
    case SY_VAR:
        return mkvar(s);
    case SY_FIELD: {
        i64 mo;
        struct member *m = find_member(in, s->name, &mo);
        struct type *t;
        if (!m)
            error_tok(tok(), "成員が無い", s->name->s);
        t = m->ty;
        n = mknode(N_MEMBER, t);
        n->a = obj;
        n->mem = m;
        n->val = off + mo;
        if (t->kind == TY_REF) {
            n->ty = ptrto(t->base);
            return mkderef(n);
        }
        if (!s->ismutable)
            n->ty = qualify(t, obj->ty->qual);
        return n;
    }
    case SY_FUNC: case SY_TEMPLATE:
        n = mknode(N_OVL, &ty_void);
        n->sym = s;
        n->a = subobject(obj, in, off);
        n->val2 = isqualified;
        n->val = 1;             /* メンバ */
        return n;
    }
    error_tok(tok(), "メンバとして使えない名前", s->name->s);
    return 0;
}

static struct node *cxx_member(struct node *obj);

/* . か -> の後を読む */
static struct node *cxx_member(struct node *obj)
{
    struct token *t = tok();
    struct type *ot = obj->ty, *in = 0;
    struct name *n;
    struct sym *s;
    i64 off = 0;
    int isq = 0;
    accept_kw(K_TEMPLATE);
    if (!isclassy(ot)) {
        /* x.~T (): スカラーの擬似解体子は何もしない */
        while (!ispunct_('~') && tok()->kind != T_EOF && !ispunct_(';'))
            advance();
        expect_p('~');
        advance();
        expect_p('(');
        expect_p(')');
        return mkvoid(obj);
    }
    if (!iscomplete(ot))
        perr("不完全なクラスのメンバを引いた");
    if (accept_p('~')) {
        advance();
        expect_p('(');
        expect_p(')');
        {
            struct node *d = call_dtor(obj, 1);
            return d ? d : mkvoid(mkaddr(obj));
        }
    }
    if (tok()->kind == T_IDENT && peekn(1)->kind == T_PUNCT && peekn(1)->punct == P_SCOPE) {
        /* obj.B::f: B の中から探し，仮想の呼出しにしない */
        struct scope *sc;
        long end;
        i64 bo;
        s = qualified(tp, &end, &n, &sc);
        while (tp < end)
            advance();
        if (!s && iskw(K_OPERATOR)) {
            n = operator_name();
            s = lookup_ns(sc, n, 0);
        }
        if (!s || !sc || sc->kind != SCP_CLASS || !s->sc->cls
            || !derives(ot, s->sc->cls, &bo))
            error_tok(t, "修飾されたメンバが無い", n ? n->s : 0);
        return member_of(obj, s, s->sc->cls, bo, 1);
    }
    n = iskw(K_OPERATOR) ? operator_name() : expect_ident();
    s = lookup_class(ot, n, &off, &in);
    if (!s)
        error_tok(t, "メンバが無い", n->s);
    return member_of(obj, s, in, off, isq);
}

/* メンバ関数の中で修飾なしに (あるいは A::x の形で) 現れたメンバ */
static struct node *implicit_member(struct sym *s, int isq)
{
    struct node *obj;
    struct type *in = s->sc->cls;
    i64 off = 0;
    if (s->alias_of && s->alias_of->sc && s->alias_of->sc->kind == SCP_CLASS)
        s = s->alias_of;
    if (s->kind == SY_ENUMC || s->kind == SY_VAR)
        return member_of(0, s, in, 0, 0);
    obj = this_object();
    if (obj && !derives(obj->ty, in, &off))
        obj = 0;                /* 入れ子のクラスから見た外のクラスのメンバ */
    if (!obj) {
        struct node *n;
        if (!isfnsym(s))
            error_tok(tok(), "オブジェクトの無いメンバの使用", s->name->s);
        n = mknode(N_OVL, &ty_void);
        n->sym = s;
        n->val2 = isq;
        n->val = 1;
        return n;
    }
    return member_of(obj, s, in, off, isq);
}

/* ==== 構築と解体 ==== */

enum { SP_CTOR, SP_COPY, SP_ASSIGN, SP_DTOR };

static struct name *ctorname(void)
{
    static struct name *n;
    if (!n)
        n = intern("(ctor)", 6);
    return n;
}

static struct name *dtorname(void)
{
    static struct name *n;
    if (!n)
        n = intern("(dtor)", 6);
    return n;
}

static struct type *elemtype(struct type *t)
{
    while (t->kind == TY_ARRAY)
        t = t->base;
    return t;
}

static i64 elemcount(struct type *t)
{
    i64 n = 1;
    for (; t->kind == TY_ARRAY; t = t->base)
        n *= t->len;
    return n;
}

/* 型 t の (配列なら要素の) 解体子が何かをするか */
static int has_dtor(struct type *t)
{
    t = elemtype(t);
    return isclassy(t) && (iscomplete(t), t->sd->ntdtor);
}

/* 引数を渡す・返す時に，番地で扱う型か (Itanium C++ ABI 3.1.1) */
static int nontrivial(struct type *t)
{
    return isclassy(t) && (iscomplete(t), t->sd->ntcopy || t->sd->ntdtor);
}

static struct sym *special(struct type *t, int which);

/* 実行時の関数 (cxxrt1/rt.c) を C の結合で引く */
static struct node *runtime_fn(const char *name, struct type *ret, int nparam)
{
    struct name *n = intern(name, (long)strlen(name));
    struct sym *s = n->gsym;
    if (!s || !s->externc) {
        struct type *ft = newtype(TY_FUNC, 1, 1);
        struct param **pp = &ft->params;
        struct scope *save = curscope;
        struct attrs at;
        int savec = externc, savel = level;
        ft->base = ret;
        ft->proto = 1;
        while (nparam-- > 0) {
            *pp = xmalloc(sizeof(struct param));
            (*pp)->ty = ptrto(&ty_void);
            pp = &(*pp)->next;
        }
        memset(&at, 0, sizeof at);
        externc = 1;
        curscope = globscope;
        level = 0;
        s = global_sym(n, SY_FUNC, ft, SC_EXTERN, &at);
        curscope = save;
        externc = savec;
        level = savel;
    }
    return mkvar(s);
}

static struct node *mkcall(struct node *f, struct node *a, struct node *b, struct node *c,
                           struct node *d, struct node *e)
{
    struct node *av[5], *n = mknode(N_CALL, f->ty->base);
    struct node **tail = &n->b;
    int i;
    if (n->ty->kind == TY_REF)
        n->ty = ptrto(n->ty->base);
    av[0] = a;
    av[1] = b;
    av[2] = c;
    av[3] = d;
    av[4] = e;
    n->a = decay(f);
    for (i = 0; i < 5 && av[i]; i++) {
        struct node *w = xmalloc(sizeof(struct node));
        *w = *av[i];
        w->next = 0;
        *tail = w;
        tail = &w->next;
    }
    return n;
}

static struct node *voidptr(struct node *p)
{
    struct node *c = mknode(N_CAST, ptrto(&ty_void));
    c->a = p;
    return c;
}

/* 左辺値 lv の解体。何もしなくてよければ 0 */
static struct node *call_dtor(struct node *lv, int isvirtual)
{
    struct type *t = lv->ty;
    struct sym *d;
    if (!has_dtor(t))
        return 0;
    d = special(elemtype(t), SP_DTOR);
    if (t->kind == TY_ARRAY) {
        struct type *e = elemtype(t);
        return mkcall(runtime_fn("__cxa_vec_dtor", &ty_void, 4), voidptr(mkaddr(lv)),
                      mknum(elemcount(t), &ty_uint), mknum(tsize(e), &ty_uint),
                      voidptr(mkaddr(method_ref(d))), 0);
    }
    if (isvirtual && d->isvirt)
        return mkcall(virtual_fn(lv, d), mkaddr(lv), 0, 0, 0, 0);
    return mkcall(method_ref(d), conv(mkaddr(lv), d->fty->params->ty), 0, 0, 0, 0);
}

/* 仮想関数表から，オブジェクト lv の関数 s を引いた関数ポインタの先 */
static struct node *virtual_fn(struct node *lv, struct sym *s)
{
    struct type *vt = ptrto(ptrto(s->fty));
    struct node *p = mknode(N_CAST, ptrto(vt)), *slot;
    p->a = mkaddr(lv);
    slot = binop(N_ADD, mkderef(p), mknum(s->vidx, &ty_int));
    return mkderef(mkderef(slot));
}

/* クラスの値 e が，置き場を差し替えて直に作れるか */
static int is_prvalue(struct node *e)
{
    return e->op == N_OBJ;
}

/* N_OBJ の行き先を左辺値 lv に差し替え，作るだけの式を返す */
static struct node *retarget(struct node *o, struct node *lv)
{
    struct node *call = o->a, *w;
    drop_temp(o->sym);
    if (o->val) {
        w = xmalloc(sizeof(struct node));
        *w = *conv(mkaddr(lv), call->b->ty);
        w->next = call->b->next;
        call->b = w;
    } else
        call->d = mkaddr(lv);
    return mkvoid(call);
}

/* 構築子の呼出しか，クラスを返す呼出しを N_OBJ にする */
static struct node *mkobj(struct type *t, struct node *call, int isctor)
{
    struct node *o = mknode(N_OBJ, unqual(t));
    o->a = call;
    o->val = isctor;
    o->sym = newtemp(t);
    if (has_dtor(t))
        add_temp(o->sym);
    if (isctor) {
        struct node *w = xmalloc(sizeof(struct node));
        *w = *conv(mkaddr(mkvar(o->sym)), call->b->ty);
        w->next = call->b->next;
        call->b = w;
    } else
        call->d = mkaddr(mkvar(o->sym));
    if (has_dtor(t) && temps->flag)
        o->b = mkassign(mkvar(temps->flag), mknum(1, &ty_int));
    return o;
}

/* 構築子の集まりを N_OVL にする */
static struct node *ctor_set(struct type *t)
{
    struct sym *s = t->sd->sc ? lookup_in(t->sd->sc, ctorname(), 0) : 0;
    struct node *n;
    if (!s)
        return 0;
    n = mknode(N_OVL, &ty_void);
    n->sym = s;
    n->val = 1;
    return n;
}

/* 左辺値 lv (クラス) を実引数 av で構築する式。copyinit は T x = e の形。
 * 何もしなくてよければ 0 */
static struct node *construct(struct node *lv, struct node **av, int n, int copyinit)
{
    struct type *t = unqual(lv->ty);
    struct node *set, *c, *a;
    struct sym *s;
    i64 off;
    if (!iscomplete(t))
        perr("不完全なクラスのオブジェクトを作った");
    if (n == 1 && isclassy(av[0]->ty) && derives(av[0]->ty, t, &off)) {
        a = av[0];
        if (is_prvalue(a) && a->ty->sd == t->sd)
            return retarget(a, lv);
        if (!t->sd->ntcopy) {
            /* 自明な複写 */
            return mkvoid(mkassign(unconst(lv), subobject(a, t, off)));
        }
        if (!t->sd->usercopy) {
            s = special(t, SP_COPY);
            return mkcall(method_ref(s), conv(mkaddr(lv), s->fty->params->ty),
                          mkaddr(subobject(a, t, off)), 0, 0, 0);
        }
    }
    set = t->sd->userctor ? ctor_set(t) : 0;
    if (n == 1 && isclassy(av[0]->ty) && !derives(av[0]->ty, t, &off) && !t->sd->usercopy
        && !userconv && converting_ctor(av[0], t) < 0) {
        /* 変換関数で作ってから写す。写しは省く */
        int rank;
        s = find_conversion(av[0]->ty, t, &rank);
        if (s) {
            a = call_conversion(av[0], s);
            return construct(lv, &a, 1, copyinit);
        }
    }
    if (!set) {
        if (n)
            perr("合う構築子が無い");
        if (!t->sd->ntctor)
            return 0;
        s = special(t, SP_CTOR);
        return mkcall(method_ref(s), conv(mkaddr(lv), s->fty->params->ty), 0, 0, 0, 0);
    }
    noexplicit = copyinit;
    s = resolve(set, av, n);
    noexplicit = 0;
    c = build_method_call(method_ref(s), s, mkaddr(lv), av, n);
    return c;
}

/* T (av...) の値 */
static struct node *make_object(struct type *t, struct node **av, int n)
{
    struct type *u = unqual(t);
    struct sym *tmp;
    struct node *c, *lv;
    if (n == 1 && is_prvalue(av[0]) && av[0]->ty->sd == u->sd)
        return av[0];
    tmp = newtemp(u);
    lv = mkvar(tmp);
    c = construct(lv, av, n, 0);
    if (c && c->op == N_CALL && c->a->op == N_ADDR && c->a->a->op == N_VAR
        && c->a->a->sym->isctor)
        return mkobj(u, c, 1);
    /* 自明な構築: 0 で埋めた置き場 (T ()) か，複写したもの */
    if (n == 0 && !c)
        c = mkvoid(mkcall(builtin_fn("memset"), voidptr(mkaddr(lv)), mknum(0, &ty_int),
                          mknum(tsize(u), &ty_uint), 0, 0));
    if (has_dtor(u)) {
        add_temp(tmp);
        if (temps->flag) {
            struct node *f = mkassign(mkvar(temps->flag), mknum(1, &ty_int));
            c = c ? mkcomma(c, f) : f;
        }
    }
    return c ? mkcomma(c, mkvar(tmp)) : lv;
}

/* 左辺値 lv を，構文上の初期化子なしに既定の構築をする。不要なら 0 */
static struct node *default_construct(struct node *lv)
{
    struct type *t = lv->ty, *e = elemtype(t);
    struct sym *s;
    if (!isclassy(e) || !iscomplete(e) || (!e->sd->ntctor && !e->sd->userctor))
        return 0;
    if (t->kind != TY_ARRAY)
        return construct(lv, 0, 0, 0);
    if (e->sd->userctor) {
        s = resolve(ctor_set(e), 0, 0);
        if (s->ty->params)
            perr("既定の実引数を持つ構築子で配列を作ることは扱わない");
    } else
        s = special(e, SP_CTOR);
    return mkcall(runtime_fn("__cxa_vec_ctor", &ty_void, 5), voidptr(mkaddr(lv)),
                  mknum(elemcount(t), &ty_uint), mknum(tsize(e), &ty_uint),
                  voidptr(mkaddr(method_ref(s))), mknum(0, ptrto(&ty_void)));
}

/* ==== 変換 ==== */

/* クラスの値 e を型 t へ変える変換関数。無ければ 0。*rank に変換の悪さ */
static struct sym *find_conversion(struct type *c, struct type *t, int *rank)
{
    struct sym *f, *s, *best = 0;
    struct base *b;
    int br = 1000;
    iscomplete(c);
    for (f = c->sd->convs; f; f = f->nextconv) {
        struct node probe;
        int r;
        s = f->kind == SY_TEMPLATE ? deduce_conv(f->tmpl, t) : f;
        if (!s)
            continue;
        memset(&probe, 0, sizeof probe);
        probe.op = N_CAST;
        probe.ty = s->ty->base;
        if (s->ty->base->kind == TY_REF) {
            probe.op = N_VAR;
            probe.ty = s->ty->base->base;
            probe.sym = s;
        }
        if ((c->qual & Q_CONST) && !(s->ty->memq & Q_CONST))
            continue;
        r = ics(&probe, t);
        if (r >= 0 && r < br) {
            best = s;
            br = r;
        }
    }
    for (b = c->sd->bases; b && !best; b = b->next)
        best = find_conversion(qualify(b->ty, c->qual), t, &br);
    *rank = br;
    return best;
}

static struct node *call_conversion(struct node *e, struct sym *s)
{
    i64 off = 0;
    derives(e->ty, s->cls, &off);
    return build_method_call(s->isvirt ? virtual_fn(e, s) : method_ref(s), s,
                             mkaddr(subobject(e, s->cls, off)), 0, 0);
}

/* 型 t を 1 つの引数で構築できる構築子があるか。あればその変換の悪さ */
static int converting_ctor(struct node *a, struct type *t)
{
    struct node *set;
    struct sym *s, *f;
    int r[MAXARG], best = -1;
    if (!iscomplete(t) || !t->sd->userctor)
        return -1;
    set = ctor_set(t);
    if (!set)
        return -1;
    userconv++;                 /* 利用者定義の変換は 1 回だけ */
    for (f = next_overload(set->sym, 0); f; f = next_overload(set->sym, f)) {
        s = f->kind == SY_TEMPLATE ? deduce_call(f->tmpl, 0, 0, &a, 1) : f;
        if (!s || s->isexplicit || !viable(s, &a, 1, r))
            continue;
        if (best < 0 || r[0] < best)
            best = r[0];
    }
    userconv--;
    return best;
}

/* 条件や算術に使うクラスの値を，変換関数でスカラーにする。複数の変換関数が
 * あれば，相手の被演算子の型 want (0 もある) に変えるものを取る */
static struct node *to_scalar_for(struct node *e, struct type *want)
{
    struct sym *s, *best = 0;
    struct type *c = e->ty;
    if (!cxx || !isclassy(c))
        return e;
    while (c) {
        for (s = c->sd->convs; s; s = s->nextconv) {
            struct type *t;
            if (s->kind == SY_TEMPLATE)
                continue;
            t = s->ty->base->kind == TY_REF ? s->ty->base->base : s->ty->base;
            if (!isscalar(t) || ((e->ty->qual & Q_CONST) && !(s->ty->memq & Q_CONST)))
                continue;
            if (want && sametype(t, want, 1))
                return call_conversion(e, s);
            if (best && !want)
                perr("どの変換関数を使うか決まらない");
            best = s;
        }
        c = !best && c->sd->bases ? c->sd->bases->ty : 0;
    }
    return best ? call_conversion(e, best) : e;
}

static struct node *to_scalar(struct node *e)
{
    return to_scalar_for(e, 0);
}

/* ==== new と delete ==== */

/* クラス t (か基底) が持つ operator new / delete。無ければグローバルのもの */
static struct node *alloc_fn(struct type *t, const char *opname, int global)
{
    struct name *n = intern(opname, (long)strlen(opname));
    struct sym *s = 0;
    i64 off;
    struct type *in;
    struct node *o;
    if (!global && isclassy(t) && iscomplete(t))
        s = lookup_class(t, n, &off, &in);
    if (!s)
        s = lookup_in(globscope, n, 0);
    if (!s) {
        /* 宣言しなくても使える (C++98 3.7.3) */
        int isnew = opname[9] == 'n', isarray = opname[strlen(opname) - 1] == ']';
        s = runtime_fn(isnew ? isarray ? "_Znaj" : "_Znwj" : isarray ? "_ZdaPv" : "_ZdlPv",
                       isnew ? ptrto(&ty_void) : &ty_void, 1)->sym;
        if (isnew)
            s->ty->params->ty = &ty_uint;
    }
    o = mknode(N_OVL, &ty_void);
    o->sym = s;
    o->val = s->sc->kind == SCP_CLASS;
    return o;
}

static struct node *call_fnset(struct node *f, struct node **av, int n)
{
    struct sym *s = resolve(f, av, n);
    return build_call(s->cls ? method_ref(s) : mkvar(s), av, n);
}

static struct node *new_expr(int global)
{
    struct node *av[MAXARG], *iv[MAXARG], *p, *lv, *count = 0, *res, *c, *f;
    struct type *t, *e;
    struct sym *tmp;
    int na = 1, ni = 0, hasinit = 0, cookie = 0;
    if (accept_p('(')) {
        if (is_typename(tok())) {
            t = typename_();        /* new (T) */
            expect_p(')');
            goto have_type;
        }
        for (;;) {
            av[na++] = assign_expr();
            if (!accept_p(','))
                break;
        }
        expect_p(')');
    }
    if (accept_p('(')) {
        t = typename_();
        expect_p(')');
    } else {
        t = simple_type();
        while (accept_p('*')) {
            t = ptrto(t);
            while (iskw(K_CONST) || iskw(K_VOLATILE)) {
                t = qualify(t, iskw(K_CONST) ? Q_CONST : Q_VOLATILE);
                advance();
            }
        }
        if (accept_p('[')) {
            count = conv(expr(), &ty_uint);
            expect_p(']');
            if (ispunct_('['))
                perr("多次元の配列の new は扱わない");
        }
    }
have_type:
    if (t->kind == TY_ARRAY) {
        count = mknum(t->len, &ty_uint);
        t = t->base;
    }
    e = t;
    if (accept_p('(')) {
        hasinit = 1;
        if (!accept_p(')')) {
            for (;;) {
                iv[ni++] = assign_expr();
                if (!accept_p(','))
                    break;
            }
            expect_p(')');
        }
    }
    tmp = newtemp(ptrto(e));
    if (count) {
        struct node *cnt = count;
        struct sym *nc = newtemp(&ty_uint);
        struct node *setn = mkassign(mkvar(nc), cnt);
        cookie = has_dtor(e) ? (talign(e) > 4 ? talign(e) : 4) : 0;
        av[0] = binop(N_ADD, binop(N_MUL, mkvar(nc), mknum(tsize(e), &ty_uint)),
                      mknum(cookie, &ty_uint));
        f = alloc_fn(e, "operator new[]", global);
        p = call_fnset(f, av, na);
        p = conv(p, ptrto(&ty_uchar));
        p = mkcast(binop(N_ADD, p, mknum(cookie, &ty_int)), ptrto(e));
        res = mkcomma(setn, mkassign(mkvar(tmp), p));
        if (cookie) {
            /* 要素の数を配列の直前に置く (Itanium C++ ABI 2.7) */
            struct node *np = mkcast(mkvar(tmp), ptrto(&ty_uint));
            res = mkcomma(res, mkassign(mkderef(binop(N_SUB, np, mknum(1, &ty_int))),
                                        mkvar(nc)));
        }
        if (isclassy(e) && (e->sd->ntctor || e->sd->userctor)) {
            struct sym *s;
            if (e->sd->userctor)
                s = resolve(ctor_set(e), 0, 0);
            else
                s = special(e, SP_CTOR);
            if (s->ty->params)
                perr("既定の実引数を持つ構築子で配列を作ることは扱わない");
            c = mkcall(runtime_fn("__cxa_vec_ctor", &ty_void, 5), voidptr(mkvar(tmp)),
                       mkvar(nc), mknum(tsize(e), &ty_uint), voidptr(mkaddr(method_ref(s))),
                       mknum(0, ptrto(&ty_void)));
            res = mkcomma(res, c);
        } else if (hasinit)
            res = mkcomma(res, mkcall(builtin_fn("memset"), voidptr(mkvar(tmp)),
                                      mknum(0, &ty_int),
                                      binop(N_MUL, mkvar(nc), mknum(tsize(e), &ty_uint)), 0, 0));
        return mkcomma(res, mkvar(tmp));
    }
    av[0] = mknum(tsize(e), &ty_uint);
    f = alloc_fn(e, "operator new", global);
    p = mkcast(call_fnset(f, av, na), ptrto(e));
    res = mkassign(mkvar(tmp), p);
    lv = mkderef(mkvar(tmp));
    if (isclassy(e)) {
        c = construct(lv, iv, ni, 0);
        if (!c && hasinit)
            c = mkcall(builtin_fn("memset"), voidptr(mkvar(tmp)), mknum(0, &ty_int),
                       mknum(tsize(e), &ty_uint), 0, 0);
    } else if (hasinit)
        c = mkassign(unconst(lv), ni ? assign_conv(iv[0], unqual(e)) : conv(mknum(0, &ty_int), e));
    else
        c = 0;
    if (c)
        res = mkcomma(res, c);
    return mkcomma(res, mkvar(tmp));
}

static struct node *delete_expr(int global)
{
    int isarray = 0;
    struct node *p, *n, *d, *lv, *av[1], *f;
    struct type *t;
    struct sym *tmp;
    if (accept_p('[')) {
        expect_p(']');
        isarray = 1;
    }
    p = decay(cast_expr());
    if (!isptr(p->ty))
        perr("delete の被演算子がポインタでない");
    t = unqual(p->ty->base);
    tmp = newtemp(ptrto(t));
    lv = mkderef(mkvar(tmp));
    if (isarray && has_dtor(t)) {
        int cookie = talign(t) > 4 ? talign(t) : 4;
        struct sym *s = special(t, SP_DTOR);
        struct node *cnt = mkderef(binop(N_SUB, mkcast(mkvar(tmp), ptrto(&ty_uint)),
                                         mknum(1, &ty_int)));
        d = mkcall(runtime_fn("__cxa_vec_dtor", &ty_void, 4), voidptr(mkvar(tmp)), cnt,
                   mknum(tsize(t), &ty_uint), voidptr(mkaddr(method_ref(s))), 0);
        av[0] = voidptr(binop(N_SUB, mkcast(mkvar(tmp), ptrto(&ty_uchar)),
                              mknum(cookie, &ty_int)));
    } else {
        d = isarray || !isclassy(t) || !iscomplete(t) ? 0 : call_dtor(lv, 0);
        av[0] = voidptr(mkvar(tmp));
        if (d && !global && special(t, SP_DTOR)->isvirt) {
            /* 仮想の解体子: 解体と返却をまとめた関数 (表の次の欄) を呼ぶ */
            struct sym *s = special(t, SP_DTOR);
            struct node *vf = virtual_fn(lv, s);
            vf = mkderef(mkderef(binop(N_ADD, vf->a->a, mknum(1, &ty_int))));
            n = mkcall(vf, mkaddr(lv), 0, 0, 0, 0);
            goto guard;
        }
    }
    f = alloc_fn(t, isarray ? "operator delete[]" : "operator delete", global);
    n = call_fnset(f, av, f->val && f->sym->ty->params && f->sym->ty->params->next ? -1 : 1);
    if (d)
        n = mkcomma(d, n);
guard:
    /* 0 の delete は何もしない */
    d = mknode(N_COND, &ty_void);
    d->a = mkvar(tmp);
    d->b = mkvoid(n);
    d->c = mkvoid(mknum(0, &ty_int));
    return mkcomma(mkassign(mkvar(tmp), mkcast(p, ptrto(t))), d);
}

/* ==== コンパイラが作るメンバ関数 ==== */

/* visible でなければ名前から引けない (テンプレートの具体化) */
static struct sym *new_method(struct type *c, struct name *n, struct type *ft, int isstatic,
                              int visible)
{
    struct sym *s = xmalloc(sizeof(struct sym));
    s->name = n;
    s->kind = SY_FUNC;
    s->ty = ft;
    s->cls = c;
    s->isstaticmem = isstatic;
    s->sc = c->sd->sc;
    s->ord = ++declord;
    if (visible) {
        s->ndecl = n->decls;
        n->decls = s;
    }
    s->scopenext = s->sc->syms;
    s->sc->syms = s;
    s->file = curfile;
    s->line = curline;
    s->global = 1;
    s->fty = ft;
    if (!isstatic) {
        struct param *p = xmalloc(sizeof(struct param));
        struct type *f = copytype(ft);
        p->ty = ptrto(qualify(c, ft->memq));
        p->name = thisname();
        p->next = ft->params;
        f->params = p;
        s->fty = f;
    }
    *gtail = s;
    gtail = &s->gnext;
    return s;
}

/* 仮引数の記号を，関数の本体を組み立てる時のために作る */
static void make_params(struct sym *s)
{
    struct param *p;
    struct sym **pt = &s->params;
    for (p = s->fty->params; p; p = p->next) {
        struct sym *ps = xmalloc(sizeof(struct sym));
        ps->name = p->name;
        ps->kind = SY_VAR;
        ps->ty = p->ty;
        ps->isparam = 1;
        ps->level = 1;
        *pt = ps;
        pt = &ps->pnext;
    }
}

static void append(struct node ***tail, struct node *e)
{
    struct node *s;
    if (!e)
        return;
    s = mkstmt(S_EXPR);
    s->a = e;
    **tail = s;
    *tail = &s->next;
}

/* *this の仮想関数表の番地を入れる */
static struct node *set_vptr(struct node *self, struct type *c)
{
    struct type *vp = ptrto(ptrto(&ty_void));
    struct node *slot = mknode(N_CAST, ptrto(vp)), *v;
    slot->a = mkaddr(self);
    v = binop(N_ADD, decay(mkvar(vtable_sym(c))), mknum(2, &ty_int));
    return mkassign(mkderef(slot), mkcast(v, vp));
}

/* 特殊メンバ関数。利用者が宣言していなければ作る */
static struct sym *special(struct type *t, int which)
{
    struct sdef *sd = t->sd;
    struct type *c = unqual(sd->self), *ft;
    struct sym *s, *savefn = curfn;
    struct node *self, *body, **tail, *other = 0;
    struct base *b;
    struct member *m;
    struct temp *savet = temps;
    int savelevel = level;
    if (which == SP_DTOR && sd->userdtor)
        return lookup_in(sd->sc, dtorname(), 0);
    if (sd->special[which])
        return sd->special[which];
    ft = newtype(TY_FUNC, 1, 1);
    ft->proto = 1;
    ft->base = &ty_void;
    if (which == SP_COPY || which == SP_ASSIGN) {
        ft->params = xmalloc(sizeof(struct param));
        ft->params->ty = refto(qualify(c, Q_CONST));
        ft->params->name = intern("(other)", 7);
        if (which == SP_ASSIGN)
            ft->base = refto(c);
    }
    s = new_method(c, which == SP_DTOR ? dtorname() : which == SP_ASSIGN
                   ? intern("operator=", 9) : ctorname(), ft, 0, 1);
    s->isctor = which == SP_CTOR || which == SP_COPY;
    s->isdtor = which == SP_DTOR;
    s->isinline = 1;
    s->defined = 1;
    s->isimplicit = 1;
    sd->special[which] = s;
    if (which == SP_DTOR)
        inherit_virtual(c, s);
    make_params(s);
    curfn = s;
    temps = 0;
    level = 1;
    self = this_object();
    if (ft->params)
        other = mkvar(s->params->pnext);
    body = mkstmt(S_BLOCK);
    tail = &body->a;
    if (which == SP_DTOR) {
        destroy_members(c, self, &tail);
    } else {
        for (b = sd->bases; b; b = b->next) {
            struct node *bs = subobject(self, b->ty, b->off), *av[1];
            if (other)
                av[0] = subobject(other, b->ty, b->off);
            append(&tail, which == SP_ASSIGN ? assign_object(bs, av[0])
                   : construct_base(bs, av, other != 0));
        }
        if (sd->poly && which != SP_ASSIGN)
            append(&tail, set_vptr(self, c));
        for (m = sd->mem; m; m = m->next) {
            struct node *l, *r = 0;
            if (m->bw == 0)
                continue;
            l = field_ref(self, m);
            if (other)
                r = field_ref(other, m);
            if (which == SP_CTOR)
                append(&tail, default_construct(l));
            else if (m->ty->kind == TY_ARRAY && isclassy(elemtype(m->ty))
                     && (which == SP_COPY ? elemtype(m->ty)->sd->ntcopy
                         : elemtype(m->ty)->sd->ntassign))
                perr("クラスの配列のメンバの複写は扱わない");
            else if (m->ty->kind == TY_ARRAY)
                append(&tail, mkcall(builtin_fn("memcpy"), voidptr(mkaddr(l)),
                                     voidptr(mkaddr(r)), mknum(tsize(m->ty), &ty_uint), 0, 0));
            else if (isclassy(m->ty) && which == SP_COPY)
                append(&tail, construct(l, &r, 1, 0));
            else if (isclassy(m->ty))
                append(&tail, assign_object(l, r));
            else
                append(&tail, mkassign(unconst(l), decay(r)));
        }
        if (which == SP_ASSIGN) {
            struct node *r = mkstmt(S_RETURN);
            r->a = mkaddr(self);
            *tail = r;
        }
    }
    s->body = body;
    curfn = savefn;
    temps = savet;
    level = savelevel;
    return s;
}

/* クラス c の *this のメンバと基底を解体する列を足す (宣言と逆の順) */
static void destroy_members(struct type *c, struct node *self, struct node ***tail)
{
    struct member *m, *list[256];
    struct base *b, *bl[64];
    int n = 0, k = 0;
    for (m = c->sd->mem; m; m = m->next)
        if (has_dtor(m->ty)) {
            if (n >= 256)
                perr("解体するメンバが多すぎる");
            list[n++] = m;
        }
    while (n > 0)
        append(tail, call_dtor(field_ref(self, list[--n]), 0));
    for (b = c->sd->bases; b; b = b->next)
        bl[k++] = b;
    while (k > 0) {
        b = bl[--k];
        append(tail, call_dtor(subobject(self, b->ty, b->off), 0));
    }
}

static struct node *construct_base(struct node *lv, struct node **av, int n)
{
    return construct(lv, av, n, 0);
}

/* クラスの代入 l = r */
static struct node *assign_object(struct node *l, struct node *r)
{
    struct type *t = unqual(l->ty);
    struct sym *s;
    i64 off = 0;
    if (!t->sd->ntassign) {
        if (!isclassy(r->ty) || !derives(r->ty, t, &off))
            r = assign_conv(r, t);
        else
            r = subobject(r, t, off);
        return mkassign(l, r);
    }
    s = special(t, SP_ASSIGN);
    r = mkcall(method_ref(s), mkaddr(l), bind_ref(r, s->ty->params->ty), 0, 0, 0);
    return isptr(r->ty) ? mkderef(r) : r;
}

/* *self のメンバ m の左辺値 */
static struct node *field_ref(struct node *self, struct member *m)
{
    struct node *n = mknode(N_MEMBER, m->ty);
    n->a = self;
    n->mem = m;
    n->val = m->off;
    if (m->ty->kind == TY_REF)
        n->ty = ptrto(m->ty->base);     /* 参照の置き場そのもの */
    else
        n->ty = qualify(m->ty, self->ty->qual);
    return n;
}

/* ==== 仮想関数表 ==== */

/* 基底の同じ仮想関数を上書きするなら，その欄を継ぐ */
static void inherit_virtual(struct type *c, struct sym *s)
{
    struct base *b;
    int i;
    for (b = c->sd->bases; b; b = b->next)
        for (i = 0; i < b->ty->sd->nvt; i++) {
            struct sym *v = b->ty->sd->vtab[i];
            if ((s->isdtor && v->isdtor)
                || (!s->isdtor && v->name == s->name && sameparams(v->ty, s->ty)
                    && v->ty->memq == s->ty->memq)) {
                s->isvirt = 1;
                s->vidx = v->vidx;
                return;
            }
        }
}

/* 表の並びを作る: 基底の表を写し，上書きを当て，新しいものを後ろに足す。
 * 仮想の解体子は 2 つの欄 (解体だけのものと，返却までするもの) を取る */
static void build_vtab(struct type *c, struct sym **order, int n)
{
    struct sdef *sd = c->sd;
    struct base *b;
    int i, cap = 0;
    for (b = sd->bases; b; b = b->next)
        if (b->ty->sd->poly) {
            if (b->off != 0 || sd->nvt)
                perr("2 つめの多態の基底は扱わない");
            sd->nvt = b->ty->sd->nvt;
            cap = sd->nvt;
        }
    sd->vtab = xmalloc((long)(cap + 2 * n + 2) * (long)sizeof(struct sym *));
    for (b = sd->bases; b; b = b->next)
        if (b->ty->sd->poly)
            memcpy(sd->vtab, b->ty->sd->vtab, (size_t)sd->nvt * sizeof(struct sym *));
    for (i = 0; i < n; i++) {
        struct sym *s = order[i];
        int had;
        if (s->isstaticmem || s->isctor)
            continue;
        had = s->isvirt;
        s->isvirt = 0;
        inherit_virtual(c, s);
        if (!s->isvirt) {
            if (!had)
                continue;
            s->isvirt = 1;
            s->vidx = sd->nvt++;
            if (s->isdtor)
                sd->nvt++;
        }
        sd->vtab[s->vidx] = s;
        if (s->isdtor)
            sd->vtab[s->vidx + 1] = s;
        sd->poly = 1;
        if (!sd->keyfn && !s->ispure && !s->isinline)
            sd->keyfn = s;
    }
    if (sd->nvt)
        sd->poly = 1;
}

/* 仮想関数表の変数。中身は単位の終わりに決める (finish_vtables) */
static struct sym *vtable_sym(struct type *c)
{
    struct sdef *sd = c->sd;
    struct sym *s;
    if (sd->vtsym)
        return sd->vtsym;
    s = xmalloc(sizeof(struct sym));
    s->name = intern("(vtable)", 8);
    s->kind = SY_VAR;
    s->ty = arrayof(qualify(ptrto(&ty_void), Q_CONST), sd->nvt + 2);
    s->global = 1;
    s->sclass = SC_EXTERN;
    s->file = curfile;
    s->line = curline;
    s->label = mangle_special("TV", c);
    *gtail = s;
    gtail = &s->gnext;
    sd->vtsym = s;
    s->cls = c;
    return s;
}

/* 解体して返却する関数 (D0) */
static struct sym *deleting_dtor(struct type *c, struct sym *d)
{
    struct sym *s, *savefn = curfn;
    struct node *body, **tail, *av[1], *f;
    int savelevel = level;
    if (c->sd->d0)
        return c->sd->d0;
    s = xmalloc(sizeof(struct sym));
    *s = *d;
    s->label = 0;
    s->gnext = 0;
    s->ndecl = 0;
    s->params = 0;
    s->locals = 0;
    s->emitted = 0;
    s->referenced = 0;
    s->isdeleting = 1;
    s->isinline = d->isinline;
    s->defined = 1;
    memset(&s->code, 0, sizeof s->code);
    s->refby = 0;
    s->nrefby = 0;
    make_params(s);
    curfn = s;
    level = 1;
    body = mkstmt(S_BLOCK);
    tail = &body->a;
    append(&tail, mkcall(method_ref(d), mkvar(s->params), 0, 0, 0, 0));
    av[0] = voidptr(mkvar(s->params));
    f = alloc_fn(c, "operator delete", 0);
    append(&tail, call_fnset(f, av, 1));
    s->body = body;
    curfn = savefn;
    level = savelevel;
    *gtail = s;
    gtail = &s->gnext;
    c->sd->d0 = s;
    return s;
}

/* 使われた表か，鍵の関数をこの単位が定義した表の中身を作る。鍵の関数
 * (最初の，純粋でなく inline でない仮想関数) が他の単位にあれば参照だけにする
 * (Itanium C++ ABI 5.2.3) */
static int finish_vtable(struct type *c)
{
    struct sdef *sd = c->sd;
    struct sym *s;
    struct ient **tail;
    int i;
    if (sd->keyfn && from_template(c))
        sd->keyfn = 0;          /* 使った単位がそれぞれ出す */
    if (sd->keyfn && !sd->keyfn->defined)
        return 0;
    if (!sd->keyfn && !(sd->vtsym && sd->vtsym->referenced))
        return 0;
    s = vtable_sym(c);
    if (s->hasinit)
        return 0;
    tail = &s->init;
    for (i = 0; i < sd->nvt; i++) {
        struct ient *e = xmalloc(sizeof(struct ient));
        struct sym *f = sd->vtab[i];
        if (f->isdtor && i > 0 && sd->vtab[i - 1] == f)
            f = deleting_dtor(c, f);
        e->off = 4 * (i + 2);
        e->ty = ptrto(&ty_void);
        e->expr = voidptr(mkaddr(f->ispure ? runtime_fn("__cxa_pure_virtual", &ty_void, 0)
                                 : method_ref(f)));
        *tail = e;
        tail = &e->next;
    }
    s->hasinit = 1;
    s->defined = 1;
    s->sclass = SC_NONE;
    s->emitted = 0;
    if (!sd->keyfn || sd->keyfn->isinline)
        s->at.weak = 1;
    else
        mark_ref(s);
    return 1;
}
