# stage015b のビルド手順と，入力・生成物の宣言。
#
# 第 6 部で足した最前線のツール (cc15l〜cc15p・pp15・pp16・ld15・ld16)。
# 前段は stage015a の cc15k である。世代を足すときはここだけが
# 作り直される。
#
# 世代ごとに step のスタンプを持つので，途中で強制終了されても失うのは
# 高々 1 世代である (docs/dev-notes.md 1.5)。

build_stage015b() {
    # 容量の世代 (第 6 部。tcc の翻訳単位が cc15k の入力バッファ容量を超える)
    ccgen cc15l cc15k stage015/cc15l.sc
    # tcc が使う C の機能 (docs/stage015-tcc.md 12.6)
    ccgen cc15m cc15l stage015/cc15m.sc
    # 整数定数の型 (C89 6.1.3.2。12.14)
    ccgen cc15n cc15m stage015/cc15n.sc
    # 局所の構造体を式で初期化する (12.22)
    ccgen cc15o cc15n stage015/cc15o.sc
    # 構造体の配置を C89 に揃える (14 章)
    ccgen cc15p cc15o stage015/cc15p.sc
    # 第 17 世代。cc15p との差は 2 か所で，どちらも「静的なオブジェクトの初期化子に
    # 文字列リテラルが出てくると値が壊れる」という 1 つの誤りの別の現れ方
    # (docs/stage017-cc.md 25 章 / 28 章)。
    # **ビルドチェーンの成果物は変わらない** —— 既存のソースはどちらの形も使っていない。
    # 使うのは tcc の作業領域だけ (tools/tcc17.sh)
    ccgen cc15q cc15p stage015/cc15q.sc
    # 第 18 世代。cc15q との差は 1 か所 4 行で，cc15q で直したものと
    # **同じ原因** —— 文字列リテラルが配列であることを型として持って
    # いなかった。cc15q は初期化子の側だけを直し，式の側 (sizeof と
    # 単項 &) を見ていなかった (docs/stage017-cc.md 31 章)。
    # **ビルドチェーンの成果物は変わらない** —— 既存のソースは文字列リテラルの
    # sizeof を使っていない
    ccgen cc15r cc15q stage015/cc15r.sc
    # 第 19 世代。文字列リテラル関連の誤りの**最後の 1 つ** ——
    # 多次元の char 配列を文字列で初期化する形 (台帳の staticstr2)。
    # 平坦化するかどうかを「下位の初期化子が入れ子か」で決める
    # (docs/stage017-cc.md 33 章)
    ccgen cc15s cc15r stage015/cc15s.sc
    # 第 20 世代。宣言指定子の列の途中に来る型修飾子 (unsigned const char)。
    # 先頭の const だけを読んでいたので，整数型指定子の環が const で
    # 抜けてしまっていた。zlib を stone の処理系で訳して判明した不足
    # (docs/stage017-gcc.md 5.1)
    ccgen cc15t cc15s stage015/cc15t.sc
    # 第 21 世代。複合代入が符号を見ていなかった —— a op= b は
    # a = a op b と同じ意味なのに，除算・剰余・右シフトの命令を
    # トークンの並び (符号つき側) のまま選んでいた。zlib の adler32 が
    # 誤った値を返す形で表に出た (docs/stage017-gcc.md 5.1)。
    # **ビルドチェーンの成果物は変わらない** —— 我々のソースは >>= / /= / %= を
    # 1 つも使っていない。だから自分自身をビルドする限り顕在化しない誤りだった
    ccgen cc15u cc15t stage015/cc15u.sc
    # 第 22 世代。スカラの初期化子を波括弧で囲んだときに中身が 2 つ以上
    # あるのは制約違反 (C89 6.5.7) なのに，黙って隣の要素へ溢れさせて
    # いた。差分試験 (tools/diff17.sh) がホストとの食い違いで見つけた。
    # **ビルドチェーンの成果物は変わらない** —— 既存のソースにこの形は無い
    ccgen cc15v cc15u stage015/cc15v.sc
    # 第 23 世代。仮引数並びの括弧付き抽象宣言子「T ( * ) ( 仮引数 )」を
    # 読めなかった。名前があれば通るのに，プロトタイプで名前を省くと
    # 1 (構文誤り) で止まる。GCC の include/obstack.h 193 行がこの形で，
    # libcpp の 12 単位を妨げていた (docs/stage017-gcc.md 8.3 の 4)。
    # **ビルドチェーンの成果物は変わらない** —— 既存のソースはプロトタイプで
    # 関数ポインタの仮引数名を省いていない
    ccgen cc15w cc15v stage015/cc15w.sc
    # 第 24 世代。型名の中の関数ポインタ「( * ) ( 仮引数 )」を cast で
    # 読めなかった。cc15w が仮引数並びの側だけを直し，cast の型名の側を
    # 見ていなかった。GCC の libcpp が obstack へ関数を渡すときにこの
    # cast を使う (docs/stage017-gcc.md 8.3 の 9)。
    # **ビルドチェーンの成果物は変わらない** —— 既存のソースは関数ポインタ型への
    # cast を使っていない
    ccgen cc15x cc15w stage015/cc15x.sc
    # 第 25 世代。条件演算子の結果の型を **then 側から取っていた**。
    # C89 6.3.15 は「一方が空ポインタ定数であれば結果は他方の型を持つ」と
    # 書いており，順序に依存しない。(k ? 0 : p) が int になるので -> を
    # 直に当てると型の誤り (5) になる。代入や返却では左辺の型へ変換する
    # 経路を通るので隠れていた (docs/stage017-gcc.md 8.3 の 12)。
    # **ビルドチェーンの成果物は変わらない** —— 既存のソースはこの形を使っていない
    ccgen cc15y cc15x stage015/cc15y.sc
    # 第 26 世代。括弧の中の宣言子「( * const 名前 )」の型修飾子を
    # 読み飛ばしていなかった。C89 6.5.4.1 の pointer は
    # 「* type-qualifier-list_opt」で，括弧の外は pstars() が既に同じ
    # ことをしている —— 括弧の中だけが持っていなかった。GCC の
    # libcpp/charset.c 455 行がこの形 (docs/stage017-gcc.md 8.3 の 11)。
    # **ビルドチェーンの成果物は変わらない** —— 既存のソースにこの形は無い
    ccgen cc15z cc15y stage015/cc15z.sc
    # 第 27 世代。小数点から始まる浮動小数点定数 (.0001) を読めなかった。
    # C89 3.1.3.1 の fractional-constant は
    # 「digit-sequence_opt . digit-sequence」で整数部を省ける。next() が
    # 数字で始まるときしか lexnum() へ渡していなかった。GCC の
    # libcpp/symtab.c の approx_sqrt がこの形
    # (docs/stage017-gcc.md 8.3 の 13)。
    # **ビルドチェーンの成果物は変わらない** —— 既存のソースにこの形は無い。
    # **ここで 1 文字の世代名が尽きた。以降は 2 文字へ延ばす**
    ccgen cc15aa cc15z stage015/cc15aa.sc
    # 第 28 世代。配列型の typedef (typedef char t[4];) を読めなかった。
    # typedef1() だけが宣言子の後置 [n] を読んでおらず，名前の次が '['
    # だと o_semi の検査に落ちて 1 になっていた。ふつうの宣言と同じ
    # pdims() を呼ぶ 1 行で揃う。GCC の libcpp/lex.c 133 行が翻訳時の
    # 表明にこの形を使う (docs/stage017-gcc.md 8.3 の 10)。
    # **ビルドチェーンの成果物は変わらない** —— 既存のソースにこの形は無い
    ccgen cc15ab cc15aa stage015/cc15ab.sc
    # 第 29 世代。差分試験をコンパイラ側へ広げて出た 5 つ。無名の
    # ビットフィールド・関数ポインタの配列・逆向きの添字を受けるように
    # し，静的な初期化子のビットフィールドと関数ポインタ越しの 64 bit
    # 返却を直した。後ろの 2 つは**通ったうえで値が違う** (bad) もので，
    # cc15u と同じ種類である (docs/stage017-gcc.md 8.8)。
    # **ビルドチェーンの成果物は変わらない** —— 既存のソースはどの形も
    # 使っていない。使っていないからこそ自分自身をビルドする限り顕在化しない
    ccgen cc15ac cc15ab stage015/cc15ac.sc
    # 第 30 世代。GCC 4.7.4 を測って残っていた C89 適合の不足 5 つ
    # (docs/stage017-gcc.md 8.3 の 1・2・3・5・6)。複文の中の
    # `struct tag ;`・ビットフィールドへの ++・括弧で囲んだ名前の
    # 宣言子・block scope の typedef と extern。gap の 5 単位が
    # ちょうどこの 5 つで，1 つずつ 1 単位を妨げていた。
    # **ビルドチェーンの成果物は変わらない** —— 既存のソースはどの形も
    # 使っていない
    ccgen cc15ad cc15ac stage015/cc15ad.sc
    # 第 31 世代。仮引数の register (C89 6.5.1 が許す唯一の記憶域クラス
    # 指定子)。pparam が ptype を直に呼んでいて，その手前で読み捨てて
    # いなかった。plocal と topdecl は前からしている。
    # **cc15ad の直しが足りなかったのではない** —— libiberty/hashtab は
    # 壁が 2 つあり，1 つめ (括弧で囲んだ名前) を通した先にこれがあった
    # (docs/stage017-gcc.md 8.3 の 14)。
    # **ビルドチェーンの成果物は変わらない** —— 既存のソースは仮引数に
    # register を書いていない
    ccgen cc15ae cc15ad stage015/cc15ae.sc
    # 第 32 世代。空の括弧の宣言 (int f();) を仮引数 0 個のプロトタイプと
    # して控えていた (C89 6.5.4.3 では仮引数について何も言わない)。
    # libiberty/regex が <stdlib.h> の後で char *realloc (); と宣言し直し，
    # 2 引数で呼ぶ形で止まっていた (docs/stage017-gcc.md 8.10)。
    # **ビルドチェーンの成果物は変わらない** —— 既存のソースは空の括弧で
    # 関数を宣言していない
    ccgen cc15af cc15ae stage015/cc15af.sc
    # 第 33 世代。関数へのポインタへのポインタ (void *(**)(size_t))，
    # ビットフィールドの幅の整数定数式 (unsigned uexp : (32 - 6))，
    # 不完全型の extern 宣言 (extern struct alloc_zone rtl_zone;)。
    # GMP の gmp.h と GCC の real.h / ggc.h の形で，gcc/ のほとんどの単位が
    # 止まっていた (docs/stage017-gcc.md 8.11)。
    # **ビルドチェーンの成果物は変わらない**
    ccgen cc15ag cc15af stage015/cc15ag.sc
    # 第 34 世代。型の基底番号の範囲 (構造体・void と算術型・配列・関数) が
    # 重なっていたのを離した。構造体が 298 個を超える単位で unsigned int が
    # 構造体と判定されていた (docs/stage017-gcc.md 8.12)。
    # **ビルドチェーンの成果物は変わらない**
    ccgen cc15ah cc15ag stage015/cc15ah.sc
    # 第 35 世代。構造体を返す関数を関数へのポインタで呼ぶ形
    # (targetm などのフックの表が double_int を返す) と，括弧で囲んだ
    # メンバの宣言子 (enum machine_mode (x [N][M]);。GCC の reload.h) を
    # 拒んでいた (docs/stage017-gcc.md 8.12)。
    # **ビルドチェーンの成果物は変わらない**
    ccgen cc15ai cc15ah stage015/cc15ai.sc
    # 第 36 世代。括弧で囲んだ typedef 名 (typedef T (name) (params);) と，
    # 局所名が typedef 名を隠す形 (仮引数 partition / 局所変数 edge)。
    # gcc/ の 53 単位を止めていた (docs/stage017-gcc.md 8.13)。
    # **ビルドチェーンの成果物は変わらない**
    ccgen cc15aj cc15ai stage015/cc15aj.sc
    # 第 37 世代。64 bit の値 (GCC の HOST_WIDE_INT) を添字・複合代入の
    # 右辺・switch の制御式・?: の片方に使う形 (docs/stage017-gcc.md 8.13)。
    # **ビルドチェーンの成果物は変わらない**
    ccgen cc15ak cc15aj stage015/cc15ak.sc
    # 第 38 世代。gcc/ に残った書き方 (静的初期化子のアドレス定数・関数型の
    # 仮引数・64 bit の定数式など) と容量をまとめて受ける
    # (docs/stage017-gcc.md 8.14)。**ビルドチェーンの成果物は変わらない**
    ccgen cc15al cc15ak stage015/cc15al.sc
    # 第 39 世代。`#pragma stone far_call` で呼出しを lui x31 + jalr にする
    # (GCC の cc1 は 1 MiB を超えて呼ぶ。docs/stage017-gcc.md 8.15)。
    # **ビルドチェーンの成果物は変わらない**
    ccgen cc15am cc15al stage015/cc15am.sc
    # 第 40 世代。単項の + と，符号なしの - / ~ の型 (`~0U >> 1` が算術
    # シフトになっていた)。幅 32 のビットフィールド (docs/stage017-gcc.md 8.15)
    ccgen cc15an cc15am stage015/cc15an.sc
    # 第 41 世代。alloca を __alloca2(n, fp) に書き換え，呼んだ関数の戻りで
    # __alloca_release(fp) を呼ぶ (docs/stage017-gcc.md 8.15)
    ccgen cc15ao cc15an stage015/cc15ao.sc
    # 第 42 世代。整数の左辺と浮動小数点の右辺の複合代入 (MPFR の eint.c の
    # `prec += -d;`。docs/stage017-gcc.md 8.15)
    ccgen cc15ap cc15ao stage015/cc15ap.sc
    # 第 43 世代。関数へのポインタの型に仮引数の情報を持たせ，ポインタを
    # 通した呼出しの実引数を仮引数の型へ揃える (GCC の cc1 の targetm の
    # 呼出し。docs/stage017-gcc.md 8.15)
    ccgen cc15aq cc15ap stage015/cc15aq.sc
    # 第 44 世代。ポインタの大小を符号なしで比べる (RAM は 0x8000_0000 から上。
    # docs/stage017-gcc.md 8.15)
    ccgen cc15ar cc15aq stage015/cc15ar.sc
    # 第 45 世代。?: の結果の型を通常の算術変換の型にする (GCC の real.c。
    # docs/stage017-gcc.md 8.15)
    ccgen cc15as cc15ar stage015/cc15as.sc
    # 第 46 世代。指示付きの初期化子と typeof (Linux の補助プログラム。
    # docs/stage019-linux.md 12 章)
    ccgen cc15at cc15as stage015/cc15at.sc
    # 容量の世代の pp (マクロ表とアリーナ。12.1)
    tool1 pp15 cc15p stage015/pp15.sc
    # 再帰抑止を直した pp (12.7)
    tool1 pp16 cc15p stage015/pp16.sc
    # tcc の .o (約 1 MB・シンボル数千) を受けるリンカ (12.8)
    tool1 ld15 cc15p stage015/ld15.sc
    # U モードで浮動小数点を使えるようにしたリンカ (12.24)
    tool1 ld16 cc15p stage015/ld16.sc
    # 未定義シンボルの**名前を言う**リンカ (docs/stage017-gcc.md 5.1)。
    # ld16 は exit(2) で拒むだけなので、呼ぶ側に出るのは
    # "cc: link failed" だけだった。通る経路のバイト列は変わらない
    tool1 ld17 cc15p stage015/ld17.sc
    # GCC の cc1 (128 MB を超えるコード) を組むリンカ (docs/stage017-gcc.md 8.15)。
    # 入出力は QEMU の RAM で受け渡す (tools/ld18.sh)。ld17 は変えない
    tool1 ld18 cc15am stage015/ld18.sc
}

