/* cxxdecl.h --- ncc2 の C++ の側: 宣言 (docs/stage020-cxx.md 3 章) */

static struct scope *declscope; /* 直前の宣言子の名前が修飾されていれば，その範囲 */

static int isconstobj(struct type *t)
{
    while (t->kind == TY_ARRAY)
        t = t->base;
    return (t->qual & Q_CONST) != 0;
}

/* 位置 i ( ( の次) から始まるのが仮引数の並びか。そうでなければ初期化子か
 * 入れ子の宣言子である */
static int is_paramlist(long i)
{
    struct token *t = &toks[i];
    if (t->kind == T_PUNCT && (t->punct == ')' || t->punct == P_ELLIPSIS))
        return 1;
    if (t->kind == T_KW && t->id->kw == K_REGISTER)
        return 1;
    if (t->kind == T_KW && t->id->kw == K_ATTRIBUTE) {
        /* 仮引数の前の __attribute__ ((...)): その後ろで決まる */
        int depth = 0;
        for (i++; toks[i].kind != T_EOF; i++) {
            if (toks[i].kind != T_PUNCT)
                continue;
            if (toks[i].punct == '(')
                depth++;
            else if (toks[i].punct == ')' && --depth == 0)
                return is_paramlist(i + 1);
        }
        return 0;
    }
    if (!is_typename(t))
        return 0;
    if (t->kind == T_IDENT) {
        /* T (a, b) の形は値である。T (x) と T (*x) と T (U) は仮引数と読む */
        long e;
        if (type_at(i, &e) && toks[e].kind == T_PUNCT && toks[e].punct == '(') {
            struct token *u = &toks[e + 1];
            if (u->kind == T_PUNCT)
                return u->punct == ')' || u->punct == '*' || u->punct == '&'
                    || u->punct == P_ELLIPSIS || u->punct == P_SCOPE;
            return is_typename(u) || (u->kind == T_IDENT && u[1].kind == T_PUNCT
                                      && u[1].punct == ')');
        }
    }
    return 1;
}

/* throw () を読み飛ばす。例外は無いので意味を持たない */
static void exception_spec(void)
{
    if (accept_kw(K_THROW)) {
        expect_p('(');
        while (!accept_p(')'))
            advance();
    }
}

/* 記憶域の指定の無い型指定子の並び (宣言子を含まない) */
static struct type *simple_type(void)
{
    struct dspec d;
    declspec(&d, 0);
    if (!d.ty)
        perr("型が要る");
    return d.ty;
}

/* operator の後の演算子。"operator+" の形の名前にする */
static struct name *operator_name(void)
{
    static const char *const two[] = {
        "...", "->", "++", "--", "<<", ">>", "<=", ">=", "==", "!=", "&&", "||",
        "*=", "/=", "%=", "+=", "-=", "<<=", ">>=", "&=", "^=", "|=", "::", "->*", ".*"
    };
    char b[32];
    advance();
    strcpy(b, "operator");
    if (iskw(K_NEW) || iskw(K_DELETE)) {
        strcat(b, iskw(K_NEW) ? " new" : " delete");
        advance();
        if (accept_p('[')) {
            expect_p(']');
            strcat(b, "[]");
        }
    } else if (accept_p('(')) {
        expect_p(')');
        strcat(b, "()");
    } else if (accept_p('[')) {
        expect_p(']');
        strcat(b, "[]");
    } else if (tok()->kind == T_PUNCT) {
        int c = tok()->punct;
        if (c >= P_ELLIPSIS)
            strcat(b, two[c - P_ELLIPSIS]);
        else {
            b[8] = (char)c;
            b[9] = 0;
        }
        advance();
    } else
        perr("変換関数は扱わない");
    return intern(b, (long)strlen(b));
}

/* 明示的な特殊化の名前の後ろの <...> */
static void spec_targs(void)
{
    long end;
    if (inspec && ispunct_('<')) {
        nspecargs = parse_targs(tp, &end, specargs);
        goto_tok(end);
    }
}

/* 宣言子の名前。無ければ 0 */
static struct name *declname(void)
{
    struct name *n;
    struct scope *sc;
    long end;
    int isq;
    declscope = 0;
    if (iskw(K_OPERATOR)) {
        n = operator_name();
        spec_targs();
        return n;
    }
    if (tok()->kind != T_IDENT && !ispunct_(P_SCOPE))
        return 0;
    isq = !(tok()->kind == T_IDENT && !(peekn(1)->kind == T_PUNCT && peekn(1)->punct == P_SCOPE));
    if (!isq && peekn(1)->kind == T_PUNCT && peekn(1)->punct == '<') {
        /* X<...>::f */
        end = angle_end(tp + 1);
        isq = end && toks[end].kind == T_PUNCT && toks[end].punct == P_SCOPE;
    }
    if (!isq) {
        n = tok()->id;
        advance();
        spec_targs();
        return n;
    }
    qualified(tp, &end, &n, &sc);
    declscope = sc;
    goto_tok(end);
    if (iskw(K_OPERATOR))
        n = operator_name();
    if (!n)
        perr("修飾の後ろに名前が無い");
    spec_targs();
    declscope = sc;
    return n;
}

