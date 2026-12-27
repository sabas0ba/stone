/* cxxtmpl.h --- ncc2 の C++ の側: テンプレート (docs/stage020-cxx.md 3.3 章)
 *
 * テンプレートは字句の範囲で持つ。具体化は，仮引数を束縛した有効範囲
 * (SCP_TPARM) を作り，その範囲を読み直して行う。
 *
 * 実引数から仮引数を決める照合だけは，仮引数を含む型 (型紙) を要る。型紙は
 * patmode の間に通常の型の読み取りで作る。仮引数は TY_TPARM，仮引数を含む
 * X<...> は TY_TID，それ以外の仮引数に依る形 (typename X<T>::y など) は
 * 照合に使えないので TY_OPAQUE (字句の範囲) とする。
 */

/* ==== 解析の状態の退避 ==== */

struct pstate {
    long tp;
    struct scope *curscope, *declscope;
    struct sym *curfn;
    int level, loopdepth, condnest, externc, externone, classdepth, structkw, userconv;
    int noexplicit, patmode, nogt, lazybody, inspec;
    long lookord;
    i64 layout_start;
    struct temp *temps;
    struct cleanup *curclean, *loopclean, *breakclean;
    struct jumprec *gotos, *labels;
    struct swctx *cursw;
    struct attrs *declat;
    struct sfinae *sfin;
    struct pstate *up;
};

static void goto_tok(long i)
{
    tp = i;
    curfile = toks[i].file;
    curline = toks[i].line;
}

static void save_state(struct pstate *s)
{
    s->tp = tp;
    s->curscope = curscope;
    s->declscope = declscope;
    s->curfn = curfn;
    s->level = level;
    s->loopdepth = loopdepth;
    s->condnest = condnest;
    s->externc = externc;
    s->externone = externone;
    s->classdepth = classdepth;
    s->structkw = structkw;
    s->userconv = userconv;
    s->noexplicit = noexplicit;
    s->patmode = patmode;
    s->nogt = nogt;
    s->lazybody = lazybody;
    s->inspec = inspec;
    s->lookord = lookord;
    s->layout_start = layout_start;
    s->temps = temps;
    s->curclean = curclean;
    s->loopclean = loopclean;
    s->breakclean = breakclean;
    s->gotos = gotos;
    s->labels = labels;
    s->cursw = cursw;
    s->declat = declat;
    s->sfin = sfin;
}

static void restore_state(struct pstate *s)
{
    goto_tok(s->tp);
    curscope = s->curscope;
    declscope = s->declscope;
    curfn = s->curfn;
    level = s->level;
    loopdepth = s->loopdepth;
    condnest = s->condnest;
    externc = s->externc;
    externone = s->externone;
    classdepth = s->classdepth;
    structkw = s->structkw;
    userconv = s->userconv;
    noexplicit = s->noexplicit;
    patmode = s->patmode;
    nogt = s->nogt;
    lazybody = s->lazybody;
    inspec = s->inspec;
    lookord = s->lookord;
    layout_start = s->layout_start;
    temps = s->temps;
    curclean = s->curclean;
    loopclean = s->loopclean;
    breakclean = s->breakclean;
    gotos = s->gotos;
    labels = s->labels;
    cursw = s->cursw;
    declat = s->declat;
    sfin = s->sfin;
}

/* 読み直しの始め: 途中の式や宣言の状態を引き継がない */
static void fresh_state(struct scope *sc, long pos)
{
    curscope = sc;
    declscope = 0;
    declat = 0;
    externc = externone = 0;
    patmode = nogt = inspec = userconv = noexplicit = condnest = 0;
    goto_tok(pos);
}

/* ==== 型紙 ==== */

static struct type *deptype(int kind)
{
    struct type *t = newtype(kind, 4, 4);
    t->dep = xmalloc(sizeof(struct tdep));
    return t;
}

static int has_dep(struct type *t);

static int targ_dep(struct targ *a)
{
    return a->kind == TA_PVAL || a->kind == TA_OPAQUE || (a->kind == TA_TYPE && has_dep(a->ty));
}

/* 型が仮引数に依るか */
static int has_dep(struct type *t)
{
    struct param *p;
    for (;;) {
        switch (t->kind) {
        case TY_TPARM: case TY_TID: case TY_OPAQUE:
            return 1;
        case TY_ARRAY:
            if (t->dep)
                return 1;
            t = t->base;
            continue;
        case TY_PTR: case TY_REF:
            t = t->base;
            continue;
        case TY_FUNC:
            for (p = t->params; p; p = p->next)
                if (has_dep(p->ty))
                    return 1;
            t = t->base;
            continue;
        }
        return 0;
    }
}

static int same_toks(long a, long ae, long b, long be)
{
    if (ae - a != be - b)
        return 0;
    for (; a < ae; a++, b++) {
        struct token *x = &toks[a], *y = &toks[b];
        if (x->kind != y->kind || x->punct != y->punct || x->id != y->id || x->val != y->val)
            return 0;
    }
    return 1;
}

static int same_targ(struct targ *a, struct targ *b)
{
    if (a->kind != b->kind)
        return 0;
    switch (a->kind) {
    case TA_TYPE: return sametype(a->ty, b->ty, 0);
    case TA_TMPL: return a->tmpl == b->tmpl;
    case TA_VAL: return a->sym == b->sym && a->val == b->val;
    case TA_PVAL: return a->val == b->val;
    }
    return same_toks(a->pos, a->end, b->pos, b->end);
}

static int same_targs(struct targ *a, struct targ *b, int n)
{
    int i;
    for (i = 0; i < n; i++)
        if (!same_targ(&a[i], &b[i]))
            return 0;
    return 1;
}

/* 型紙どうしが同じか (sametype から呼ぶ) */
static int samedep(struct type *a, struct type *b)
{
    struct tdep *x = a->dep, *y = b->dep;
    if (a->kind == TY_TPARM)
        return x->tparm == y->tparm;
    if (a->kind == TY_OPAQUE)
        return same_toks(x->pos, x->end, y->pos, y->end);
    if (a->kind == TY_ARRAY)
        return x && y ? same_targ(&x->len, &y->len) : x == y;
    return x->tmpl == y->tmpl && x->tparm == y->tparm && x->n == y->n
        && same_targs(x->args, y->args, x->n);
}

/* 位置 i の < に対応する > の次。閉じていなければ 0 */
static long angle_end(long i)
{
    int depth = 0, paren = 0;
    for (; toks[i].kind != T_EOF; i++) {
        struct token *t = &toks[i];
        if (t->kind != T_PUNCT)
            continue;
        if (t->punct == '(' || t->punct == '[')
            paren++;
        else if (t->punct == ')' || t->punct == ']') {
            if (--paren < 0)
                return 0;
        } else if (t->punct == ';' || t->punct == '{')
            return 0;
        else if (!paren && t->punct == '<')
            depth++;
        else if (!paren && t->punct == '>' && --depth == 0)
            return i + 1;
    }
    return 0;
}

/* 位置 i から，括弧の外の , か閉じ括弧 (> ) ;) までを飛ばす */
static long skip_arg(long i, int inangle)
{
    int paren = 0;
    for (; toks[i].kind != T_EOF; i++) {
        struct token *t = &toks[i];
        if (t->kind == T_IDENT && toks[i + 1].kind == T_PUNCT && toks[i + 1].punct == '<') {
            struct sym *s = lookup(t->id, 0);
            if (s && (s->kind == SY_TEMPLATE || s->isinjected)) {
                long e = angle_end(i + 1);
                if (e) {
                    i = e - 1;
                    continue;
                }
            }
        }
        if (t->kind != T_PUNCT)
            continue;
        if (t->punct == '(' || t->punct == '[' || t->punct == '{')
            paren++;
        else if (t->punct == ')' || t->punct == ']' || t->punct == '}') {
            if (--paren < 0)
                return i;
        } else if (!paren && (t->punct == ',' || t->punct == ';'
                              || (inangle && t->punct == '>')))
            return i;
    }
    return i;
}

