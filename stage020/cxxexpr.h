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

/* ==== 宣言子の補助 (実体は cxxdecl.h) ==== */

static int is_paramlist(long i);
static void exception_spec(void);
static struct name *declname(void);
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

/* ==== 参照 ==== */

/* 式 r を参照の型 lt に束縛し，指す先への番地を返す。左辺値でないか，型の
 * 変換が要れば，一時オブジェクトを作ってそれを指す (C++98 8.5.3) */
static struct node *bind_ref(struct node *r, struct type *lt)
{
    struct type *t = lt->base;
    struct sym *tmp;
    if (is_lvalue(r) && sametype(r->ty, t, 1) && !(r->op == N_MEMBER && r->mem->bw >= 0))
        return conv(mkaddr(r), ptrto(t));
    if (!(t->qual & Q_CONST))
        perr("const でない参照を，左辺値でないか型の違う式に束縛した");
    tmp = newtemp(t);
    return mkcomma(mkassign(mkvar(tmp), assign_conv(r, unqual(t))),
                   conv(mkaddr(mkvar(tmp)), ptrto(t)));
}

/* ==== 多重定義 ==== */

/* s と同じ有効範囲にある同じ名前の関数を順に返す (prev が 0 なら最初) */
static struct sym *next_overload(struct sym *first, struct sym *prev)
{
    struct sym *s;
    for (s = prev ? prev->ndecl : first->name->decls; s; s = s->ndecl)
        if (s->sc == first->sc && s->kind == SY_FUNC)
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
    if (a && !next_overload(s, a))
        return mkvar(real_sym(a));
    n = mknode(N_OVL, &ty_void);
    n->sym = s;
    n->val2 = isqualified;
    return n;
}

/* 型 lt (関数へのポインタか参照) に合うものを選ぶ */
static struct node *pick_overload(struct node *n, struct type *lt)
{
    struct sym *s;
    struct type *t = lt->kind == TY_PTR || lt->kind == TY_REF ? lt->base : lt;
    for (s = next_overload(n->sym, 0); s; s = next_overload(n->sym, s))
        if (sametype(s->ty, t, 1))
            return mkvar(real_sym(s));
    error_tok(tok(), "多重定義された関数のどれを指すか決まらない", n->sym->name->s);
    return 0;
}

/* 実引数 a を仮引数の型 t に渡す時の変換の悪さ。小さいほど良く，-1 は渡せない。
 * 上から: 0 そのまま，1 修飾を足す，4 昇格，8 標準の変換 (C++98 13.3.3.1) */
#define ICS_EXACT 0
#define ICS_QUAL 1
#define ICS_PROMO 4
#define ICS_CONV 8
#define ICS_ELLIPSIS 64

static int ics(struct node *a, struct type *t)
{
    struct type *f = a->ty;
    if (a->op == N_OVL) {
        struct sym *s;
        struct type *b = t->kind == TY_PTR || t->kind == TY_REF ? t->base : t;
        for (s = next_overload(a->sym, 0); s; s = next_overload(a->sym, s))
            if (sametype(s->ty, b, 1))
                return ICS_EXACT;
        return -1;
    }
    if (t->kind == TY_REF) {
        struct type *b = t->base;
        if (is_lvalue(a) && sametype(f, b, 1) && (f->qual & ~b->qual) == 0)
            return f->qual == b->qual ? ICS_EXACT : ICS_QUAL;
        if (!(b->qual & Q_CONST))
            return -1;
        return ics(a, unqual(b));
    }
    if (f->kind == TY_ARRAY)
        f = ptrto(f->base);
    else if (f->kind == TY_FUNC)
        f = ptrto(f);
    if (sametype(f, t, 1))
        return ICS_EXACT;
    if (isclassy(f) || isclassy(t))
        return -1;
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
        return isptr(f) ? ICS_CONV + 1 : -1;    /* ポインタから bool は最も悪い */
    if (isptr(t)) {
        if (isint(f))
            return is_nullptr(a) ? ICS_CONV : -1;
        if (!isptr(f))
            return -1;
        if (sametype(f->base, t->base, 1))
            return (f->base->qual & ~t->base->qual) == 0 ? ICS_QUAL : -1;
        if (t->base->kind == TY_VOID && f->base->kind != TY_FUNC)
            return (f->base->qual & ~t->base->qual) == 0 ? ICS_CONV : -1;
        return -1;
    }
    return -1;
}