/* 既定の実引数を，再宣言の両方の型に行き渡らせる */
static void merge_defaults(struct type *a, struct type *b)
{
    struct param *p, *q;
    if (a->kind != TY_FUNC || b->kind != TY_FUNC)
        return;
    for (p = a->params, q = b->params; p && q; p = p->next, q = q->next) {
        if (!p->defpos) {
            p->defpos = q->defpos;
            p->defsc = q->defsc;
        } else if (!q->defpos) {
            q->defpos = p->defpos;
            q->defsc = p->defsc;
        }
    }
}

/* 区間の中の extern 宣言が指す範囲: 囲むいちばん内側の名前空間 (C++98 3.5 の 7)。
 * メンバ関数の中でも，クラスのメンバにはならない */
static struct scope *linkage_scope(struct scope *sc)
{
    if (sc->kind == SCP_BLOCK)
        while (sc->kind != SCP_NS)
            sc = sc->up;
    return sc;
}

/* 今の宣言と同じものの前の宣言。無ければ 0。関数は仮引数の並びまで同じもの */
static struct sym *cxx_redecl(struct name *n, int kind, struct type *ty)
{
    struct scope *sc = declscope ? declscope : curscope;
    struct sym *s;
    sc = linkage_scope(sc);
    for (s = n->decls; s; s = s->ndecl) {
        if (s->sc != sc || s->alias_of || s->kind == SY_TAG || s->kind == SY_TEMPLATE)
            continue;
        if (s->kind != kind)
            return s;           /* 種類の違う再宣言 (呼ぶ側が誤りにする) */
        if (kind != SY_FUNC || sameparams(s->ty, ty))
            return s;
    }
    /* C の結合の名前は，名前空間が違っても 1 つである (C++98 7.5) */
    if (externc && n->gsym && n->gsym->externc && n->gsym->kind == kind)
        return n->gsym;
    return 0;
}

/* using の後 */
static void using_decl(void)
{
    struct name *n;
    struct scope *sc;
    struct sym *s;
    long end;
    if (accept_kw(K_NAMESPACE)) {
        struct usingns *u = xmalloc(sizeof(struct usingns));
        s = qualified(tp, &end, &n, &sc);
        if (!s || s->kind != SY_NAMESPACE)
            perr("using namespace の後ろが名前空間でない");
        while (tp < end)
            advance();
        expect_p(';');
        u->ns = s->nsscope;
        u->next = curscope->usings;
        curscope->usings = u;
        return;
    }
    accept_kw(K_TYPENAME);
    if (!qualified(tp, &end, &n, &sc) || !sc)
        error_tok(tok(), "using の後ろの名前が無い", n ? n->s : 0);
    while (tp < end)
        advance();
    expect_p(';');
    /* その範囲にある同じ名前の宣言すべての別名を，今の範囲に置く。並びの頭に
     * 足していくので，先に数えてから辿る */
    {
        struct sym *list[64];
        int k = 0;
        for (s = n->decls; s; s = s->ndecl)
            if (s->sc == sc) {
                if (k >= 64)
                    perr("using の指す宣言が多すぎる");
                list[k++] = s;
            }
        while (k-- > 0) {
            struct sym *a = bind(n, list[k]->kind, list[k]->ty);
            a->alias_of = real_sym(list[k]);
            a->val = list[k]->val;
            a->nsscope = list[k]->nsscope;
            a->tmpl = list[k]->tmpl;
        }
    }
}


/* ==== クラスの宣言 ==== */

/* クラスの中で書かれた本体は，クラスを閉じた後に読む (C++98 3.3.6) */
struct deferred {
    struct sym *fn;
    long pos;
    struct scope *lex;      /* 本体から名前を探し始める範囲 */
    struct deferred *next;
};

static struct deferred *deferreds;
static struct deferred **deftail = &deferreds;
static int classdepth;

/* 今の位置の関数の本体 (構築子なら : から) を読み飛ばす */
static void skip_body(void)
{
    int depth = 0;
    while (!ispunct_('{')) {
        if (tok()->kind == T_EOF)
            perr("関数の本体が無い");
        advance();
    }
    do {
        if (tok()->kind == T_EOF)
            perr("関数の本体が閉じていない");
        if (ispunct_('{'))
            depth++;
        else if (ispunct_('}'))
            depth--;
        advance();
    } while (depth > 0);
}

static void defer_body(struct sym *s, struct scope *lex)
{
    struct deferred *d;
    if (lazybody) {
        s->lazypos = tp;
        s->lazylex = lex;
        s->lazyord = lookord;
        s->isinline = 1;
        s->defined = 1;
        skip_body();
        return;
    }
    d = xmalloc(sizeof(struct deferred));
    d->fn = s;
    d->pos = tp;
    d->lex = lex;
    *deftail = d;
    deftail = &d->next;
    s->isinline = 1;
    s->defined = 1;
    skip_body();
}

#define MAXINITARG 24

/* 構築子の : の後の並び。基底とメンバごとの実引数を集める */
struct meminit {
    struct type *base;
    struct member *mem;
    struct node *av[MAXINITARG];
    int n;
    struct meminit *next;
};