/* 位置 [i, end) に仮引数に依る名前があるか */
static int dep_toks(long i, long end)
{
    for (; i < end; i++)
        if (toks[i].kind == T_IDENT) {
            struct sym *s = lookup(toks[i].id, 0);
            if (s && (s->kind == SY_TPVAL || (s->kind == SY_TYPEDEF && has_dep(s->ty))
                      || (s->kind == SY_TEMPLATE && !s->tmpl)))
                return 1;
        }
    return 0;
}

/* 型紙の中の値 (配列の長さか値の実引数)。仮引数に依れば 1 */
static int dep_value(struct targ *a, int inangle)
{
    long e = skip_arg(tp, inangle);
    struct sym *s;
    if (!patmode || !dep_toks(tp, e))
        return 0;
    memset(a, 0, sizeof *a);
    s = tok()->kind == T_IDENT ? lookup(tok()->id, 0) : 0;
    if (s && s->kind == SY_TPVAL && e == tp + 1) {
        a->kind = TA_PVAL;
        a->val = s->val;
    } else {
        a->kind = TA_OPAQUE;
        a->pos = tp;
        a->end = e;
    }
    goto_tok(e);
    return 1;
}

/* ==== 実引数の並び ==== */

static struct sym *fn_of_value(struct node *n)
{
    while (n->op == N_CAST || n->op == N_ADDR)
        n = n->a;
    if (n->op == N_OVL)
        n = mkfuncname1(n);
    return n->op == N_VAR && n->ty->kind == TY_FUNC ? n->sym : 0;
}

/* 位置 i の < から実引数の並びを読む。読み進めない。*end に > の次 */
static int parse_targs(long i, long *end, struct targ *out)
{
    long save = tp;
    int n = 0, savegt = nogt;
    struct sym *s;
    struct scope *savesc = declscope;   /* 実引数の型の宣言子が書き換える */
    goto_tok(i);
    expect_p('<');
    nogt = 1;
    while (!ispunct_('>')) {
        struct targ *a = &out[n];
        if (n >= MAXTARG)
            perr("テンプレートの実引数が多すぎる");
        n++;
        memset(a, 0, sizeof *a);
        s = tok()->kind == T_IDENT && peekn(1)->kind == T_PUNCT
            && (peekn(1)->punct == ',' || peekn(1)->punct == '>') ? lookup(tok()->id, 0) : 0;
        if (s && s->kind == SY_TEMPLATE) {
            a->kind = TA_TMPL;
            a->tmpl = s->tmpl;
            if (!s->tmpl) {
                a->kind = TA_PVAL;
                a->val = s->val;
            }
            advance();
        } else if (is_typename(tok())) {
            a->kind = TA_TYPE;
            a->ty = typename_();
        } else if (!dep_value(a, 1)) {
            struct node *e = cond_expr();
            a->kind = TA_VAL;
            a->ty = e->ty;
            if (!eval_int(e, &a->val)) {
                a->sym = fn_of_value(e);
                if (!a->sym)
                    perr("テンプレートの実引数が定数でない");
            }
        }
        if (!accept_p(','))
            break;
    }
    nogt = savegt;
    declscope = savesc;
    expect_p('>');
    *end = tp;
    goto_tok(save);
    return n;
}

static struct targ *copy_targs(struct targ *a, int n)
{
    struct targ *r = xmalloc((long)(n + 1) * (long)sizeof(struct targ));
    memcpy(r, a, (size_t)n * sizeof(struct targ));
    return r;
}

/* ==== 仮引数の束縛 ==== */

/* 宣言 d の仮引数のうち前から n 個を実引数 a に束縛した範囲を作る。値の
 * 実引数は仮引数の型に直す。種類が合わなければ 0 */
static struct scope *bind_params(struct tdecl *d, struct targ *a, int n, struct scope *up)
{
    struct scope *sc = xmalloc(sizeof(struct scope)), *save = curscope;
    int i;
    sc->kind = SCP_TPARM;
    sc->up = up;
    for (i = 0; i < n; i++) {
        struct tparam *p = &d->p[i];
        struct sym *s;
        if (a[i].kind != p->kind)
            return 0;
        curscope = sc;
        if (p->kind == TA_VAL) {
            struct dspec ds;
            struct name *nm;
            struct type *t;
            struct pstate st;
            save_state(&st);
            fresh_state(sc, p->tpos);
            declspec(&ds, 0);
            t = declarator(ds.ty, &nm);
            restore_state(&st);
            if (a[i].sym) {
                if (a[i].sym->kind == SY_FUNC && (t->kind == TY_PTR || t->kind == TY_REF)
                    && !sametype(t->base, a[i].sym->ty, 1))
                    return 0;           /* 型の違う関数 */
                a[i].ty = t;
                curscope = sc;
                s = p->name ? bind(p->name, SY_FUNC, a[i].sym->ty) : 0;
                if (s)
                    s->alias_of = a[i].sym;
            } else {
                a[i].ty = unqual(t);
                if (isint(a[i].ty) || isptr(a[i].ty))
                    a[i].val = wrap(a[i].val, a[i].ty);
                curscope = sc;
                s = p->name ? bind(p->name, SY_ENUMC, a[i].ty) : 0;
                if (s)
                    s->val = a[i].val;
            }
        } else if (p->name) {
            s = bind(p->name, p->kind == TA_TYPE ? SY_TYPEDEF : SY_TEMPLATE,
                     p->kind == TA_TYPE ? a[i].ty : &ty_void);
            if (p->kind == TA_TMPL)
                s->tmpl = a[i].tmpl;
        }
        curscope = save;
    }
    return sc;
}

/* 足りない実引数を既定のもので補う。補えなければ 0 */
static int complete_targs(struct tmpl *t, struct targ *a, int n)
{
    int i;
    for (i = 0; i < t->def->np; i++) {
        struct tparam *p = &t->def->p[i];
        struct scope *sc;
        struct pstate st;
        if (i < n && a[i].kind != TA_NONE)
            continue;
        if (!p->defpos)
            return 0;
        sc = bind_params(p->defin, a, i, p->defin->lex);
        if (!sc)
            return 0;
        memset(&a[i], 0, sizeof a[i]);
        save_state(&st);
        fresh_state(sc, p->defpos);
        nogt = 1;
        a[i].kind = p->kind;
        if (p->kind == TA_TYPE)
            a[i].ty = typename_();
        else if (p->kind == TA_TMPL) {
            struct sym *s = lookup(expect_ident(), 0);
            if (!s || s->kind != SY_TEMPLATE)
                perr("既定の実引数がテンプレートでない");
            a[i].tmpl = s->tmpl;
        } else {
            struct node *e = cond_expr();
            if (!eval_int(e, &a[i].val) && !(a[i].sym = fn_of_value(e)))
                perr("既定の実引数が定数でない");
        }
        restore_state(&st);
    }
    return 1;
}

static struct inst *find_inst(struct tmpl *t, struct targ *a)
{
    struct inst *in;
    for (in = t->insts; in; in = in->next)
        if (same_targs(in->args, a, in->n))
            return in;
    return 0;
}

static struct inst *new_inst(struct tmpl *t, struct targ *a)
{
    struct inst *in = xmalloc(sizeof(struct inst));
    in->tmpl = t;
    in->args = copy_targs(a, t->def->np);
    in->n = t->def->np;
    in->next = t->insts;
    t->insts = in;
    return in;
}