do_stage015b() {
    run_stage stage015b cc15l0.bin cc15l.bin \
        cc15m0.bin cc15m.bin cc15n0.bin cc15n.bin cc15o0.bin cc15o.bin \
        cc15p0.bin cc15p.bin cc15q0.bin cc15q.bin \
        cc15r0.bin cc15r.bin cc15s0.bin cc15s.bin \
        cc15t0.bin cc15t.bin cc15u0.bin cc15u.bin \
        cc15v0.bin cc15v.bin cc15w0.bin cc15w.bin \
        cc15x0.bin cc15x.bin cc15y0.bin cc15y.bin \
        cc15z0.bin cc15z.bin cc15aa0.bin cc15aa.bin \
        cc15ab0.bin cc15ab.bin cc15ac0.bin cc15ac.bin \
        cc15ad0.bin cc15ad.bin cc15ae0.bin cc15ae.bin cc15af0.bin cc15af.bin \
        cc15ag0.bin cc15ag.bin cc15ah0.bin cc15ah.bin \
        cc15ai0.bin cc15ai.bin cc15aj0.bin cc15aj.bin \
        cc15ak0.bin cc15ak.bin cc15al0.bin cc15al.bin \
        cc15am0.bin cc15am.bin cc15an0.bin cc15an.bin \
        cc15ao0.bin cc15ao.bin cc15ap0.bin cc15ap.bin \
        cc15aq0.bin cc15aq.bin cc15ar0.bin cc15ar.bin \
        cc15as0.bin cc15as.bin cc15at0.bin cc15at.bin \
        pp15.bin pp16.bin ld15.bin ld16.bin ld17.bin ld18.bin \
        -- stage015/cc15l.sc stage015/cc15m.sc stage015/cc15n.sc \
           stage015/cc15o.sc stage015/cc15p.sc stage015/cc15q.sc \
           stage015/cc15r.sc stage015/cc15s.sc stage015/cc15t.sc \
           stage015/cc15u.sc stage015/cc15v.sc stage015/cc15w.sc \
           stage015/cc15x.sc stage015/cc15y.sc stage015/cc15z.sc \
           stage015/cc15aa.sc stage015/cc15ab.sc stage015/cc15ac.sc \
           stage015/cc15ad.sc stage015/cc15ae.sc stage015/cc15af.sc \
           stage015/cc15ag.sc stage015/cc15ah.sc stage015/cc15ai.sc \
           stage015/cc15aj.sc stage015/cc15ak.sc stage015/cc15al.sc \
           stage015/cc15am.sc stage015/cc15an.sc stage015/cc15ao.sc \
           stage015/cc15ap.sc stage015/cc15aq.sc stage015/cc15ar.sc \
           stage015/cc15as.sc stage015/cc15at.sc \
           stage015/pp15.sc stage015/pp16.sc stage015/ld15.sc \
           stage015/ld16.sc stage015/ld17.sc stage015/ld18.sc \
           tmp/build/stage015a.stamp tools/build/stage015b.sh
}
