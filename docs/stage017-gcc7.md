# Stage 17 第 6 部: GCC 7 を訳す C++ の範囲 (案 A)

## 0. 本書の対象

[stage017-gcc.md](stage017-gcc.md) 6.1 の 5 の決定を記録する。GCC 7 の版，stone の処理系が受ける C++ の範囲，C++ の実行時の範囲，未決事項を置く。

決定の根拠は `tools/gcc7.sh` による静的な測定で，値は `tests/stage017/expected/gcc7-*.txt` にある。host の g++ で GCC 7.5.0 の `all-gcc` を組み，その命令行で全単位を clang に読ませて，GCC のソースと生成物に書かれた C++ の形を数えた。stone の処理系はまだ使っていない。

## 1. 対象 (2026-12-26 決定)

| 項目 | 決定 |
|---|---|
| 版 | GCC 7.5.0。GCC 7 系の最終版である ([SOURCES.md](SOURCES.md)) |
| 前提のライブラリ | GCC 4.7.4 で固定した GMP 6.3.0・MPFR 3.1.6・MPC 1.0.3 をそのまま使う。ISL は使わない (graphite は無効になるだけである) |
| 対象 | `riscv32-unknown-elf`，`--with-arch=rv32imac --with-abi=ilp32` |
| 言語 | C++98 (`-std=gnu++98`)。GCC 7 自身が 1 段目に使う版である |
| 訳すもの | `all-gcc` の翻訳単位すべて。C++ が 580，C が 239。cc1 だけに絞らず，生成器 (gen*)・駆動・cc1plus・lto1 を含める |

範囲を cc1 に絞っても減るものはほとんど無い。cc1 の側に無く，ほかの単位だけが使うのは次の 3 つである。

- 関数の中の `static` 変数の動的な初期化 (`cp/name-lookup.c` の 1 箇所。cc1plus だけ)
- `std::sort` と `std::set_union` (genrecog)，`std::vector` と `std::find` (gcov)，`std::advance` と `std::distance` (cc1plus)
- `operator|=` の非メンバの定義 (駆動の側の 1 箇所)

### 1.1 処理系の作り

`ncc1` ([stage018-ncc.md](stage018-ncc.md)) の構文木・型・コード生成を引き継いだ新しい世代に C++ を足す。C++ を C に直す前段は作らない。解体子の呼出しと一時オブジェクトの寿命を構文木の上で扱え，診断の行番号も保てるためである。`ncc1` に無い浮動小数点のコード生成もこの世代で足す。`stage018/ncc1.c` は凍結したまま変えない。

## 2. 受ける C++ の範囲

括弧の中は，その形が書かれた違う場所の数である。全部の表は [gcc7-features.txt](../tests/stage017/expected/gcc7-features.txt)。

| 群 | 受ける形 |
|---|---|
| クラス | メンバ関数 (2,992)，`static` メンバ関数 (635)，構築子 (641)・解体子 (100)・複写構築子 (9) と，コンパイラが作る構築子・解体子・代入，メンバと基底の初期化子，入れ子のクラス (161)，関数の中のクラス (22)，`friend` (46)，アクセス指定子，`static` データメンバ，クラスの中で初期化する `static const` (40)，`explicit` |
| 継承 | `public` の単一継承と多重継承 (多重は 7 箇所。すべて `hash-traits.h`)，仮想関数 (553)，純粋仮想関数 (18)，派生と基底の間のポインタ・参照の変換 |
| 参照 | 左辺値参照の仮引数 (1,852)・戻り値 (102)・変数 (97)・メンバ (6)，一時オブジェクトの `const` 参照への束縛と寿命の延長 |
| 多重定義 | 関数 (1,246) とメンバ関数 (183)，既定の実引数 (719)，利用者定義の変換 (変換関数 9，変換する構築子の使用 1,363) を含む解決，引数依存の名前探索 |
| 演算子 | メンバと非メンバの演算子関数。`()`・`[]`・`->`・`++`・`--`・比較・算術・シフト・ビット演算・複合代入・`=`，クラスごとの `operator new` / `delete`，追加の引数を取る `operator new` |
| テンプレート | クラス (64)，関数 (396)，メンバ関数 (102)，部分特殊化 (17)，明示的特殊化 (クラス 18，関数 123)，明示的具体化 (15)，型でない仮引数 (28)，テンプレートの仮引数 (1)，既定の実引数 (12)，`typename` と依存名，2 段階の名前探索 |
| 置換えの失敗 | 関数テンプレートの型の置換えが失敗した候補を，誤りにせず除く (SFINAE)。`wide-int.h` の比較の演算子が，対象外の型を候補から外すために使う |
| 名前空間 | 名前つき (36)・無名 (260)，`using namespace` (4)，`extern "C"` (32) |
| 式 | `new` / `delete` とその配列形・配置形，`static_cast`・`const_cast`・`reinterpret_cast`，関数形式のキャスト，一時オブジェクト，左辺値になる条件式・カンマ式，擬似解体子の呼出し，`bool` |
| 文 | 条件の中の宣言 (1,346)，`for` の中の宣言 (1,685)，文の途中の宣言 |
| 初期化と後始末 | 有効範囲を出る時の解体子の呼出し (`return`・`break`・`goto` を含む。解体子を持つ局所変数は 807)，大域変数の動的な初期化と終了時の解体 (64)，局所の `static` の動的な初期化 |
| GNU 拡張 | 文の式 (14)，`__builtin_expect`・`__builtin_constant_p`・`__builtin_memcpy`・`__builtin_alloca`・`__builtin_clz` / `ctz` / `ffs` / `popcount` とその `l` / `ll`，`__attribute__`，`__FUNCTION__` |
| 浮動小数点 | `double` の演算と定数 (330) |