/* クラステンプレート t の，書かれた実引数 a (n 個) での具体化。型だけを作り，
 * 中身は要る時に読む (complete_class) */
static struct inst *class_inst(struct tmpl *t, struct targ *a, int n)
{
    struct instkey *k;
    struct inst *in;
    struct targ full[MAXTARG];
    struct type *ty;
    for (k = t->keys; k; k = k->next)
        if (k->n == n && same_targs(k->args, a, n))
            return k->in;
    if (n > t->def->np)
        perr("テンプレートの実引数が多すぎる");
    memset(full, 0, sizeof full);
    memcpy(full, a, (size_t)n * sizeof(struct targ));
    if (!complete_targs(t, full, n))
        error_tok(tok(), "テンプレートの実引数が足りない", t->name->s);
    if (!bind_params(t->def, full, t->def->np, t->def->lex))    /* 値の型を揃える */
        error_tok(tok(), "テンプレートの実引数の種類が違う", t->name->s);
    in = find_inst(t, full);
    if (!in) {
        in = new_inst(t, full);
        ty = newtype(t->kind, 0, 1);
        ty->sd = xmalloc(sizeof(struct sdef));
        ty->sd->tag = t->name;
        ty->sd->align = 1;
        ty->sd->in = t->sc;
        ty->sd->self = ty;
        ty->sd->inst = in;
        in->sym = xmalloc(sizeof(struct sym));
        in->sym->name = t->name;
        in->sym->kind = SY_TYPEDEF;
        in->sym->ty = ty;
        in->sym->sc = t->sc;
        in->sym->isinjected = 1;
    }
    k = xmalloc(sizeof(struct instkey));
    k->args = copy_targs(a, n);
    k->n = n;
    k->in = in;
    k->next = t->keys;
    t->keys = k;
    return in;
}

static struct sym *typesym(struct type *t)
{
    struct sym *s = xmalloc(sizeof(struct sym));
    s->kind = SY_TYPEDEF;
    s->ty = t;
    s->name = intern("(dependent)", 11);
    return s;
}

/* 位置 i の < から実引数を読み，X<...> の型の名前を返す。t が 0 なら型紙の中の
 * テンプレートの仮引数 (番号 tparm) */
static struct sym *template_id(struct tmpl *t, int tparm, long i, long *end)
{
    struct targ a[MAXTARG];
    int n = parse_targs(i, end, a), k;
    if (patmode)
        for (k = 0; k < n || !t; k++)
            if (!t || targ_dep(&a[k])) {
                struct type *ty = deptype(TY_TID);
                ty->dep->tmpl = t;
                ty->dep->tparm = tparm;
                ty->dep->args = copy_targs(a, n);
                ty->dep->n = n;
                return typesym(ty);
            }
    return class_inst(t, a, n)->sym;
}

/* 型紙の中で，仮引数に依る型の後ろの ::名前... を読み飛ばす */
static struct sym *opaque_chain(long start, long i, long *end, struct type *prefix)
{
    struct type *t = deptype(TY_OPAQUE);
    t->dep->prefix = prefix;
    while (toks[i].kind == T_PUNCT && toks[i].punct == P_SCOPE) {
        i++;
        if (toks[i].kind == T_KW && toks[i].id->kw == K_TEMPLATE)
            i++;
        i++;
        if (toks[i].kind == T_PUNCT && toks[i].punct == '<')
            i = angle_end(i);
    }
    t->dep->pos = start;
    t->dep->end = *end = i;
    return typesym(t);
}

/* ==== 照合 ==== */

static int strictq;             /* 修飾の違いを許さない (優先の比較) */

/* 型 a の，テンプレートと実引数 (具体化か型紙)。無ければ 0 */
static struct targ *targs_of(struct type *a, struct tmpl **t, int *n)
{
    if (a->kind == TY_TID) {
        *t = a->dep->tmpl;
        *n = a->dep->n;
        return a->dep->args;
    }
    if (isclassy(a) && a->sd->inst) {
        *t = a->sd->inst->tmpl;
        *n = a->sd->inst->n;
        return a->sd->inst->args;
    }
    return 0;
}

static int bind_targ(struct targ *out, int i, struct targ *v)
{
    if (out[i].kind != TA_NONE) {
        if (v->kind == TA_VAL && out[i].kind == TA_VAL)
            return v->val == out[i].val && v->sym == out[i].sym;
        return same_targ(&out[i], v);
    }
    out[i] = *v;
    return 1;
}

static int unify(struct type *p, struct type *a, struct targ *out);

static int unify_targ(struct targ *p, struct targ *a, struct targ *out)
{
    switch (p->kind) {
    case TA_OPAQUE:
        return 1;
    case TA_PVAL:
        return a->kind != TA_TYPE && bind_targ(out, (int)p->val, a);
    case TA_TYPE:
        if (a->kind != TA_TYPE)
            return 0;
        if (!has_dep(p->ty))
            return sametype(p->ty, a->ty, 0);
        {
            /* 実引数どうしの照合では修飾も一致しなければならない */
            int save = strictq, r;
            strictq = 1;
            r = unify(p->ty, a->ty, out);
            strictq = save;
            return r;
        }
    }
    return same_targ(p, a);
}

static int unify(struct type *p, struct type *a, struct targ *out)
{
    struct param *x, *y;
    struct targ v, *pa, *aa, trial[MAXTARG];
    struct tmpl *pt, *at;
    struct base *b;
    int pn, an, i;
    if (p->kind == TY_OPAQUE)
        return 1;
    if (strictq && (p->qual & ~a->qual))
        return 0;
    if (p->kind == TY_TPARM) {
        memset(&v, 0, sizeof v);
        v.kind = TA_TYPE;
        v.ty = unqual(a);
        if (a->qual & ~p->qual)
            v.ty = qualify(v.ty, a->qual & ~p->qual);
        return bind_targ(out, p->dep->tparm, &v);
    }
    if (strictq && p->qual != a->qual)
        return 0;
    if (!has_dep(p))
        return sametype(p, a, !strictq);
    if (p->kind == TY_TID) {
        aa = targs_of(a, &at, &an);
        pa = targs_of(p, &pt, &pn);
        if (aa && (!pt || pt == at) && pn <= an) {
            memcpy(trial, out, sizeof trial);
            if (!pt) {
                memset(&v, 0, sizeof v);
                v.kind = TA_TMPL;
                v.tmpl = at;
                if (!bind_targ(trial, p->dep->tparm, &v))
                    return 0;
            }
            for (i = 0; i < pn && unify_targ(&pa[i], &aa[i], trial); i++)
                ;
            if (i == pn) {
                memcpy(out, trial, sizeof trial);
                return 1;
            }
        }
        if (strictq || !isclassy(a) || !iscomplete(a))
            return 0;
        for (b = a->sd->bases; b; b = b->next)
            if (unify(unqual(p), b->ty, out))
                return 1;
        return 0;
    }
    if (p->kind != a->kind)
        return 0;
    switch (p->kind) {
    case TY_PTR: case TY_REF:
        return unify(p->base, a->base, out);
    case TY_ARRAY:
        if (p->dep) {
            memset(&v, 0, sizeof v);
            v.kind = TA_VAL;
            v.val = a->len;
            v.ty = &ty_uint;
            if (!unify_targ(&p->dep->len, &v, out))
                return 0;
        } else if (p->len != a->len)
            return 0;
        return unify(p->base, a->base, out);
    case TY_FUNC:
        if (p->variadic != a->variadic || !unify(p->base, a->base, out))
            return 0;
        for (x = p->params, y = a->params; x && y; x = x->next, y = y->next)
            if (!unify(unqual(x->ty), unqual(y->ty), out))
                return 0;
        return !x && !y;
    }
    return 0;
}