static struct meminit *ctor_inits(struct type *c)
{
    struct meminit *head = 0, **tail = &head;
    if (!accept_p(':'))
        return 0;
    for (;;) {
        struct meminit *m = xmalloc(sizeof(struct meminit));
        struct node *av[MAXARG];
        struct sym *s;
        struct member *mm;
        i64 off;
        long end;
        int i;
        mm = tok()->kind == T_IDENT && peekn(1)->kind == T_PUNCT && peekn(1)->punct == '('
            ? find_member(c, tok()->id, &off) : 0;
        if (mm) {
            m->mem = mm;
            advance();
        } else {
            s = type_at(tp, &end);
            if (!s || !isclassy(s->ty))
                error_tok(tok(), "構築子の初期化の並びに，メンバでも基底でもない名前", 0);
            m->base = s->ty;
            while (tp < end)
                advance();
        }
        expect_p('(');
        m->n = read_args(av);
        if (m->n > MAXINITARG)
            perr("メンバの初期化の実引数が多すぎる");
        for (i = 0; i < m->n; i++)
            m->av[i] = av[i];
        /* 使い捨てのオブジェクトは，そのメンバの初期化の終わりまで */
        *tail = m;
        tail = &m->next;
        if (!accept_p(','))
            break;
    }
    return head;
}

static struct meminit *find_init(struct meminit *l, struct type *b, struct member *m)
{
    for (; l; l = l->next)
        if (m ? l->mem == m : l->base && l->base->sd == b->sd)
            return l;
    return 0;
}

/* スカラー・参照・クラスのメンバ m を初期化する */
static struct node *init_member(struct node *self, struct member *m, struct meminit *in)
{
    struct node *lv = field_ref(self, m);
    if (!in)
        return default_construct(lv);
    if (m->ty->kind == TY_REF) {
        if (in->n != 1)
            perr("参照のメンバの初期化の実引数は 1 つ");
        return mkassign(unconst(lv), bind_ref(in->av[0], m->ty));
    }
    if (isclassy(m->ty)) {
        struct node *c = construct(lv, in->av, in->n, 0);
        if (!c && in->n == 0)
            c = mkcall(builtin_fn("memset"), voidptr(mkaddr(lv)), mknum(0, &ty_int),
                       mknum(tsize(m->ty), &ty_uint), 0, 0);
        return c;
    }
    if (m->ty->kind == TY_ARRAY) {
        if (in->n)
            perr("配列のメンバは () でだけ初期化できる");
        if (default_construct(lv))
            return default_construct(lv);
        return mkcall(builtin_fn("memset"), voidptr(mkaddr(lv)), mknum(0, &ty_int),
                      mknum(tsize(m->ty), &ty_uint), 0, 0);
    }
    if (in->n > 1)
        perr("スカラーのメンバの初期化の実引数は 1 つ");
    return mkassign(unconst(lv), in->n ? assign_conv(in->av[0], unqual(m->ty))
                    : conv(mknum(0, &ty_int), unqual(m->ty)));
}

/* goto とラベルの位置の後始末 */
struct jumprec {
    struct node *go;
    struct name *name;
    struct cleanup *clean;
    struct jumprec *next;
};
static struct jumprec *gotos, *labels;

static void note_jump(struct jumprec **l, struct node *go, struct name *n)
{
    struct jumprec *j = xmalloc(sizeof(struct jumprec));
    j->go = go;
    j->name = n;
    j->clean = curclean;
    j->next = *l;
    *l = j;
}

/* goto で出ていく区間の後始末を付ける。行き先と共通の部分は残す */
static void settle_jumps(void)
{
    struct jumprec *g, *l;
    struct cleanup *c, *d;
    for (g = gotos; g; g = g->next) {
        for (l = labels; l && l->name != g->name; l = l->next)
            ;
        if (!l)
            continue;           /* 無いラベルは生成の段が誤りにする */
        for (c = g->clean; c; c = c->up) {
            for (d = l->clean; d && d != c; d = d->up)
                ;
            if (d)
                break;
        }
        g->go->b = cleanups_to(g->clean, c);
    }
}

/* 関数 s の本体を今の位置 ({ か，構築子なら :) から読む。lex は名前を探し
 * 始める範囲 */
