# clang の -ast-dump (文字の形) を読み，GCC 7 のソースが使う C++ の形を
# 1 行に「形 <TAB> file:line:col」で出す (docs/stage017-gcc7.md)。
# SPDX-License-Identifier: Apache-2.0
#
#   clang++ ... -Xclang -ast-dump x.c | awk -v src=<GCC の木> -v inc=<GMP 等> -f gcc7-ast.awk
#
# 数えるのは GCC の木 (src) と，そこから生成したファイル (相対経路) に
# 書かれた節だけである。host の libstdc++ / libc の header と GMP・MPFR・MPC の
# header の節は数えない。位置で重なりを除くので，同じ header を読む単位を
# 合わせて sort -u すれば「違う場所の数」になる。具体化された
# テンプレートの節は元のテンプレートと同じ位置を持つので，二重に数えない。
#
# 「@file <TAB> 名前」で読んだファイルを，「@kind <TAB> 種類」で現れた節の
# 種類を出す。後者は，形に分けていない節が残っていないかを見るためにある。
#
# 数えられないものが 2 つある。explicit は dump に印が出ない (gcc7.sh std が字面で
# 数える)。NULL や va_arg のように host の header のマクロから来る節は，位置が
# その header になるので数に入らない。
#
# 最後に統計を「@inst <TAB> 数」の形で出す。
#   @class-inst  具体化したクラス (libstdc++ のものを含む)
#   @func-inst   具体化した関数テンプレート
#
# mawk で動くこと (gawk の拡張を使わない)。

# 位置 1 つを読んで cf / cl / cc (file / line / col) を進める。
# clang は前に出した位置と同じ file / line を省くので，AST を先頭から
# 全部読んで状態を保つ必要がある
function loc1(t,   n, p) {
    if (t == "INV") return
    n = split(t, p, ":")
    if (n == 2 && p[1] == "col") { cc = p[2]; return }
    if (n == 3 && p[1] == "line") { cl = p[2]; cc = p[3]; return }
    if (n >= 3) { cc = p[n]; cl = p[n - 1]; cf = substr(t, 1, length(t) - length(p[n]) - length(p[n - 1]) - 2) }
}