/* 型紙の並び p (n 個) を実引数の並び a に照合する */
static int unify_list(struct targ *p, struct targ *a, int n, struct targ *out)
{
    int i;
    for (i = 0; i < n; i++)
        if (!unify_targ(&p[i], &a[i], out))
            return 0;
    return 1;
}

/* 部分特殊化 (か関数の仮引数の並び) x が y と同じかより特殊か: y の型紙に x を
 * 当てはめられるか */
static int fits_partial(struct tdecl *x, struct tdecl *y)
{
    struct targ out[MAXTARG];
    memset(out, 0, sizeof out);
    return x->npat == y->npat && unify_list(y->pat, x->pat, x->npat, out);
}

static struct type *order_type(struct type *t)
{
    if (t->kind == TY_REF)
        t = t->base;
    return t;
}

static int fits_fn(struct tdecl *x, struct tdecl *y)
{
    struct targ out[MAXTARG];
    struct param *p, *q;
    int save = strictq, r = 1;
    memset(out, 0, sizeof out);
    strictq = 1;
    for (p = x->params, q = y->params; r && p && q; p = p->next, q = q->next) {
        struct type *a = order_type(p->ty), *b = order_type(q->ty);
        if (p->ty->kind != TY_REF || q->ty->kind != TY_REF) {
            a = unqual(a);
            b = unqual(b);
        }
        r = unify(b, a, out);
    }
    strictq = save;
    return r;
}

/* 関数テンプレート a が b より特殊か (C++98 14.5.5.2) */
static int more_special(struct tmpl *a, struct tmpl *b)
{
    return fits_fn(a->def, b->def) && !fits_fn(b->def, a->def);
}

/* ==== クラスの具体化 ==== */

/* クラス t の中身を，要れば具体化して読む */
static void complete_class(struct type *t)
{
    struct sdef *sd = t->sd;
    struct inst *in = sd->inst;
    struct tdecl *d, *best = 0;
    struct targ args[MAXTARG], bargs[MAXTARG];
    struct pstate st;
    struct scope *sc;
    int isclass;
    if (sd->complete || !in || in->explicit_ || sd->busy)
        return;
    for (d = in->tmpl->partials; d; d = d->next) {
        memset(args, 0, sizeof args);
        if (!d->hasbody || d->npat != in->n || !unify_list(d->pat, in->args, in->n, args))
            continue;
        if (best && !fits_partial(d, best))
            continue;
        best = d;
        memcpy(bargs, args, sizeof args);
    }
    if (!best) {
        best = in->tmpl->def;
        if (!best->hasbody)
            return;
        memcpy(bargs, in->args, (size_t)in->n * sizeof(struct targ));
    }
    sd->busy = 1;
    save_state(&st);
    sfin = 0;                   /* 中の誤りは通常の誤り */
    fresh_state(globscope, best->pos);
    sc = bind_params(best, bargs, best->np, best->lex);
    if (!sc)
        error_tok(tok(), "部分特殊化の仮引数が決まらない", in->tmpl->name->s);
    fresh_state(sc, best->pos);
    lookord = best->ord;
    lazybody = 1;
    curfn = 0;
    level = 0;
    isclass = iskw(K_CLASS);
    advance();
    {
        struct attrs at;
        memset(&at, 0, sizeof at);
        parse_attrs(&at);
    }
    expect_ident();
    if (ispunct_('<'))
        goto_tok(angle_end(tp));
    cxx_class(sd->self, sd->self->kind, isclass);
    restore_state(&st);
    sd->busy = 0;
}

static int iscomplete(struct type *t)
{
    if (!t->sd->complete)
        complete_class(t);
    return t->sd->complete;
}

/* ==== 関数の具体化 ==== */

static struct sym *plain_fn(struct tmpl *t, struct type *ft)
{
    struct sym *s = xmalloc(sizeof(struct sym));
    s->name = t->name;
    s->kind = SY_FUNC;
    s->ty = s->fty = ft;
    s->sc = t->sc;
    s->global = 1;
    s->file = curfile;
    s->line = curline;
    *gtail = s;
    gtail = &s->gnext;
    return s;
}

/* 位置 d->pos の関数の宣言を，今の有効範囲で読み直す。c はクラス (無ければ 0) */
static struct type *read_fn_decl(struct tdecl *d, struct type *c, struct name **n,
                                 struct dspec *ds)
{
    struct type *t;
    int kind;
    if (d->special) {
        long i;
        memset(ds, 0, sizeof *ds);
        for (i = d->pos; i < d->npos; i++)
            if (toks[i].kind == T_KW) {
                if (toks[i].id->kw == K_EXPLICIT)
                    ds->isexplicit = 1;
                else if (toks[i].id->kw == K_INLINE)
                    ds->isinline = 1;
                else if (toks[i].id->kw == K_VIRTUAL)
                    ds->isvirtual = 1;
            }
        goto_tok(d->npos);
        t = special_declarator(c->sd->sc, n, &kind);
        if (!t)
            perr("構築子のテンプレートが読めない");
        return t;
    }
    goto_tok(d->pos);
    declspec(ds, 1);
    t = declarator(ds->ty ? ds->ty : &ty_int, n);
    parse_attrs(&ds->at);
    return t;
}

/* 関数テンプレート t の，すべて決まった実引数 a での具体化。宣言だけを読む。
 * try_ なら，読めない時に誤りとせず 0 を返す (置換えの失敗) */
static struct sym *fn_inst(struct tmpl *t, struct targ *a, int try_)
{
    struct inst *in;
    struct pstate st;
    struct sfinae sf;
    struct tdecl *d = t->def;
    struct scope *sc;
    struct dspec ds;
    struct name *n;
    struct type *ft;
    struct sym *s;
    save_state(&st);
    if (try_) {
        if (setjmp(sf.jb)) {
            restore_state(&st);
            return 0;
        }
        sfin = &sf;
    }
    sc = bind_params(d, a, d->np, d->lex);
    if (!sc) {
        restore_state(&st);
        return 0;
    }
    in = find_inst(t, a);
    if (in) {
        restore_state(&st);
        return in->sym;
    }
    fresh_state(sc, d->pos);
    lookord = d->ord;
    ft = read_fn_decl(d, t->cls, &n, &ds);
    if (ft->kind != TY_FUNC)
        perr("関数テンプレートの具体化が関数でない");
    if (t->cls) {
        s = new_method(t->cls, t->name, ft, d->isstatic, 0);
        s->isctor = d->special == 1;
        s->isconv = d->special == 3;
        s->isexplicit = d->isexplicit;
    } else
        s = plain_fn(t, ft);
    s->at = ds.at;
    s->isinline = 1;
    if (ds.sclass == SC_STATIC && !t->cls)
        s->sclass = SC_STATIC;
    else
        s->at.weak = 1;
    if (ispunct_('{') || ispunct_(':')) {
        s->lazypos = tp;
        s->lazylex = sc;
        s->lazyord = d->ord;
        s->defined = 1;
    }
    if (t->fwd && t->fwd != d) {
        /* 既定の実引数は前の宣言にある */
        struct type *f2;
        fresh_state(bind_params(t->fwd, a, d->np, t->fwd->lex), t->fwd->pos);
        f2 = read_fn_decl(t->fwd, t->cls, &n, &ds);
        merge_defaults(ft, f2);
        merge_defaults(s->fty->params == ft->params ? s->fty : ft, f2);
    }
    restore_state(&st);
    in = new_inst(t, a);
    in->sym = s;
    s->finst = in;
    return s;
}

/* 型紙 t に，番号が ne 以上の (書かれた実引数で決まっていない) 仮引数があるか */
static int undecided(struct type *t, int ne);

static int undecided_targ(struct targ *a, int ne)
{
    return a->kind == TA_PVAL ? a->val >= ne : a->kind == TA_TYPE && undecided(a->ty, ne);
}