static void cxx_funcbody(struct sym *s, struct scope *lex)
{
    struct sym *savefn = curfn, **pt = &s->params;
    struct scope *savescope = curscope;
    struct cleanup *sclean = curclean, *sloop = loopclean;
    struct temp *stemps = temps;
    struct jumprec *sg = gotos, *sl = labels;
    struct swctx *ssw = cursw;
    struct param *p;
    struct node *body = mkstmt(S_BLOCK), **tail = &body->a, *self = 0;
    int savelevel = level, sloopd = loopdepth, scond = condnest;
    if (s->body && s->noextdef && !s->emitted) {
        /* gnu_inline の本体の後に，外部の定義が来た */
        s->body = 0;
        s->params = s->locals = 0;
        s->noextdef = s->isinline = 0;
        s->at.weak = 0;
    }
    if (s->body)
        error_tok(tok(), "関数の再定義", s->name->s);
    curfn = s;
    curscope = lex;
    curclean = loopclean = 0;
    temps = 0;
    gotos = labels = 0;
    cursw = 0;
    loopdepth = condnest = 0;
    level = 0;
    push_scope();
    s->defined = 1;
    s->params = 0;
    for (p = s->fty->params; p; p = p->next) {
        struct sym *ps = bind(p->name, SY_VAR, p->ty);
        ps->isparam = 1;
        ps->name = p->name;
        *pt = ps;
        pt = &ps->pnext;
    }
    if (s->isctor) {
        struct type *c = s->cls;
        struct meminit *in = ctor_inits(c), *mi;
        struct base *b;
        struct member *m;
        self = this_object();
        for (b = c->sd->bases; b; b = b->next) {
            mi = find_init(in, b->ty, 0);
            append(&tail, full_expr_or0(construct(subobject(self, b->ty, b->off),
                                                  mi ? mi->av : 0, mi ? mi->n : 0, 0)));
        }
        if (c->sd->poly)
            append(&tail, set_vptr(self, c));
        for (m = c->sd->mem; m; m = m->next) {
            if (m->bw == 0)
                continue;
            append(&tail, full_expr_or0(init_member(self, m, find_init(in, 0, m))));
            if (!m->name && isclassy(m->ty)) {
                /* 無名の共用体の中のメンバ */
                for (mi = in; mi; mi = mi->next) {
                    struct member *u;
                    for (u = m->ty->sd->mem; u; u = u->next)
                        if (u == mi->mem)
                            append(&tail, init_member(field_ref(self, m), u, mi));
                }
            }
        }
    }
    if (s->isdtor) {
        struct type *c = s->cls;
        struct base *b;
        struct member *m;
        self = this_object();
        if (c->sd->poly)
            append(&tail, set_vptr(self, c));
        for (b = c->sd->bases; b; b = b->next)
            if (has_dtor(b->ty))
                push_cleanup(call_dtor(subobject(self, b->ty, b->off), 0));
        for (m = c->sd->mem; m; m = m->next)
            if (has_dtor(m->ty))
                push_cleanup(call_dtor(field_ref(self, m), 0));
    }
    *tail = compound_stmt(0);
    tail = &(*tail)->next;
    *tail = cleanups_to(curclean, 0);
    while (*tail)
        tail = &(*tail)->next;
    if (s->sc == globscope && s->name && strcmp(s->name->s, "main") == 0) {
        /* main は return が無ければ 0 を返す (C++98 3.6.1) */
        *tail = mkstmt(S_RETURN);
        (*tail)->a = mknum(0, &ty_int);
    }
    s->body = body;
    settle_jumps();
    pop_scope();
    level = savelevel;
    curfn = savefn;
    curscope = savescope;
    curclean = sclean;
    loopclean = sloop;
    temps = stemps;
    gotos = sg;
    labels = sl;
    cursw = ssw;
    loopdepth = sloopd;
    condnest = scond;
}

static void run_deferred(void)
{
    while (deferreds) {
        struct deferred *d = deferreds;
        long save = tp;
        deferreds = d->next;
        if (!deferreds)
            deftail = &deferreds;
        tp = d->pos - 1;
        advance();
        cxx_funcbody(d->fn, d->lex);
        tp = save - 1;
        advance();
    }
}

/* クラス c のメンバ関数のうち，名前・仮引数の並び・修飾が同じもの */
static struct sym *find_method(struct scope *sc, struct name *n, struct type *t)
{
    struct sym *s;
    for (s = n->decls; s; s = s->ndecl)
        if (s->sc == sc && s->kind == SY_FUNC && !s->alias_of && sameparams(s->ty, t)
            && s->ty->memq == t->memq && (!s->isconv || sametype(s->ty->base, t->base, 0)))
            return s;
    return 0;
}

/* クラスの外の定義の仮引数の名前を，宣言の型に移す */
static void take_param_names(struct sym *s, struct type *t)
{
    struct param *p, *q = s->ty->params;
    merge_defaults(s->ty, t);
    for (p = t->params; p && q; p = p->next, q = q->next)
        q->name = p->name;
}

/* operator の後の，変換する先の型 */
static struct type *conv_type(void)
{
    struct type *t = simple_type();
    while (ispunct_('*') || ispunct_('&'))
        if (accept_p('*'))
            t = ptrto(t);
        else {
            advance();
            t = refto(t);
        }
    return t;
}

/* メンバ関数の宣言が続く位置で，構築子・解体子・変換関数なら読んで名前と型を
 * 返す。*kind は 1 構築子，2 解体子，3 変換関数。それ以外は 0 */
static struct type *special_declarator(struct scope *sc, struct name **n, int *kind)
{
    struct type *t = 0;
    *kind = 0;
    if (tok()->kind == T_IDENT && tok()->id == sc->name && peekn(1)->kind == T_PUNCT
        && peekn(1)->punct == '(' && is_paramlist(tp + 2)) {
        advance();
        *n = ctorname();
        *kind = 1;
    } else if (ispunct_('~')) {
        advance();
        expect_ident();
        *n = dtorname();
        *kind = 2;
    } else if (iskw(K_OPERATOR) && is_typename(peekn(1))) {
        advance();
        t = conv_type();
        *n = intern("(conv)", 6);
        *kind = 3;
    } else
        return 0;
    return suffixes(t ? t : &ty_void);
}