**次は範囲に入れない。** 580 単位で 1 度も使われていない。出会えば診断して止まる。

- 例外 (`throw` 式・`try`・`catch`) と実行時型情報 (`dynamic_cast`・`typeid`)。GCC は `-fno-exceptions -fno-rtti` で組む
- 仮想基底，`public` でない継承，メンバへのポインタ，`mutable`，`using` 宣言
- C++11 以降の機能
- 可変長配列，ラベルの番地と計算した `goto`，`case` の範囲，指示付き初期化子，複合リテラル，inline asm

## 3. ABI と結合

| 項目 | 決定 |
|---|---|
| 呼出し規約と配置 | psABI の ilp32。C の単位 (239) と呼び合うため，C の処理系と同じものにする |
| 名前の符号化 | Itanium C++ ABI の規則。host の g++ が出す記号と名前で突き合わせられ，既存の道具で読める |
| 仮想関数表 | Itanium C++ ABI の配置。型情報の欄は 0 にする |
| 重なる定義 | テンプレートの具体化・クラスの中で定義した関数・仮想関数表は，単位ごとに COMDAT group に置き，リンカが 1 つだけ残す |
| 大域の初期化 | `.init_array` に置き，終了時の解体は `__cxa_atexit` に登録する |

COMDAT を要るとした理由は大きさである。cc1 を host (x86-64，-O0) で組むと，重なりうる関数は 60,499 個・4.76 MB あり，違うものは 18,635 個・1.69 MB である。重ねて残すと，ほかの関数 (3.77 MB) と合わせたコードが約 1.6 倍になる。`nld1` は weak の記号を扱うが COMDAT group は扱わないので，足す必要がある。

## 4. 実行時と header

**`libstdc++` と `libsupc++` は移さず，要るものだけを自分で書く。** 測った範囲が次に収まるためである。

実行時の関数:

| 記号 | 備考 |
|---|---|
| `operator new`・`new[]`・`delete`・`delete[]`，`new (std::nothrow)`，`std::nothrow` | 例外が無いので，`nothrow` でない `new` は記憶域が尽きたら診断を出して終了する |
| `__cxa_atexit`・`__cxa_pure_virtual` | |
| `__cxa_guard_acquire`・`__cxa_guard_release` | cc1plus だけ。thread は無いので旗だけでよい |

`_Unwind_Backtrace` と `_Unwind_GetIPInfo` も表に出るが，C で書かれた libbacktrace が host の `unwind.h` を見て使うものである。持たない。

C++ の header として `<new>`・`<utility>`・`<algorithm>`・`<string>`・`<list>`・`<map>`・`<set>`・`<vector>` と，`<cstring>`・`<cstdlib>` を書く。中身は GCC が名指しする次のものに限る。

| 名前 | 使うファイル |
|---|---|
| `std::swap`・`std::pair`・`std::make_pair` | 全体 |
| `std::map`・`std::set` | `auto-profile.c` |
| `std::list` | `ipa-icf.h`・`cp/logic.cc` |
| `std::vector`・`std::find` | `gcov.c` |
| `std::string` | `ipa-chkp.c` |
| `std::stable_sort`・`std::sort`・`std::reverse`・`std::set_union` | `bb-reorder.c`・`genrecog.c`・`final.c` |
| `std::advance`・`std::distance` | `cp/logic.cc` |

`graphite-isl-ast-to-gimple.c` も `std::map` を使うが，ISL を使わないので訳されない部分にある。

## 5. 要る容量

| 項目 | 最大 | 単位 |
|---|---:|---|
| 前処理した後の大きさ | 3.8 MB | `gimple-match` |
| 具体化したクラス | 450 | `auto-profile` |
| 具体化した関数 | 3,662 | `auto-profile` |

全 580 単位で，前処理した後の大きさは計 695 MB である。host の libstdc++ と glibc の header を含むので，自分の header では小さくなる。

## 6. 未決事項

1. **C++ の処理系を書く言語。** `ncc1` と同じ C89 と，自分自身を訳せる C++ の部分集合のどちらにするか。前者なら既存の処理系でそのまま組める
2. **ILP32 での数え直し。** 測定は x86-64 の host で行った。`HOST_WIDE_INT` は host で `long`，RV32 で `long long` になり，多重定義と特殊化の選ばれ方が変わりうる。自分の header と libc で configure し直した後に，同じ道具で数え直す
3. **libc の不足。** 外部の記号の一覧は [gcc7-libc.txt](../tests/stage017/expected/gcc7-libc.txt) にあるが，host の configure の答に依る。stone の libc で configure した時に残るものを，GCC 4.7.4 と同じ方法 ([stage017-gcc.md](stage017-gcc.md) 8.15) で決める
4. **着手の順序。** cc1 に要る単位から始めるか，先に走らせる必要がある生成器 (56 単位) から始めるか