static int undecided(struct type *t, int ne)
{
    struct param *p;
    int i;
    if (t->kind == TY_TPARM)
        return t->dep->tparm >= ne;
    if (t->kind == TY_TID) {
        if (!t->dep->tmpl && t->dep->tparm >= ne)
            return 1;
        for (i = 0; i < t->dep->n; i++)
            if (undecided_targ(&t->dep->args[i], ne))
                return 1;
        return 0;
    }
    if (t->kind == TY_ARRAY && t->dep && undecided_targ(&t->dep->len, ne))
        return 1;
    if (t->kind == TY_FUNC)
        for (p = t->params; p; p = p->next)
            if (undecided(p->ty, ne))
                return 1;
    return t->kind == TY_PTR || t->kind == TY_REF || t->kind == TY_ARRAY || t->kind == TY_FUNC
        ? undecided(t->base, ne) : 0;
}

/* 実引数の式から仮引数を決め，具体化した記号を返す。合わなければ 0 */
static struct sym *deduce_call(struct tmpl *t, struct targ *ea, int ne, struct node **av, int n)
{
    struct targ a[MAXTARG];
    struct param *p = t->def->params;
    int i;
    memset(a, 0, sizeof a);
    if (ne > t->def->np)
        return 0;
    for (i = 0; i < ne; i++)
        a[i] = ea[i];
    for (i = 0; i < n; i++) {
        struct type *pt, *at;
        if (!p) {
            if (!t->def->variadic)
                return 0;
            break;
        }
        pt = p->ty;
        p = p->next;
        if (!undecided(pt, ne))
            continue;           /* 照合に使わない。変換は候補を選ぶ段で見る */
        if (av[i]->op == N_OVL) {
            /* 関数の名前。1 つに決まる時だけ使う */
            struct sym *s = av[i]->sym ? next_overload(av[i]->sym, 0) : 0;
            if (!s || next_overload(av[i]->sym, s) || s->kind != SY_FUNC || s->cls)
                continue;
            at = s->ty;
        } else
            at = av[i]->ty;
        if (pt->kind == TY_REF)
            pt = pt->base;
        else {
            if (at->kind == TY_ARRAY)
                at = ptrto(at->base);
            else if (at->kind == TY_FUNC)
                at = ptrto(at);
            at = unqual(at);
            pt = unqual(pt);
        }
        if (!unify(pt, at, a))
            return 0;
    }
    if (p && !p->defpos)
        return 0;
    if (!complete_targs(t, a, t->def->np))
        return 0;
    return fn_inst(t, a, 1);
}

/* 名前と実引数だけで決まる関数 (f<int>)。決まらなければ 0 */
static struct sym *explicit_fn(struct node *n)
{
    struct sym *s, *r = 0;
    struct targ a[MAXTARG];
    if (!n->targs)
        return 0;
    for (s = next_overload(n->sym, 0); s; s = next_overload(n->sym, s)) {
        struct sym *t = real_sym(s), *f;
        if (t->kind != SY_TEMPLATE || n->ntargs > t->tmpl->def->np)
            continue;
        memset(a, 0, sizeof a);
        memcpy(a, n->targs, (size_t)n->ntargs * sizeof(struct targ));
        if (!complete_targs(t->tmpl, a, n->ntargs))
            continue;
        f = fn_inst(t->tmpl, a, 1);
        if (f && r)
            perr("どの関数テンプレートか決まらない");
        if (f)
            r = f;
    }
    return r;
}

/* 型 ft の関数に合う，関数テンプレートの具体化 (番地を取る時・明示的な特殊化) */
static struct sym *deduce_fntype(struct tmpl *t, struct targ *ea, int ne, struct type *ft)
{
    struct targ a[MAXTARG];
    struct param *p, *q;
    int i;
    memset(a, 0, sizeof a);
    if (ne > t->def->np)
        return 0;
    for (i = 0; i < ne; i++)
        a[i] = ea[i];
    for (p = t->def->params, q = ft->params; p && q; p = p->next, q = q->next)
        if (has_dep(p->ty) ? !unify(unqual(p->ty), unqual(q->ty), a)
            : !sametype(p->ty, q->ty, 1))
            return 0;
    if (p || q || !complete_targs(t, a, t->def->np))
        return 0;
    return fn_inst(t, a, 1);
}

/* 変換関数のテンプレート t の，型 to へ変えるための具体化。無ければ 0 */
static struct sym *deduce_conv(struct tmpl *t, struct type *to)
{
    struct targ a[MAXTARG];
    memset(a, 0, sizeof a);
    if (!unify(unqual(t->def->ret), unqual(to), a) || !complete_targs(t, a, t->def->np))
        return 0;
    return fn_inst(t, a, 1);
}

/* クラスの具体化 *c と入れ子の名前 *nest。メンバ関数のクラスから求める */
static struct inst *enclosing_inst(struct type *c, struct name **nest)
{
    *nest = 0;
    if (c->sd->inst)
        return c->sd->inst->explicit_ ? 0 : c->sd->inst;
    if (c->sd->in && c->sd->in->kind == SCP_CLASS && c->sd->in->cls->sd->inst) {
        *nest = c->sd->tag;
        return c->sd->in->cls->sd->inst->explicit_ ? 0 : c->sd->in->cls->sd->inst;
    }
    return 0;
}

/* クラステンプレートの具体化か，その中のクラスか */
static int from_template(struct type *c)
{
    struct name *nest;
    return enclosing_inst(c, &nest) != 0;
}

/* クラステンプレートの具体化のメンバ関数 s の，クラスの外の定義を探す */
static int find_outside(struct sym *s)
{
    struct name *nest;
    struct inst *in = s->cls ? enclosing_inst(s->cls, &nest) : 0;
    struct tdecl *d, *dd;
    if (!in)
        return 0;
    for (d = in->tmpl->outs; d; d = d->next) {
        struct targ a[MAXTARG];
        struct pstate st;
        struct scope *sc;
        struct dspec ds;
        struct name *n;
        struct type *t;
        if (d->mname != s->name || d->nest != nest || d->isvar
            || (d->inner != 0) != (s->finst != 0) || d->npat > in->n)
            continue;
        memset(a, 0, sizeof a);
        if (!unify_list(d->pat, in->args, d->npat, a))
            continue;
        save_state(&st);
        fresh_state(globscope, d->pos);
        sc = bind_params(d, a, d->np, s->cls->sd->sc);
        dd = d;
        if (sc && d->inner) {
            if (d->inner->np != s->finst->n) {
                restore_state(&st);
                continue;
            }
            dd = d->inner;
            sc = bind_params(dd, s->finst->args, dd->np, sc);
        }
        if (!sc) {
            restore_state(&st);
            continue;
        }
        fresh_state(sc, d->pos);
        lookord = d->ord;
        t = read_fn_decl(d, s->cls, &n, &ds);
        if (t->kind == TY_FUNC && sameparams(t, s->ty) && t->memq == s->ty->memq) {
            take_param_names(s, t);
            s->lazypos = tp;
            s->lazylex = sc;
            s->lazyord = d->ord;
            s->defined = 1;
            restore_state(&st);
            return 1;
        }
        restore_state(&st);
    }
    return 0;
}