/* メンバ関数を 1 つ宣言する。本体が続けば後で読むように控える */
static struct sym *declare_method(struct type *c, struct name *n, struct type *t, int kind,
                                  struct dspec *d, struct sym **order, int *norder)
{
    struct sdef *sd = c->sd;
    struct sym *s;
    int isstatic = d->sclass == SC_STATIC;
    if (n->len >= 12 && (strncmp(n->s, "operator new", 12) == 0
                         || strncmp(n->s, "operator del", 12) == 0))
        isstatic = 1;           /* 書かなくても static (C++98 12.5) */
    if (find_method(sd->sc, n, t))
        error_tok(tok(), "メンバ関数の重なる宣言", n->s);
    s = new_method(c, n, t, isstatic, 1);
    s->at = d->at;
    s->isctor = kind == 1;
    s->isdtor = kind == 2;
    s->isconv = kind == 3;
    s->isvirt = d->isvirtual;
    s->isexplicit = d->isexplicit;
    s->isinline = d->isinline || lazybody;
    if (kind == 1) {
        sd->userctor = 1;
        if (t->params && !(t->params->next && !t->params->next->defpos)
            && t->params->ty->kind == TY_REF && isclassy(t->params->ty->base)
            && t->params->ty->base->sd == sd)
            sd->usercopy = 1;
    }
    if (kind == 2)
        sd->userdtor = 1;
    if (kind == 3) {
        s->nextconv = sd->convs;
        sd->convs = s;
    }
    if (strcmp(n->s, "operator=") == 0 && t->params && t->params->ty->kind == TY_REF
        && isclassy(t->params->ty->base) && t->params->ty->base->sd == sd) {
        sd->userassign = 1;
        sd->special[SP_ASSIGN] = s;
    }
    if (*norder >= 1024)
        perr("メンバ関数が多すぎる");
    order[(*norder)++] = s;
    if (accept_p('=')) {
        if (tok()->kind != T_NUM || tok()->val != 0)
            perr("純粋の指定が 0 でない");
        advance();
        s->ispure = 1;
    }
    if (ispunct_('{') || ispunct_(':'))
        defer_body(s, sd->sc);
    return s;
}

static void friend_decl(struct type *c)
{
    struct dspec d;
    struct name *n;
    struct type *t;
    struct sym *s;
    struct scope *ns, *save = curscope;
    for (ns = c->sd->in; ns && ns->kind != SCP_NS; ns = ns->up)
        ;
    if ((iskw(K_CLASS) || iskw(K_STRUCT) || iskw(K_UNION)) && peekn(1)->kind == T_IDENT
        && peekn(2)->kind == T_PUNCT && peekn(2)->punct == ';') {
        /* 先に宣言されていなければ，囲む名前空間に宣言する */
        int kind = iskw(K_UNION) ? TY_UNION : TY_STRUCT;
        struct name *tag = peekn(1)->id;
        if (!lookup(tag, 1)) {
            t = newtype(kind, 0, 1);
            t->sd = xmalloc(sizeof(struct sdef));
            t->sd->tag = tag;
            t->sd->align = 1;
            t->sd->in = ns;
            t->sd->self = t;
            curscope = ns;
            bind(tag, SY_TAG, t);
            curscope = save;
        }
        advance();
        advance();
        advance();
        return;
    }
    declspec(&d, 1);
    if (accept_p(';'))
        return;
    t = declarator(d.ty, &n);
    if (!n || t->kind != TY_FUNC)
        perr("friend の宣言が読めない");
    if (!declscope)
        declscope = ns;
    if (declscope->kind == SCP_CLASS) {
        expect_p(';');          /* 他のクラスのメンバ関数 */
        return;
    }
    curscope = declscope;       /* 初めての宣言なら，囲む名前空間に置く */
    s = global_sym(n, SY_FUNC, t, SC_NONE, &d.at);
    curscope = save;
    declscope = 0;
    if (d.isinline)
        s->isinline = 1;
    if (ispunct_('{')) {
        take_param_names(s, t);
        s->fty = s->ty;
        defer_body(s, c->sd->sc);
        return;
    }
    expect_p(';');
}

/* 名前 n のデータメンバを，クラスの範囲に記号として置く */
static void bind_field(struct name *n, struct type *t, int ismutable)
{
    struct sym *s;
    if (!n)
        return;
    s = bind(n, SY_FIELD, t);
    s->ismutable = ismutable;
}

/* 無名の共用体・構造体のメンバを，外のクラスの範囲にも置く */
static void bind_anonymous(struct type *t)
{
    struct member *m;
    for (m = t->sd->mem; m; m = m->next)
        if (m->name)
            bind_field(m->name, m->ty, 0);
        else if (isclassy(m->ty) && m->bw < 0)
            bind_anonymous(m->ty);
}

/* 基底とメンバから，作る・写す・壊すことが自明かを決める */
static void class_traits(struct type *t)
{
    struct sdef *sd = t->sd;
    struct base *b;
    struct member *m;
    sd->ntctor = sd->poly || (sd->userctor != 0);
    sd->ntcopy = sd->poly || sd->usercopy;
    sd->ntassign = sd->userassign;
    sd->ntdtor = sd->userdtor;
    for (b = sd->bases; b; b = b->next) {
        sd->ntctor |= b->ty->sd->ntctor || b->ty->sd->userctor;
        sd->ntcopy |= b->ty->sd->ntcopy;
        sd->ntassign |= b->ty->sd->ntassign;
        sd->ntdtor |= b->ty->sd->ntdtor;
    }
    for (m = sd->mem; m; m = m->next) {
        struct type *e = elemtype(m->ty);
        if (!isclassy(e))
            continue;
        sd->ntctor |= e->sd->ntctor || e->sd->userctor;
        sd->ntcopy |= e->sd->ntcopy;
        sd->ntassign |= e->sd->ntassign;
        sd->ntdtor |= e->sd->ntdtor;
    }
}