# file の種別。1: 数える  0: 数えない  2: 親と同じ (字句の貼り合わせで作られた位置)
function own(f) {
    if (f in owned) return owned[f]
    if (f == "SCR") owned[f] = 2
    else if (index(f, src "/") == 1) owned[f] = 1
    else if (f == "BLT" || f == "CMD" || f ~ /^\//) owned[f] = 0
    else if (inc != "" && index(f, inc "/") == 1) owned[f] = 0
    else owned[f] = 1
    return owned[f]
}

function short(f,   s) {
    if (f in shortn) return shortn[f]
    s = f
    if (index(s, src "/") == 1) s = substr(s, length(src) + 2)
    while (match(s, /[^\/]+\/\.\.\//)) s = substr(s, 1, RSTART - 1) substr(s, RSTART + RLENGTH)
    gsub(/\.\//, "", s)
    shortn[f] = s
    return s
}

function emit(k,   key) {
    key = k "\t" at[d]
    if (key in done) return
    done[key] = 1
    print key
}

# 引用符で囲まれた最初の型。'typedef の名前':'元の型' の形なら元の型を返す
function type1(t,   a, b) {
    a = index(t, "'"); if (!a) return ""
    t = substr(t, a + 1)
    b = index(t, "'"); if (!b) return ""
    a = substr(t, 1, b - 1)
    if (substr(t, b, 3) == "':'") { t = substr(t, b + 3); return substr(t, 1, index(t, "'") - 1) }
    return a
}

function isref(t) { return t ~ /&$/ }

BEGIN { OFS = "\t"; cf = "CMD"; ninst = 0; nfinst = 0 }

{
    match($0, /^[ |`-]*/)
    d = RLENGTH / 2
    r = substr($0, RLENGTH + 1)
}

# 基底クラスの並び (節ではなく record の子の 1 行)。
r ~ /^(virtual )?(public|protected|private) '/ {
    p = d - 1
    if (ok[p] && kind[p] ~ /Record|ClassTemplate/) {
        d = p
        emit("class.base")
        if (++nbase[p] == 2) emit("class.multiple-base")
        if (r ~ /^virtual/) emit("class.virtual-base")
        if (r !~ /public/) emit("class.nonpublic-base")
    }
    next
}

r ~ /^CXXCtorInitializer / {
    if (ok[d - 1] && !impl[d - 1]) { d--; emit(r ~ /^CXXCtorInitializer Field/ ? "class.member-init" : "class.base-init") }
    next
}

r ~ /^TemplateArgument/ {
    if (kind[d - 1] ~ /^(TemplateTypeParm|NonTypeTemplateParm|TemplateTemplateParm)Decl$/ && ok[d - 1]) { d--; emit("template.default-argument") }
    next
}

{
    sp = index(r, " 0x")
    if (!sp) next
    K = substr(r, 1, sp - 1)
    if (K !~ /^[A-Za-z]+$/) next
    r = substr(r, sp + 1)
    sub(/^0x[0-9a-f]+ /, "", r)
    outer = 0
    while (r ~ /^(parent|prev) 0x/) { if (r ~ /^parent/) outer = 1; sub(/^[a-z]+ 0x[0-9a-f]+ /, "", r) }
    kind[d] = K; ok[d] = 0; impl[d] = 0; nbase[d] = 0; child[d] = 0; inst[d] = 0
    if (d) child[d - 1]++
    if (substr(r, 1, 1) != "<") next
    if (index(r, "<<") || index(r, "sloc>") || index(r, "scratch") || index(r, "built-in") || index(r, "command line")) {
        gsub(/<invalid sloc>/, "INV", r); gsub(/<scratch space>/, "SCR", r)
        gsub(/<built-in>/, "BLT", r); gsub(/<command line>/, "CMD", r)
    }
    e = index(r, ">")
    n = split(substr(r, 2, e - 2), a, ", ")
    loc1(a[1]); bf = cf; bl = cl; bc = cc
    if (n > 1) loc1(a[2])
    r = substr(r, e + 2)
    isdecl = (K ~ /Decl$/)
    if (isdecl) {
        w = index(r, " "); t = w ? substr(r, 1, w - 1) : r
        if (t ~ /:[0-9]+$/) { loc1(t); bf = cf; bl = cl; bc = cc; r = w ? substr(r, w + 1) : "" }
        else if (t == "INV") r = w ? substr(r, w + 1) : ""
    }
    o = own(bf)
    if (o == 2) o = d ? ok[d - 1] : 0
    ok[d] = o
    impl[d] = (isdecl && r ~ /^implicit /) || (d && impl[d - 1] && K != "CXXRecordDecl")
}

K == "ClassTemplateSpecializationDecl" && /implicit_instantiation/ && / definition / { ninst++ }
(K == "FunctionDecl" || K == "CXXMethodDecl") && /implicit_instantiation/ { nfinst++; inst[d] = 1 }

!ok[d] { next }

!(K in kinds) { kinds[K] = 1; print "@kind", K }
{ at[d] = short(bf) ":" bl ":" bc; if (!(bf in filed)) { filed[bf] = 1; print "@file", short(bf) } }

# ---- 宣言 ----

isdecl {
    pk = d ? kind[d - 1] : ""
    inrec = (pk ~ /^(CXXRecord|ClassTemplateSpecialization|ClassTemplatePartialSpecialization)Decl$/)
    if (impl[d]) {
        # コンパイラが作る特殊メンバ関数のうち，本体を要るもの
        if (r ~ /^implicit used/ && r !~ / trivial/) {
            if (K == "CXXConstructorDecl") emit("class.implicit-ctor")
            if (K == "CXXDestructorDecl") emit("class.implicit-dtor")
            if (K == "CXXMethodDecl" && r ~ /operator=/) emit("class.implicit-assign")
        }
        if (K != "IndirectFieldDecl") next
    }
}

K == "CXXRecordDecl" || K == "ClassTemplateSpecializationDecl" || K == "ClassTemplatePartialSpecializationDecl" {
    if (/ definition/) {
        if (inrec || (pk == "ClassTemplateDecl" && kind[d - 2] ~ /RecordDecl|SpecializationDecl/)) emit("class.nested")
        if (pk == "DeclStmt") emit("class.local")
    }
    if (K == "ClassTemplateSpecializationDecl" && /explicit_specialization/) emit("template.class-specialization")
    if (/explicit_instantiation/) emit("template.explicit-instantiation")
    if (K == "ClassTemplatePartialSpecializationDecl") emit("template.partial-specialization")
}
K == "ClassTemplateDecl" { emit("template.class"); if (inrec) emit("template.member-class") }
K == "FunctionTemplateDecl" { emit("template.function"); if (inrec) emit("template.member-function") }
K == "TemplateTemplateParmDecl" { emit("template.template-parameter") }
K == "NonTypeTemplateParmDecl" { emit("template.nontype-parameter") }
K == "ClassTemplateDecl" || K == "FunctionTemplateDecl" { next }

K == "FunctionDecl" || K ~ /^CXX(Method|Constructor|Destructor|Conversion)Decl$/ {
    q = index(r, "'"); nm = substr(r, 1, q - 2); fl = substr(r, q); T = type1(fl)
    sub(/^((used|referenced|invalid|constexpr) )+/, "", nm)
    if (K != "FunctionDecl" && !outer) {
        if (fl ~ /' .*virtual/) emit("class.virtual-function")
        if (fl ~ /' .*pure/) emit("class.pure-virtual")
        if (fl ~ /' .*static/ && K == "CXXMethodDecl") emit("class.static-function")
        if (K == "CXXMethodDecl") emit("class.member-function")
        if (T ~ /\) const/) emit("class.const-function")
    }
    if (K == "CXXConstructorDecl" && !outer) {
        emit("class.constructor")
        if (T ~ /^void \(const [^,]*&\)/) { u = T; sub(/^void \(const /, "", u); sub(/[ <]*&\).*/, "", u); v = nm; sub(/<.*/, "", v); sub(/<.*/, "", u); if (u == v) emit("class.copy-constructor") }
    }
    if (K == "CXXDestructorDecl" && !outer) emit("class.destructor")
    if (K == "CXXConversionDecl" && !outer) emit("class.conversion-function")
    if (fl ~ /explicit_specialization/) emit("template.function-specialization")
    if (fl ~ /explicit_instantiation/) emit("template.explicit-instantiation")
    if (K != "CXXConversionDecl" && nm ~ /^operator[^A-Za-z0-9_]|^operator (new|delete)/) {
        op = substr(nm, 9); gsub(/ /, "", op)
        if (!outer) emit("operator" (K == "FunctionDecl" ? ".free " : ".member ") op)
    }
    if (T ~ /^[^(]*&\(/ || T ~ /^[^(]*& \(/) emit("reference.return")
    if (T ~ /typename /) emit("template.dependent-signature")
    # 多重定義: 同じ有効範囲で同じ名前に違う型
    if (!outer && !inst[d] && K != "CXXDestructorDecl") {
        sd = (pk == "FunctionTemplateDecl") ? d - 2 : d - 1
        if (!(pk == "FunctionTemplateDecl" && child[d - 1] > 0 && fl ~ /implicit_instantiation/)) {
            sc = (sd >= 0 && kind[sd] ~ /RecordDecl|SpecializationDecl/) ? at[sd] : "::"
            u = sc SUBSEP nm; v = T; sub(/ throw\(\)$/, "", v); sub(/ __attribute__.*/, "", v)
            if (u in ovl) { if (ovl[u] != v) emit(sc == "::" ? "overload.function" : "overload.member") } else ovl[u] = v
        }
    }
    if (fl ~ /noexcept|constexpr|default|delete/ && fl !~ /noexcept-unevaluated/ && fl ~ /' .*(noexcept|constexpr| default| delete)/) emit("cxx11.function-specifier")
}

K == "ParmVarDecl" || K == "VarDecl" || K == "FieldDecl" {
    q = index(r, "'"); T = type1(substr(r, q)); u = substr(r, q); i = match(u, /'( [a-z]|$)/); fl = i ? substr(u, i + 1) : ""
    if (T ~ /&&$/) emit("cxx11.rvalue-reference")
    else if (isref(T)) emit(K == "ParmVarDecl" ? "reference.parameter" : K == "VarDecl" ? "reference.variable" : "reference.member")
    if (T ~ /::\*/) emit("type.pointer-to-member")
    if (K == "ParmVarDecl" && fl ~ /cinit/) emit("function.default-argument")
    if (K == "FieldDecl") {
        if (fl ~ /mutable/) emit("class.mutable")
        if (T ~ /\[0\]$|\[\]$/) emit("ext.zero-or-flexible-array")
    }
    if (K == "VarDecl") {
        if (inrec) emit(fl ~ /cinit/ ? "class.static-const-init" : "class.static-member")
        if (fl ~ /callinit/) emit("init.direct")
        if (fl ~ /destroyed/) emit(pk == "DeclStmt" ? (fl ~ /static/ ? "init.static-destroyed" : "init.local-destroyed") : "init.global-destroyed")
        if (T ~ /\[[A-Za-z_(]/ && T !~ /\[[0-9]*\]$/ && pk == "DeclStmt" && T !~ /</) emit("ext.variable-length-array")
        if (d > 1 && kind[d - 2] == "ForStmt") emit("stmt.for-declaration")
    }
}
K == "AccessSpecDecl" { emit("class.access-specifier") }
K == "FriendDecl" { emit("class.friend") }
K == "IndirectFieldDecl" { emit("class.anonymous-member") }
K == "NamespaceDecl" { emit(r == "" || r ~ /^(inline)?$/ ? "namespace.unnamed" : "namespace.named") }
K == "UsingDecl" { emit(inrec ? "class.using-declaration" : "namespace.using-declaration") }
K == "UsingDirectiveDecl" { emit("namespace.using-directive") }
K == "LinkageSpecDecl" { emit("linkage.extern-" r) }
K == "StaticAssertDecl" { emit("cxx11.static-assert") }
K == "TypeAliasDecl" || K == "TypeAliasTemplateDecl" { emit("cxx11.type-alias") }
K == "EnumDecl" && r ~ /(class|struct) | '/ { emit("cxx11.scoped-enum") }

isdecl { next }

# ---- 式と文 ----

K == "CXXNewExpr" {
    if (/ array/) emit("expr.new-array")
    else if (/'operator new' 'void \*\([^']*, void \*/ || r ~ / global/) emit("expr.new-placement-or-global")
    else if (/'operator new' 'void \*\([^']*,/) emit("expr.new-class-placement")
    else emit("expr.new")
    next
}
K == "CXXDeleteExpr" { emit(/ array/ ? "expr.delete-array" : "expr.delete"); next }
K == "CXXThisExpr" { if (r !~ /implicit/) emit("expr.this"); next }
K == "CXXBoolLiteralExpr" { emit("expr.bool-literal"); next }
K == "GNUNullExpr" { emit("expr.__null"); next }
K == "CXXMemberCallExpr" { emit("expr.member-call"); next }
K == "CXXOperatorCallExpr" { emit("expr.operator-call"); next }
K == "CXXDefaultArgExpr" { emit("expr.default-argument-use"); next }
K == "CXXFunctionalCastExpr" { emit("expr.functional-cast"); next }
K == "CXXStaticCastExpr" { emit("expr.static_cast"); next }
K == "CXXConstCastExpr" { emit("expr.const_cast"); next }
K == "CXXReinterpretCastExpr" { emit("expr.reinterpret_cast"); next }
K == "CXXDynamicCastExpr" { emit("expr.dynamic_cast"); next }
K == "CXXTypeidExpr" { emit("expr.typeid"); next }
K == "CXXThrowExpr" { emit("exception.throw"); next }
K == "CXXTryStmt" { emit("exception.try"); next }
K == "CXXTemporaryObjectExpr" || K == "CXXUnresolvedConstructExpr" { emit("expr.temporary-object"); next }
K == "CXXScalarValueInitExpr" { emit("expr.value-init"); next }
K == "MaterializeTemporaryExpr" { emit("expr.temporary-bound-to-reference"); next }
K == "CXXBindTemporaryExpr" { emit("expr.temporary-destroyed"); next }
K == "CXXPseudoDestructorExpr" { emit("expr.pseudo-destructor-call"); next }
K == "CXXConstructExpr" {
    if (/'void \(const [^,']*&\)/ || /'void \([^,']*&\)/) emit(/elidable/ ? "expr.copy-construct-elidable" : "expr.copy-or-convert-construct")
    next
}
K == "ImplicitCastExpr" || K == "CStyleCastExpr" {
    if (/<UserDefinedConversion>/) emit("convert.user-defined-operator")
    else if (/<ConstructorConversion>/) emit("convert.constructor")
    else if (/<(Unchecked)?DerivedToBase/) emit("convert.derived-to-base")
    else if (/<BaseToDerived/) emit("convert.base-to-derived")
    else if (/MemberPointer/) emit("type.pointer-to-member")
    next
}
K == "UnresolvedLookupExpr" { emit("template.unresolved-lookup"); if (/\(ADL\)/) emit("template.adl-candidate"); next }
K == "UnresolvedMemberExpr" { emit("template.unresolved-member"); next }
K == "CXXDependentScopeMemberExpr" { emit("template.dependent-member"); next }
K == "DependentScopeDeclRefExpr" { emit("template.dependent-qualified-name"); next }
K == "SizeOfPackExpr" || K == "PackExpansionExpr" { emit("cxx11.variadic-template"); next }
K == "LambdaExpr" { emit("cxx11.lambda"); next }
K == "CXXForRangeStmt" { emit("cxx11.range-for"); next }
K == "CXXNullPtrLiteralExpr" { emit("cxx11.nullptr"); next }
(K == "IfStmt" || K == "WhileStmt" || K == "SwitchStmt") && /has_var/ { emit("stmt.condition-declaration"); next }
K == "StmtExpr" { emit("ext.statement-expression"); next }
K == "BinaryConditionalOperator" { emit("ext.omitted-operand-conditional"); next }
K == "DesignatedInitExpr" { emit("ext.designated-initializer"); next }
K == "CompoundLiteralExpr" { emit("ext.compound-literal"); next }
K == "CaseStmt" && /gnu_range/ { emit("ext.case-range"); next }
K == "AddrLabelExpr" { emit("ext.label-address"); next }
K == "IndirectGotoStmt" { emit("ext.computed-goto"); next }
K == "GCCAsmStmt" { emit("ext.inline-asm"); next }
K == "TypeTraitExpr" { emit("ext.type-trait"); next }
K == "FloatingLiteral" || (K ~ /Operator$/ && /> '(float|double|long double)'/) { emit("type.floating-point"); next }
K == "VAArgExpr" { emit("ext.va_arg"); next }
K == "PredefinedExpr" { emit("ext.function-name"); next }
K == "DeclRefExpr" && / Function 0x[0-9a-f]+ '__(builtin|sync|atomic)_/ {
    match($0, /'__(builtin|sync|atomic)_[a-z0-9_]+'/); emit("builtin " substr($0, RSTART + 1, RLENGTH - 2)); next
}
K ~ /^(Conditional|Binary)Operator$/ && / lvalue/ && (K ~ /^Cond/ || / ','/) { emit("expr.lvalue-conditional-or-comma"); next }

END { print "@class-inst", ninst; print "@func-inst", nfinst }