/* クラステンプレートの static メンバ変数 s の定義を読む */
static int find_outside_var(struct sym *s)
{
    struct name *nest;
    struct inst *in = s->sc && s->sc->kind == SCP_CLASS ? enclosing_inst(s->sc->cls, &nest) : 0;
    struct tdecl *d;
    for (d = in ? in->tmpl->outs : 0; d; d = d->next) {
        struct targ a[MAXTARG];
        struct pstate st;
        memset(a, 0, sizeof a);
        if (d->mname != s->name || d->nest != nest || !d->isvar || d->npat > in->n
            || !unify_list(d->pat, in->args, d->npat, a))
            continue;
        save_state(&st);
        fresh_state(globscope, d->pos);
        fresh_state(bind_params(d, a, d->np, d->lex), d->pos);
        lookord = d->ord;
        curfn = 0;
        level = 0;
        declaration(1, 0);
        restore_state(&st);
        s->at.weak = 1;
        return 1;
    }
    return 0;
}

/* 使われた関数 s の本体を読む。読めば 1 */
static int read_lazy_body(struct sym *s)
{
    struct pstate st;
    long pos;
    if (s->body || s->isspec || (s->finst && s->finst->explicit_))
        return 0;
    if (!s->lazypos && !find_outside(s))
        return 0;
    pos = s->lazypos;
    s->lazypos = 0;
    save_state(&st);
    fresh_state(s->lazylex, pos);
    lookord = s->lazyord;
    lazybody = 0;
    sfin = 0;
    cxx_funcbody(s, s->lazylex);
    restore_state(&st);
    return 1;
}

/* ==== 宣言 ==== */

/* template の後の < から仮引数の並びを読む */
static struct tdecl *template_header(struct scope *lex)
{
    struct tdecl *d = xmalloc(sizeof(struct tdecl));
    struct scope *save = curscope;
    d->lex = lex;
    d->psc = xmalloc(sizeof(struct scope));
    d->psc->kind = SCP_TPARM;
    d->psc->up = curscope;
    curscope = d->psc;
    expect_p('<');
    patmode++;
    while (!ispunct_('>')) {
        struct tparam *p = &d->p[d->np];
        struct sym *s;
        if (d->np >= MAXTARG)
            perr("テンプレートの仮引数が多すぎる");
        if ((iskw(K_CLASS) || iskw(K_TYPENAME))
            && (peekn(1)->kind == T_PUNCT
                || (peekn(1)->kind == T_IDENT && peekn(2)->kind == T_PUNCT
                    && (peekn(2)->punct == ',' || peekn(2)->punct == '>'
                        || peekn(2)->punct == '=')))) {
            advance();
            p->kind = TA_TYPE;
            if (tok()->kind == T_IDENT) {
                struct type *t = deptype(TY_TPARM);
                t->dep->tparm = d->np;
                p->name = tok()->id;
                advance();
                bind(p->name, SY_TYPEDEF, t);
            }
        } else if (iskw(K_TEMPLATE)) {
            advance();
            goto_tok(angle_end(tp));
            if (!accept_kw(K_CLASS))
                perr("テンプレートの仮引数に class が要る");
            p->kind = TA_TMPL;
            if (tok()->kind == T_IDENT) {
                p->name = tok()->id;
                advance();
                s = bind(p->name, SY_TEMPLATE, &ty_void);
                s->val = d->np;
            }
        } else {
            struct dspec ds;
            struct type *t;
            p->kind = TA_VAL;
            p->tpos = tp;
            declspec(&ds, 0);
            if (!ds.ty)
                perr("テンプレートの仮引数が読めない");
            t = declarator(ds.ty, &p->name);
            if (p->name) {
                s = bind(p->name, SY_TPVAL, t);
                s->val = d->np;
            }
        }
        d->np++;
        if (accept_p('=')) {
            p->defpos = tp;
            p->defin = d;
            goto_tok(skip_arg(tp, 1));
        }
        if (!accept_p(','))
            break;
    }
    patmode--;
    expect_p('>');
    curscope = save;
    return d;
}