/* t と，その位置 0 の空の部分に，クラス b が現れるか (同じ型の空の部分を同じ
 * 番地に置かないため) */
static int empty_at0(struct type *t, struct type *b)
{
    struct base *p;
    if (!isclassy(t))
        return 0;
    if (t->sd == b->sd)
        return 1;
    for (p = t->sd->bases; p; p = p->next)
        if (p->off == 0 && empty_at0(p->ty, b))
            return 1;
    if (t->sd->mem && t->sd->mem->off == 0 && t->sd->mem->bw < 0)
        return empty_at0(elemtype(t->sd->mem->ty), b);
    return 0;
}

/* クラスの配置 (Itanium C++ ABI 2.4)。基底を先に置き，その後にメンバを置く */
static void cxx_layout(struct type *t, int kind)
{
    struct sdef *sd = t->sd;
    struct base *b, *q;
    struct member *m;
    i64 pos = 0;
    int align = sd->align > 1 ? sd->align : 1, pod;
    int newvptr = 0;
    if (sd->poly) {
        for (b = sd->bases; b && !b->ty->sd->poly; b = b->next)
            ;
        if (!b)
            newvptr = 1;
        else if (b != sd->bases)
            perr("多態の基底が先頭にない継承は扱わない");
    }
    if (newvptr) {
        pos = 4;
        if (align < 4)
            align = 4;
    }
    for (b = sd->bases; b; b = b->next) {
        struct sdef *bs = b->ty->sd;
        if (bs->isempty) {
            b->off = 0;
            for (q = sd->bases; q != b; q = q->next)
                if (q->off == 0 && empty_at0(q->ty, b->ty))
                    b->off = pos;
            if (b->off == pos && pos > 0)
                pos += 1;
            else if (b->off != 0)
                pos = b->off + 1;
            continue;
        }
        pos = (pos + bs->align - 1) / bs->align * bs->align;
        b->off = pos;
        pos += bs->dsize;
        if (bs->align > align)
            align = bs->align;
    }
    sd->align = align;
    layout_start = pos;
    layout_struct(sd, kind);
    pod = !sd->bases && !sd->userctor && !sd->userdtor && !sd->userassign && !sd->poly
        && !sd->hasprivate;
    sd->isempty = !sd->poly;
    for (m = sd->mem; m; m = m->next) {
        struct type *e = elemtype(m->ty);
        if (!(m->bw == 0))
            sd->isempty = 0;
        if (e->kind == TY_REF || (isclassy(e) && !e->sd->pod))
            pod = 0;
    }
    for (b = sd->bases; b; b = b->next)
        if (!b->ty->sd->isempty)
            sd->isempty = 0;
    /* 先頭のメンバと同じ型の空の基底は，同じ番地に置けない */
    if (sd->mem && sd->mem->bw < 0 && sd->mem->off == 0)
        for (b = sd->bases; b; b = b->next)
            if (b->ty->sd->isempty && b->off == 0 && empty_at0(elemtype(sd->mem->ty), b->ty)) {
                layout_start = talign(sd->mem->ty);
                layout_struct(sd, kind);
                break;
            }
    layout_start = 0;
    if (sd->size == 0) {
        sd->size = sd->align;
        sd->dsize = sd->isempty ? 1 : 0;
    }
    sd->pod = pod;
    if (pod)
        sd->dsize = sd->size;   /* POD の末尾の詰め物は使い回さない */
}