#define MAXARG 64

/* 候補 s を n 個の実引数で呼ぶ時の変換の列を r に入れる。呼べなければ 0 */
static int viable(struct sym *s, struct node **av, int n, int *r)
{
    struct param *p = s->ty->params;
    int i;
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
    return !p || p->def;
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

/* 多重定義の解決 (C++98 13.3) */
static struct sym *resolve(struct node *f, struct node **av, int n)
{
    struct sym *s, *best = 0;
    int r[MAXARG], br[MAXARG], tie = 0;
    for (s = next_overload(f->sym, 0); s; s = next_overload(f->sym, s)) {
        if (best && real_sym(s) == real_sym(best))
            continue;           /* using で同じものが 2 度見えた */
        if (!viable(real_sym(s), av, n, r))
            continue;
        if (!best || better(r, br, n)) {
            best = s;
            memcpy(br, r, sizeof r);
            tie = 0;
        } else if (!better(br, r, n))
            tie = 1;
    }
    if (!best)
        error_tok(tok(), "呼べる関数が無い", f->sym->name->s);
    if (tie) {
        /* 途中で並んだものより後の候補が良いことがあるので，最良を確かめる */
        for (s = next_overload(f->sym, 0); s; s = next_overload(f->sym, s))
            if (real_sym(s) != real_sym(best) && viable(real_sym(s), av, n, r)
                && !better(br, r, n))
                error_tok(tok(), "多重定義の解決があいまい", f->sym->name->s);
    }
    return real_sym(best);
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
            a = assign_conv(a, p->ty);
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
        struct node *w;
        if (!p->def)
            perr("引数が少なすぎる");
        w = xmalloc(sizeof(struct node));
        *w = *p->def;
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
    return c;
}

/* ( の後の実引数を読んで呼ぶ */
static struct node *cxx_call(struct node *f)
{
    struct node *av[MAXARG];
    int n = 0;
    if (!accept_p(')')) {
        for (;;) {
            if (n >= MAXARG)
                perr("実引数が多すぎる");
            av[n++] = assign_expr();
            if (!accept_p(','))
                break;
        }
        expect_p(')');
    }
    if (f->op == N_OVL)
        f = mkvar(resolve(f, av, n));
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
        if (!is_lvalue(e))
            return mkderef(bind_ref(e, t));
        c = mknode(N_CAST, ptrto(t->base));
        c->a = mkaddr(e);
        return mkderef(c);
    }
    if (isclassy(t)) {
        if (sametype(e->ty, t, 1))
            return e;
        perr("クラスへのキャストは扱わない");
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
    struct node *e;
    if (accept_p(')')) {
        if (isclassy(t))
            perr("クラスの一時オブジェクトは扱わない");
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
            if (!s)
                error_tok(t, "宣言されていない演算子の関数", n->s);
            return mkfuncname(s, 0);
        case K_THIS:
            perr("メンバ関数の外の this");
            break;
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
    s = qualified(tp, &end, &n, &in);
    if (!s) {
        if (in)
            error_tok(t, "有効範囲に無い名前", n ? n->s : 0);
        return 0;               /* 組込み関数・__func__ と，誤りの報告は C の側で */
    }
    if (s->kind == SY_NAMESPACE || s->kind == SY_TEMPLATE)
        error_tok(t, "式に使えない名前", n->s);
    while (tp < end)
        advance();
    if (istypesym(s)) {
        if (!ispunct_('('))
            error_tok(t, "型の名前を式に使った", n->s);
        advance();
        return functional_cast(s->ty);
    }
    if (s->kind == SY_FUNC)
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
    c = decay(c);
    if (!isscalar(c->ty))
        perr("条件がスカラーでない");
    s->a = c;
    if (kw == K_WHILE)
        loopdepth++;
    s->b = stmt();
    if (kw == K_WHILE)
        loopdepth--;
    else if (accept_kw(K_ELSE))
        s->c = stmt();
    pop_scope();
    return s;
}