/* 今の位置の宣言の残り (; か本体の終わりまで) を読み飛ばす */
static void skip_decl_rest(void)
{
    int depth = 0;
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

static void merge_tparams(struct tdecl *d, struct tdecl *old)
{
    int i;
    for (i = 0; i < d->np && i < old->np; i++)
        if (!d->p[i].defpos) {
            d->p[i].defpos = old->p[i].defpos;
            d->p[i].defin = old->p[i].defin;
        }
}

static struct sym *new_template(struct scope *sc, struct name *n, int isclass, struct tdecl *d)
{
    struct scope *save = curscope;
    struct sym *s;
    curscope = sc;
    s = bind(n, SY_TEMPLATE, &ty_void);
    curscope = save;
    s->tmpl = xmalloc(sizeof(struct tmpl));
    s->tmpl->name = n;
    s->tmpl->sc = sc;
    s->tmpl->isclass = isclass;
    s->tmpl->def = d;
    if (sc->kind == SCP_CLASS)
        s->tmpl->cls = sc->cls;
    return s;
}

/* 今の位置が，クラステンプレートの宣言か (struct X の後が { : ; <) */
static int is_class_template(void)
{
    long i = tp + 1;
    if (!iskw(K_CLASS) && !iskw(K_STRUCT) && !iskw(K_UNION))
        return 0;
    while (toks[i].kind == T_KW && toks[i].id->kw == K_ATTRIBUTE)
        for (i++; toks[i].kind != T_IDENT || (toks[i - 1].kind == T_PUNCT
                                             && toks[i - 1].punct == '('); i++)
            if (toks[i].kind == T_EOF)
                return 0;
    if (toks[i].kind != T_IDENT)
        return 0;
    i++;
    if (toks[i].kind == T_PUNCT && toks[i].punct == '<')
        i = angle_end(i);
    return toks[i].kind == T_PUNCT
        && (toks[i].punct == '{' || toks[i].punct == ':' || toks[i].punct == ';');
}

static void class_template(struct tdecl *d)
{
    int kind = iskw(K_UNION) ? TY_UNION : TY_STRUCT, isclass = iskw(K_CLASS);
    long i = tp + 1, end;
    struct name *n;
    struct sym *s;
    struct attrs at;
    d->pos = tp;
    memset(&at, 0, sizeof at);
    advance();
    parse_attrs(&at);
    i = tp;
    n = expect_ident();
    s = lookup(n, 0);
    if (s && s->isinjected && s->ty->sd->inst)
        s = 0;
    if (!ispunct_('<')) {
        struct tmpl *t;
        s = lookup_in(curscope, n, 0);
        d->hasbody = !ispunct_(';');
        if (!s) {
            s = new_template(curscope, n, 1, d);
            s->tmpl->kind = kind;
        } else if (s->kind != SY_TEMPLATE)
            error_tok(tok(), "種類の違う再宣言", n->s);
        else {
            t = s->tmpl;
            if (t->def->np != d->np)
                error_tok(tok(), "仮引数の数の違う再宣言", n->s);
            merge_tparams(d, t->def);
            if (d->hasbody || !t->def->hasbody)
                t->def = d;
            else
                merge_tparams(t->def, d);
        }
        goto_tok(i);
        skip_decl_rest();
        return;
    }
    if (!s || s->kind != SY_TEMPLATE || !s->tmpl)
        error_tok(&toks[i], "特殊化の元のテンプレートが無い", n->s);
    if (d->np == 0) {
        /* 明示的な特殊化 */
        struct targ a[MAXTARG];
        int k = parse_targs(tp, &end, a);
        struct inst *in = class_inst(s->tmpl, a, k);
        in->explicit_ = 1;
        goto_tok(end);
        if (!accept_p(';')) {
            cxx_class(in->sym->ty, kind, isclass);
            expect_p(';');
        }
        return;
    }
    {
        /* 部分特殊化 */
        struct targ a[MAXTARG];
        struct scope *save = curscope;
        struct tdecl *o;
        curscope = d->psc;
        patmode++;
        d->npat = parse_targs(tp, &end, a);
        patmode--;
        curscope = save;
        d->pat = copy_targs(a, d->npat);
        goto_tok(end);
        d->hasbody = !ispunct_(';');
        for (o = s->tmpl->partials; o; o = o->next)
            if (o->npat == d->npat && o->np == d->np && same_targs(o->pat, d->pat, d->npat))
                break;
        if (o && d->hasbody) {
            d->next = o->next;
            *o = *d;            /* 前の宣言を定義で置き換える */
        } else if (!o) {
            d->next = s->tmpl->partials;
            s->tmpl->partials = d;
        }
        skip_decl_rest();
    }
}

/* 関数 (か変数) の宣言の字句を走査し，名前の位置・修飾の始まり・仮引数の
 * 並びの ( を求める。( の前に ; か = があれば変数 */
static long scan_decl(struct tdecl *d, long *chain, struct type *cls)
{
    long i = tp;
    *chain = i;
    for (;; i++) {
        struct token *t = &toks[i], *pv = &toks[i - 1];
        int after = i > tp && pv->kind == T_PUNCT && pv->punct == P_SCOPE;
        if (t->kind == T_EOF)
            perr("テンプレートの宣言が読めない");
        if (t->kind == T_KW && (t->id->kw == K_ATTRIBUTE || t->id->kw == K_TYPEOF)) {
            int k = 0;
            do {
                i++;
                if (toks[i].kind == T_PUNCT)
                    k += toks[i].punct == '(' ? 1 : toks[i].punct == ')' ? -1 : 0;
            } while (k > 0);
            continue;
        }
        if (t->kind == T_KW && t->id->kw == K_OPERATOR) {
            if (!after)
                *chain = i;
            d->npos = i;
            if (is_typename(&toks[i + 1]))
                d->special = 3;
            i += toks[i + 1].kind == T_PUNCT && (toks[i + 1].punct == '(' || toks[i + 1].punct == '[')
                ? 3 : 2;
            while (!(toks[i].kind == T_PUNCT && toks[i].punct == '('))
                i++;
            return i;
        }
        if (t->kind == T_IDENT) {
            if (!after)
                *chain = i;
            d->npos = i;
            if (toks[i + 1].kind == T_PUNCT && toks[i + 1].punct == '<') {
                long e = angle_end(i + 1);
                if (e)
                    i = e - 1;
            }
            continue;
        }
        if (t->kind == T_PUNCT && t->punct == '~') {
            if (!after)
                *chain = i;
            d->npos = i;
            d->special = 2;
            return i + 2;
        }
        if (t->kind == T_PUNCT && (t->punct == ';' || t->punct == '=')) {
            d->isvar = 1;
            return i;
        }
        if (t->kind == T_PUNCT && t->punct == '(') {
            if (*chain == d->npos ? cls && toks[d->npos].id == cls->sd->tag
                : d->npos - 1 > *chain && toks[*chain].kind == T_IDENT) {
                /* X::X か X<...>::X。最後の :: の前の名前と比べる */
                long k = d->npos - 2, p = *chain;
                if (*chain != d->npos) {
                    while (p < k) {     /* 修飾の最後の成分の頭 */
                        long q = p + 1;
                        if (toks[q].kind == T_PUNCT && toks[q].punct == '<')
                            q = angle_end(q);
                        if (q + 1 >= d->npos)
                            break;
                        p = q + 1;
                    }
                    if (toks[p].id == toks[d->npos].id)
                        d->special = 1;
                } else
                    d->special = 1;
            }
            return i;
        }
    }
}

/* 名前の位置の名前 (構築子などは専用の名前) */
static struct name *decl_id(struct tdecl *d)
{
    long save = tp;
    struct name *n;
    if (d->special == 1)
        return ctorname();
    if (d->special == 2)
        return dtorname();
    if (d->special == 3)
        return intern("(conv)", 6);
    if (toks[d->npos].kind == T_IDENT)
        return toks[d->npos].id;
    goto_tok(d->npos);
    n = operator_name();
    goto_tok(save);
    return n;
}

/* 関数の仮引数と戻り値の型紙を読む。paren は ( の位置 */
static void read_pattern(struct tdecl *d, long paren, struct scope *sc)
{
    struct scope *save = curscope, *up = d->psc->up;
    struct attrs *sat = declat;
    long i;
    declat = 0;
    if (sc)
        d->psc->up = sc;
    curscope = d->psc;
    patmode++;
    if (d->special) {
        int proto;
        goto_tok(paren + 1);
        d->params = param_list(&d->variadic, &proto);
        d->ret = &ty_void;
        if (d->special == 3) {
            goto_tok(d->npos + 1);
            d->ret = conv_type();
            goto_tok(paren);
        }
    } else {
        struct dspec ds;
        struct name *n;
        struct type *t;
        goto_tok(d->pos);
        declspec(&ds, 1);
        t = declarator(ds.ty ? ds.ty : &ty_int, &n);
        if (t->kind != TY_FUNC)
            perr("関数テンプレートの宣言が読めない");
        d->params = t->params;
        d->variadic = t->variadic;
        d->ret = t->base;
    }
    patmode--;
    d->psc->up = up;
    curscope = save;
    declscope = 0;
    declat = sat;
    for (i = tp; !(toks[i].kind == T_PUNCT && (toks[i].punct == ';' || toks[i].punct == '{')); i++)
        ;
    d->hasbody = toks[i].punct == '{';
}

/* 明示的な特殊化 template <> 関数の宣言 */
static void function_spec(void)
{
    struct dspec ds;
    struct name *n;
    struct type *t;
    struct sym *s, *f = 0, *best = 0;
    struct scope *sc;
    struct tmpl *bt = 0;
    declspec(&ds, 1);
    inspec = 1;
    nspecargs = 0;
    t = declarator(ds.ty ? ds.ty : &ty_int, &n);
    inspec = 0;
    parse_attrs(&ds.at);
    if (t->kind != TY_FUNC) {
        /* static メンバの特殊化 */
        s = declscope_is_class() ? lookup_in(declscope, n, 0) : 0;
        if (!s || s->kind != SY_VAR)
            perr("特殊化の元の変数が無い");
        s->sclass = SC_NONE;
        cxx_global_init(s);
        expect_p(';');
        return;
    }
    sc = declscope ? declscope : curscope;
    if (sc->kind == SCP_CLASS)
        f = find_method(sc, n, t);
    for (s = n->decls; s && !f; s = s->ndecl) {
        if (s->sc != sc || s->kind != SY_TEMPLATE || s->tmpl->isclass)
            continue;
        f = deduce_fntype(s->tmpl, specargs, nspecargs, t);
        if (f && (!bt || more_special(s->tmpl, bt))) {
            best = f;
            bt = s->tmpl;
        }
        f = 0;
    }
    if (best)
        f = best;
    if (!f)
        error_tok(tok(), "特殊化の元の関数テンプレートが無い", n->s);
    if (f->finst)
        f->finst->explicit_ = 1;
    f->isspec = 1;
    f->lazypos = 0;
    f->defined = 0;
    f->isinline = ds.isinline;
    f->at.weak = 0;
    if (ispunct_('{')) {
        take_param_names(f, t);
        cxx_funcbody(f, sc);
        if (f->finst)
            f->finst->explicit_ = 1;
    } else
        expect_p(';');
}

/* 字句 t が d の仮引数の名前なら，その番号 + 1 */
static int tparam_no(struct tdecl *d, struct token *t)
{
    int i;
    for (i = 0; t->kind == T_IDENT && i < d->np; i++)
        if (d->p[i].name == t->id)
            return i + 1;
    return 0;
}

/* 同じ範囲にある 2 つの宣言の，値の仮引数の型が同じか。字句で比べ，仮引数の
 * 名前は番号で比べる */
static int same_vparams(struct tdecl *x, struct tdecl *y)
{
    int i;
    for (i = 0; i < x->np; i++) {
        struct token *a, *b;
        int depth = 0;
        if (x->p[i].kind != y->p[i].kind)
            return 0;
        if (x->p[i].kind != TA_VAL)
            continue;
        for (a = &toks[x->p[i].tpos], b = &toks[y->p[i].tpos];; a++, b++) {
            int n = tparam_no(x, a);
            if (n && n == tparam_no(y, b))
                continue;
            if (a->kind == T_PUNCT && b->kind == T_PUNCT && depth == 0
                && (a->punct == ',' || a->punct == '>' || a->punct == '=')
                && (b->punct == ',' || b->punct == '>' || b->punct == '='))
                break;
            if (a->kind != b->kind || a->kind == T_EOF)
                return 0;
            if (a->kind == T_PUNCT) {
                if (a->punct != b->punct)
                    return 0;
                if (a->punct == '(' || a->punct == '<')
                    depth++;
                else if (a->punct == ')' || a->punct == '>')
                    depth--;
            } else if ((a->kind == T_IDENT || a->kind == T_KW) && a->id != b->id)
                return 0;
        }
    }
    return 1;
}

static void function_template(struct tdecl *h1, struct tdecl *h2, struct type *cls)
{
    struct tdecl *d = h2 ? h2 : h1;
    struct scope *save = curscope, *sc = curscope;
    struct sym *s;
    struct name *n;
    struct tmpl *t = 0;
    long chain, paren, end;
    int i;
    curscope = d->psc;
    d->pos = tp;
    paren = scan_decl(d, &chain, cls);
    n = decl_id(d);
    curscope = save;
    if (chain != d->npos) {
        /* 修飾された名前: クラスの外の定義 */
        long e2;
        struct sym *x = lookup(toks[chain].id, 0);
        end = chain + 1;
        while (x && x->kind == SY_NAMESPACE && toks[end].kind == T_PUNCT
               && toks[end].punct == P_SCOPE) {
            chain = end + 1;
            end = chain + 1;
            sc = x->nsscope;
            x = lookup_ns(sc, toks[chain].id, 0);
        }
        if (chain == d->npos)
            goto found;             /* 名前空間の関数 */
        if (x && x->kind == SY_TEMPLATE && x->tmpl && x->tmpl->isclass) {
            struct targ a[MAXTARG];
            curscope = h1->psc;
            patmode++;
            h1->npat = parse_targs(end, &e2, a);
            patmode--;
            curscope = save;
            for (i = 0; i < h1->npat && !targ_dep(&a[i]); i++)
                ;
            if (!h2 && i == h1->npat) {
                /* 実引数の決まったクラスのメンバテンプレート */
                x = template_id(x->tmpl, 0, end, &e2);
                if (!iscomplete(x->ty))
                    error_tok(&toks[chain], "不完全なクラスのメンバの定義", toks[chain].id->s);
                sc = x->ty->sd->sc;
                h1->npat = 0;
                goto found;
            }
            h1->pat = copy_targs(a, h1->npat);
            h1->mname = n;
            h1->inner = h2;
            h1->pos = d->pos;
            h1->npos = d->npos;
            h1->special = d->special;
            h1->isvar = d->isvar;
            if (e2 + 1 < d->npos)
                h1->nest = toks[e2 + 1].id;
            h1->next = x->tmpl->outs;
            x->tmpl->outs = h1;
            skip_decl_rest();
            return;
        }
        if (!x || !istypesym(x) || !isclassy(x->ty))
            error_tok(&toks[chain], "テンプレートの宣言の修飾が読めない", toks[chain].id->s);
        sc = x->ty->sd->sc;
    }
found:
    if (d->isvar)
        perr("変数のテンプレートは扱わない");
    read_pattern(d, paren, sc != save ? sc : 0);
    for (end = d->pos; end < d->npos; end++)
        if (toks[end].kind == T_KW) {
            d->isstatic |= toks[end].id->kw == K_STATIC;
            d->isexplicit |= toks[end].id->kw == K_EXPLICIT;
        }
    if (sc != save)
        d->lex = sc;
    for (s = n->decls; s; s = s->ndecl) {
        struct param *p, *q;
        if (s->sc != sc || s->kind != SY_TEMPLATE || s->tmpl->isclass
            || s->tmpl->def->np != d->np || s->tmpl->def->variadic != d->variadic)
            continue;
        for (p = s->tmpl->def->params, q = d->params; p && q && sametype(p->ty, q->ty, 1);
             p = p->next, q = q->next)
            ;
        /* 戻り値の型も同じでなければ別のテンプレートである (C++98 14.5.5.1) */
        if (p || q || !sametype(s->tmpl->def->ret, d->ret, 0))
            continue;
        if (sc == save && !same_vparams(s->tmpl->def, d))
            continue;
        t = s->tmpl;
        break;
    }
    if (t) {
        struct param *p, *q;
        merge_tparams(d, t->def);
        d->isstatic |= t->def->isstatic;
        d->isexplicit |= t->def->isexplicit;
        for (p = d->params, q = t->def->params; p && q; p = p->next, q = q->next)
            if (!p->defpos) {
                p->defpos = q->defpos;
                p->defsc = q->defsc;
            }
        if (d->hasbody || !t->def->hasbody) {
            t->fwd = t->def;
            t->def = d;
        }
    } else
        new_template(sc, n, 0, d);
    if (cls && d->special == 1)
        cls->sd->userctor = 1;
    if (cls && d->special == 3) {
        s = lookup_in(sc, n, 0);
        s->nextconv = cls->sd->convs;
        cls->sd->convs = s;
    }
    goto_tok(d->pos);
    skip_decl_rest();
}

/* template の宣言。cls はクラスの中ならそのクラス */
static void template_decl(struct type *cls)
{
    struct tdecl *h1, *h2 = 0;
    struct scope *save = curscope;
    advance();
    if (!ispunct_('<')) {
        while (!accept_p(';'))  /* 明示的な具体化。使う単位が作るので要らない */
            advance();
        return;
    }
    h1 = template_header(curscope);
    if (iskw(K_TEMPLATE)) {
        advance();
        curscope = h1->psc;
        h2 = template_header(save);
        curscope = save;
    }
    h1->ord = declord + 1;     /* 自身の名前は見える */
    if (h2)
        h2->ord = declord + 1;
    if (iskw(K_FRIEND)) {
        skip_decl_rest();       /* アクセスの制限を見ないので要らない */
        return;
    }
    if (is_class_template())
        class_template(h1);
    else if (h1->np == 0 && (!h2 || h2->np == 0))
        function_spec();
    else if (h1->np == 0)
        function_template(h2, 0, cls);
    else
        function_template(h1, h2, cls);
}

/* ==== 式の中 ==== */

/* 多重定義の集まり n の後ろの <実引数> を読む */
static void read_fn_targs(struct node *n)
{
    struct targ a[MAXTARG];
    struct sym *s;
    long end;
    if (!n->sym || n->targs)
        return;
    for (s = next_overload(n->sym, 0); s; s = next_overload(n->sym, s))
        if (real_sym(s)->kind == SY_TEMPLATE)
            break;
    if (!s)
        return;
    n->ntargs = parse_targs(tp, &end, a);
    n->targs = copy_targs(a, n->ntargs);
    goto_tok(end);
}

/* 既定の実引数。書かれた位置を，その有効範囲で読む */
static struct node *default_arg(struct param *p)
{
    struct node *n;
    struct pstate st;
    int c = condnest;
    struct sym *f = curfn;
    struct temp *t;
    save_state(&st);
    fresh_state(p->defsc, p->defpos);
    lookord = 0;
    condnest = c;
    curfn = f;
    n = assign_expr();
    t = temps;
    restore_state(&st);
    temps = t;
    return n;
}