/* クラスの本体。基底の : か { から読む */
static void cxx_class(struct type *t, int kind, int isclass)
{
    struct sdef *sd = t->sd;
    struct scope *save = curscope;
    struct member head, *mtail = &head;
    struct base **bt = &sd->bases;
    struct sym **order = xmalloc(1024L * (long)sizeof(struct sym *));
    int norder = 0, savelevel = level, acc = !isclass;
    struct sym *savefn = curfn;
    sd->self = t;
    sd->sc = xmalloc(sizeof(struct scope));
    sd->sc->kind = SCP_CLASS;
    sd->sc->name = sd->tag;
    sd->sc->up = curscope;
    sd->sc->cls = t;
    if (accept_p(':')) {
        for (;;) {
            struct base *b = xmalloc(sizeof(struct base));
            struct sym *s;
            long end;
            for (;;) {
                if (accept_kw(K_PUBLIC))
                    continue;
                if (iskw(K_VIRTUAL))
                    perr("仮想基底は扱わない");
                if (iskw(K_PRIVATE) || iskw(K_PROTECTED))
                    perr("public でない継承は扱わない");
                break;
            }
            s = type_at(tp, &end);
            if (!s || !isclassy(s->ty) || !iscomplete(s->ty))
                error_tok(tok(), "基底が完全なクラスでない", 0);
            while (tp < end)
                advance();
            b->ty = unqual(s->ty);
            *bt = b;
            bt = &b->next;
            if (!accept_p(','))
                break;
        }
    }
    expect_p('{');
    curscope = sd->sc;
    level = 0;
    curfn = 0;
    classdepth++;
    if (sd->tag) {
        struct sym *inj = bind(sd->tag, SY_TYPEDEF, t);
        inj->isinjected = 1;
    }
    head.next = 0;
    while (!accept_p('}')) {
        struct dspec d;
        struct name *n = 0;
        struct type *mt;
        int k, ismutable = 0;
        struct dspec pre;
        if (accept_p(';') || accept_kw(K_EXTENSION))
            continue;
        if (iskw(K_PUBLIC) || iskw(K_PRIVATE) || iskw(K_PROTECTED)) {
            acc = iskw(K_PUBLIC);
            advance();
            expect_p(':');
            continue;
        }
        if (accept_kw(K_FRIEND)) {
            friend_decl(t);
            continue;
        }
        if (accept_kw(K_USING)) {
            using_decl();
            continue;
        }
        if (iskw(K_TEMPLATE)) {
            template_decl(t);
            continue;
        }
        /* 構築子・解体子・変換関数には型が無い */
        memset(&pre, 0, sizeof pre);
        for (;;) {
            if (accept_kw(K_VIRTUAL))
                pre.isvirtual = 1;
            else if (accept_kw(K_EXPLICIT))
                pre.isexplicit = 1;
            else if (accept_kw(K_INLINE))
                pre.isinline = 1;
            else if (accept_kw(K_MUTABLE))
                ismutable = 1;
            else
                break;
        }
        mt = special_declarator(sd->sc, &n, &k);
        if (k) {
            parse_attrs(&pre.at);
            declare_method(t, n, mt, k, &pre, order, &norder);
            continue;
        }
        declspec(&d, 1);
        d.isvirtual |= pre.isvirtual;
        d.isinline |= pre.isinline;
        if (!d.ty)
            perr("メンバの型が要る");
        if (accept_p(';')) {
            /* 名前の無いクラス・共用体のメンバ。名前のあるものは宣言だけ */
            if (isclassy(d.ty) && !d.ty->sd->tag && d.sclass != SC_TYPEDEF) {
                struct member *m = xmalloc(sizeof(struct member));
                m->ty = d.ty;
                m->bw = -1;
                mtail->next = m;
                mtail = m;
                bind_anonymous(d.ty);
            }
            continue;
        }
        for (;;) {
            struct attrs ma;
            struct member *m;
            i64 bw = -1;
            memset(&ma, 0, sizeof ma);
            n = 0;
            mt = d.ty;
            if (!ispunct_(':')) {
                struct attrs *outer = declat;
                declat = &ma;
                mt = declarator(d.ty, &n);
                declat = outer;
            }
            parse_attrs(&ma);
            if (d.sclass == SC_TYPEDEF) {
                bind(n, SY_TYPEDEF, mt);
                if ((isclassy(mt) || mt->kind == TY_ENUM) && !mt->sd->tag && !mt->qual)
                    mt->sd->tag = n;
            } else if (mt->kind == TY_FUNC) {
                struct sym *s;
                merge_attrs(&ma, &d.at);
                d.at = ma;
                s = declare_method(t, n, mt, 0, &d, order, &norder);
                if (s->defined)
                    goto nextdecl;
            } else if (d.sclass == SC_STATIC) {
                struct sym *s = bind(n, SY_VAR, mt);
                s->global = 1;
                s->sclass = SC_EXTERN;
                s->at = ma;
                *gtail = s;
                gtail = &s->gnext;
                if (accept_p('='))      /* 整数の定数の初期化子 (C++98 9.4.2) */
                    s->constinit = parse_initializer(&mt, 1);
            } else {
                m = xmalloc(sizeof(struct member));
                if (accept_p(':')) {
                    bw = const_expr();
                    if (bw < 0 || bw > tsize(mt) * 8)
                        perr("ビットフィールドの幅が範囲外");
                    parse_attrs(&ma);
                }
                if (ma.mode)
                    mt = apply_mode(mt, ma.mode);
                if (ma.aligned > talign(mt)) {
                    mt = copytype(mt);
                    mt->align = ma.aligned;
                }
                m->bw = (int)bw;
                m->name = n;
                m->ty = mt;
                mtail->next = m;
                mtail = m;
                if (!acc)
                    sd->hasprivate = 1;
                bind_field(n, mt, ismutable);
            }
            if (!accept_p(','))
                break;
        }
        expect_p(';');
nextdecl:;
    }
    sd->mem = head.next;
    build_vtab(t, order, norder);
    free(order);
    cxx_layout(t, kind);
    class_traits(t);
    curscope = save;
    level = savelevel;
    curfn = savefn;
    allclasses_add(t);
    if (!sd->userdtor)
        for (norder = 0; norder < sd->nvt; norder += 2 - !sd->vtab[norder]->isdtor)
            if (sd->vtab[norder]->isdtor) {
                /* 仮想の解体子を，暗黙の解体子が上書きする */
                sd->vtab[norder] = sd->vtab[norder + 1] = special(t, SP_DTOR);
            }
    /* 具体化は本体を後回しにするので，読み残しは外のクラスのものである */
    if (--classdepth == 0 && !lazybody)
        run_deferred();
}

