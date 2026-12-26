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
    if (t->kind == T_KW && (t->id->kw == K_REGISTER || t->id->kw == K_ATTRIBUTE))
        return t->id->kw == K_REGISTER;
    return is_typename(t);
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

/* 宣言子の名前。無ければ 0 */
static struct name *declname(void)
{
    struct name *n;
    struct scope *sc;
    long end;
    declscope = 0;
    if (iskw(K_OPERATOR))
        return operator_name();
    if (tok()->kind == T_IDENT
        && !(peekn(1)->kind == T_PUNCT && peekn(1)->punct == P_SCOPE)) {
        n = tok()->id;
        advance();
        return n;
    }
    if (tok()->kind != T_IDENT && !ispunct_(P_SCOPE))
        return 0;
    qualified(tp, &end, &n, &sc);
    declscope = sc;
    while (tp < end)
        advance();
    if (iskw(K_OPERATOR))
        return operator_name();
    if (!n)
        perr("修飾の後ろに名前が無い");
    return n;
}

/* 既定の実引数を，再宣言の両方の型に行き渡らせる */
static void merge_defaults(struct type *a, struct type *b)
{
    struct param *p, *q;
    if (a->kind != TY_FUNC || b->kind != TY_FUNC)
        return;
    for (p = a->params, q = b->params; p && q; p = p->next, q = q->next) {
        if (!p->def)
            p->def = q->def;
        else if (!q->def)
            q->def = p->def;
    }
}

/* 今の宣言と同じものの前の宣言。無ければ 0。関数は仮引数の並びまで同じもの */
static struct sym *cxx_redecl(struct name *n, int kind, struct type *ty)
{
    struct scope *sc = declscope ? declscope : curscope;
    struct sym *s;
    while (sc->kind == SCP_BLOCK)
        sc = sc->up;            /* 局所の extern は名前空間のものを指す */
    for (s = n->decls; s; s = s->ndecl) {
        if (s->sc != sc || s->alias_of || s->kind == SY_TAG)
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

/* < から対応する > まで読み飛ばす */
static void skip_angles(void)
{
    int depth = 0, paren = 0;
    expect_p('<');
    depth = 1;
    while (depth > 0) {
        if (tok()->kind == T_EOF)
            perr("< が閉じていない");
        if (ispunct_('(') || ispunct_('['))
            paren++;
        else if (ispunct_(')') || ispunct_(']'))
            paren--;
        else if (!paren && ispunct_('<'))
            depth++;
        else if (!paren && ispunct_('>'))
            depth--;
        advance();
    }
}

/* テンプレートの宣言を読み飛ばす。使われれば「宣言されていない名前」になる */
static void skip_template(void)
{
    int depth = 0;
    advance();
    if (!ispunct_('<')) {
        while (!accept_p(';'))  /* 明示的な具体化 */
            advance();
        return;
    }
    skip_angles();
    for (;;) {
        if (tok()->kind == T_EOF)
            perr("テンプレートの宣言が閉じていない");
        if (ispunct_('{') || ispunct_('('))
            depth++;
        else if (ispunct_(')'))
            depth--;
        else if (ispunct_('}')) {
            if (--depth == 0) {
                advance();
                accept_p(';');
                return;
            }
        } else if (depth == 0 && ispunct_(';')) {
            advance();
            return;
        }
        advance();
    }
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
        }
    }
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
            skip_template();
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
        declaration(1, 0);
    }
}