/* namespace の後 */
static void namespace_decl(void)
{
    struct name *n = 0;
    struct sym *s = 0;
    struct scope *save = curscope;
    if (tok()->kind == T_IDENT) {
        n = tok()->id;
        advance();
    }
    if (accept_p('=')) {
        struct name *tn;
        struct scope *sc;
        long end;
        struct sym *a;
        s = qualified(tp, &end, &tn, &sc);
        if (!s || s->kind != SY_NAMESPACE)
            perr("名前空間の別名の先が名前空間でない");
        while (tp < end)
            advance();
        expect_p(';');
        a = bind(n, SY_NAMESPACE, &ty_void);
        a->nsscope = s->nsscope;
        return;
    }
    if (!n)
        n = intern("(anonymous)", 11);
    s = lookup_in(curscope, n, 0);
    if (!s || s->kind != SY_NAMESPACE) {
        struct scope *ns = xmalloc(sizeof(struct scope));
        ns->kind = SCP_NS;
        ns->up = curscope;
        ns->name = n->s[0] == '(' ? 0 : n;
        s = bind(n, SY_NAMESPACE, &ty_void);
        s->nsscope = ns;
        if (!ns->name) {
            /* 無名の名前空間は，囲む範囲から見える */
            struct usingns *u = xmalloc(sizeof(struct usingns));
            u->ns = ns;
            u->next = curscope->usings;
            curscope->usings = u;
        }
    }
    expect_p('{');
    curscope = s->nsscope;
    cxx_decls(1);
    expect_p('}');
    curscope = save;
}

/* クラスの外での構築子・解体子・変換関数の定義 [inline] A::A (...)。違えば 0 */
static int outside_special(void)
{
    long i = tp, end;
    struct scope *sc, *save = curscope;
    struct name *n;
    struct type *t;
    struct sym *s;
    int kind, inl = 0;
    while (toks[i].kind == T_KW && toks[i].id->kw == K_INLINE) {
        i++;
        inl = 1;
    }
    if (toks[i].kind == T_PUNCT && toks[i].punct == P_SCOPE)
        i++;
    if (toks[i].kind != T_IDENT || toks[i + 1].kind != T_PUNCT || toks[i + 1].punct != P_SCOPE)
        return 0;
    /* 修飾の並びの最後の :: まで進む */
    end = i;
    while (toks[end].kind == T_IDENT && toks[end + 1].kind == T_PUNCT
           && toks[end + 1].punct == P_SCOPE)
        end += 2;
    if (!(toks[end].kind == T_IDENT && toks[end].id == toks[end - 2].id
          && toks[end + 1].kind == T_PUNCT && toks[end + 1].punct == '(')
        && !(toks[end].kind == T_PUNCT && toks[end].punct == '~')
        && !(toks[end].kind == T_KW && toks[end].id->kw == K_OPERATOR
             && is_typename(&toks[end + 1])))
        return 0;
    {
        struct sym *cs;
        long e2;
        /* クラスの名前まで (最後の :: の前) を型として引く */
        int savep = toks[end - 1].punct;
        toks[end - 1].punct = ';';
        cs = type_at(i, &e2);
        toks[end - 1].punct = savep;
        if (!cs || !isclassy(cs->ty) || !cs->ty->sd->sc)
            return 0;
        sc = cs->ty->sd->sc;
    }
    while (tp < end)
        advance();
    curscope = sc;
    t = special_declarator(sc, &n, &kind);
    curscope = save;
    if (!kind)
        perr("構築子の定義が読めない");
    s = find_method(sc, n, t);
    if (!s)
        error_tok(tok(), "クラスに無い構築子・解体子の定義", 0);
    take_param_names(s, t);
    s->isinline |= inl;
    cxx_funcbody(s, sc);
    return 1;
}

/* 名前空間の範囲の宣言の列。inbrace なら } の前で終わる */
static void cxx_decls(int inbrace)
{
    for (;;) {
        struct token *t = tok();
        if (t->kind == T_EOF) {
            if (inbrace)
                perr("波括弧が閉じていない");
            return;
        }
        if (inbrace && ispunct_('}'))
            return;
        if (accept_p(';') || accept_kw(K_EXTENSION))
            continue;
        if (iskw(K_ASM))
            perr("C++ の大域の asm は扱わない");
        if (iskw(K_TEMPLATE)) {
            template_decl(0);
            continue;
        }
        if (accept_kw(K_NAMESPACE)) {
            namespace_decl();
            continue;
        }
        if (accept_kw(K_USING)) {
            using_decl();
            continue;
        }
        if (iskw(K_EXTERN) && peekn(1)->kind == T_STR) {
            int save = externc, saveone = externone;
            advance();
            externc = strcmp(tok()->str, "C") == 0;
            if (!externc && strcmp(tok()->str, "C++") != 0)
                perr("知らない結合");
            advance();
            if (accept_p('{')) {
                externone = 0;
                cxx_decls(1);
                expect_p('}');
            } else {
                externone = 1;
                declaration(1, 0);
            }
            externc = save;
            externone = saveone;
            continue;
        }
        if (outside_special())
            continue;
        declaration(1, 0);
    }
}
