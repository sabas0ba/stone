# Stage 19: Linux カーネルのビルド (roadmap L2)

## 0. 本書の対象

[roadmap.md](roadmap.md) の L2 (Linux カーネルをコンパイルできること) を進めるための方針と測定結果を記録する。Linux のソースは GCC と同じく stone の処理系を測る入力として使い，stone の標準処理系や実行環境には採用しない ([artifacts.md](artifacts.md) 3 章)。

C99 と GNU 拡張 (roadmap の Stage 18) は，Linux のソースを入力として測りながら実装する。本書はその測定の経緯も持つ。

## 1. 完了条件

1. RV32 の Linux カーネルを，**stone の OS の上で**，stone 製のツールだけで組む。カーネル内のコードはすべて stone の cc が訳す
2. 組んだカーネルを QEMU virt (rv32) で起動し，最小の initramfs の上の init (stone の cc で組んだ静的 ELF) が syscall を確かめて電源を切る

## 2. 決めたこと (2026-10-09)

| 項目 | 決定 |
|---|---|
| 対象 | Linux 5.4.302 (5.4 系の最終版)。`-std=gnu89` のままで，`_Generic` を使う前の版である。`arch/riscv/configs/rv32_defconfig` を持つ |
| 取得 | GitHub の stable ミラー (gregkh/linux) から commit で固定する。kernel.org はこの作業環境から到達できない ([SOURCES.md](SOURCES.md)) |
| 実行の場所 | ビルドはすべて stone の OS (QEMU) の中で行う。ホストは sfs4 のイメージを詰めることと，結果を取り出すことだけをする |
| stone 製の意味 | (a) 我々が書いたツール，または (b) Linux 自身が持つ補助プログラム (fixdep・gen_init_cpio など) を stone の cc で組んだもの。Linux 以外の外部ツール (GNU make・flex・bison・bc) は使わず，(a) で置き換える |
| 開発中の測定 | 壁を早く見つけるため，ホストから単位ごとに我々の pp / cc を並列に呼んでよい (GCC の `tools/gcc17.sh` と同じ方式)。これは完了条件に数えない |
| SBI | 我々の M モードのコードで最小の SBI を書く (OpenSBI を使わない) |

## 3. 要るもの

`Documentation/process/changes.rst` (5.4.302) の最低要件は GNU C 4.6・GNU make 3.81・binutils 2.21・flex 2.5.35・bison 2.0・bc 1.06.95 である。kconfig は `scripts/kconfig/lexer.l` と `parser.y` だけを持ち，生成済みの構文解析器は同梱されていない。

| 区分 | Linux が要るもの | stone の現状 | 方針 |
|---|---|---|---|
| 呼出し規約 | RISC-V psABI (ilp32)。`.S` と C が互いを呼ぶ | 独自の規約 (呼ばれた側が語を数える) | cc に psABI の生成を入れる |
| 番地の求め方 | `-mcmodel=medany` (MMU を有効にする前は PC 相対) | 遠距離呼出しは `lui` の絶対番地 | `auipc` を使う形を入れる |
| C の拡張 | inline asm・`__attribute__`・文式・`typeof`・`__builtin_*`・C99 の初期化子など | C89 (+ 遠距離呼出しの `#pragma`) | Stage 18 として実装する。PR #93 の branch に 5 つ (文の後の宣言・指定付き初期化子・文式・`typeof`・`case a ... b`) の実装がある |
| 命令 | `rv32ima` + Zicsr / Zifencei | RV32IM を生成 | A 拡張と CSR は inline asm とアセンブラで扱う |
| アセンブラ | GNU as の書式 (`.macro`・`.pushsection`・`%pcrel_hi`・`1f` など) | 無い | 新しく書く |
| リンカ | linker script (`vmlinux.lds`) を読み，標準の ELF を出す | ld18 は stone の実行形式を出す | 新しく書くか広げる |
| ar / objcopy / nm | thin archive (`ar cDPrST`)・`-O binary` | ar17 | 広げる |
| make | GNU make 3.81 の Kbuild が使う機能 | mk20 (関数・目標特有の変数・`-C`) | mk を広げる |
| sh | `scripts/*.sh` (`link-vmlinux.sh` など) | sh5 | 足りない構文を足す |
| kconfig | flex / bison で作る `conf` | 無い | Kconfig を読む道具 `kconf` を書く (4 章) |
| bc | `kernel/time/timeconst.bc` (多倍長整数) | 無い | bc の部分集合を書く |
| 補助プログラム | fixdep・gen_init_cpio (・modpost) | - | Linux のソースから stone の cc で組む |
| ファイル系 | ツリーは展開して約 1.2 GB | sfs4 の窓は 512 MiB | 構成が参照するファイルに絞って詰める。足りなければブロックデバイスを足す |

## 4. kconf (Kconfig を読む道具)

`conf` の代わりに Kconfig を読み，`.config` と Kbuild が読む生成物を出す。flex / bison を使わず，手書きの再帰下降で読む。

測った規模 (5.4.302，`Documentation/` を除く): Kconfig は 1518 ファイル，`config` が 17,993 個ある。前処理の関数は `$(shell,…)`・`$(success,…)`・`$(failure,…)`・`$(if-success,…)`・`$(cc-option,…)`・`$(ld-option,…)`・`$(error-if,…)` を使う。

出すもの:

- `.config`
- `include/config/auto.conf`・`include/config/tristate.conf`
- `include/generated/autoconf.h`
- `include/config/` の下の記号ごとのファイル (fixdep が依存として使う)

### 4.1 照合の方法

上流の `conf` を照合の相手にする。`conf` は字句解析器を flex で作るので，flex 2.6.4 を取得して `tmp/` の中で組む (`tools/kconfref.sh flex`。[SOURCES.md](SOURCES.md))。flex は照合の相手を組むためだけに使い，stone のビルドチェーンにもカーネルにも入らない。

`sh tools/kconfref.sh cmp <kconf> <目標>` が突き合わせる。Kbuild が `conf` を呼ぶ形 (環境変数・作業ディレクトリ・引数) のまま kconf を走らせるため，一度上流の `conf` で目標を作った後，`scripts/kconfig/conf` を kconf で置き換え，生成物を消して同じ目標をもう一度作る。比べるのは `.config`・`include/config/auto.conf`・`auto.conf.cmd`・`tristate.conf`・`include/generated/autoconf.h` と，`include/config/` の下の記号ごとのファイルの一覧である。

### 4.2 上流に合わせた点

値は必要になった時に計算して記号ごとに覚えるので，依存が循環すると計算を始めた記号によって答が変わる。上流と同じ答を出すため次を合わせた。

- 計算を始める順。記号のハッシュ表の順 (表の大きさ 9973，FNV-1 32 bit，鎖の先頭へ足す) と menu の順
- 覚えた値を捨てる時点 (`sym_clear_all_valid` と，`auto.conf` を読み直す時)
- menu の木。自動の副 menu は式の簡約の結果で決まり，`.config` の `# end of ...` の位置を左右するので，式の簡約 (同じ項の除去・比較への書換え) も同じ規則で行う

### 4.3 結果 (stage019/kconf1.c，ホストの gcc で組んだもの)

| 目標 | 結果 |
|---|---|
| `allnoconfig` | 一致 (記号ごとのファイル 166 個を含む) |
| `tinyconfig` (`allnoconfig` + `merge_config.sh` + `olddefconfig`) | 一致 |
| `defconfig`・`rv32_defconfig` | 一致 |
| `alldefconfig`・`allyesconfig`・`allmodconfig` | 一致 |
| `savedefconfig` | 一致 |
| `.config` を書き換えた後の `olddefconfig` | 一致 |
| `syncconfig` (ビルドの途中で Kbuild が呼ぶ) | 一致 (記号ごとのファイル 679 個) |

上流と違う点は次のとおりである。対話の入力 (`oldconfig` など) を持たず，`syncconfig` で値の無い新しい記号が見つかれば止まる (先に `olddefconfig` を回す)。依存の循環の検査を持たない。式の木を解放しない (`allyesconfig` で最大 RSS 44 MB)。

### 4.4 stone の OS の上で走らせるために要るもの

kconf1 は C89 で書いてあり，stone の cc で訳す。libc26 には次が無い。

- `getenv`。Kbuild は `srctree`・`SRCARCH`・`CC` などを環境変数で渡すが，stone の OS はプロセスに環境変数を渡していない (`environ[0] == 0`)
- `$(shell,...)` を実行する手段 (上流は `popen`)
- `rename`

## 5. Kbuild が呼ぶもの (実測)

`sh tools/kbuildlog.sh run <出力> <設定の目標>` が，ホストの make で Kbuild を回し，呼ばれた命令を記録する。本物の RISC-V のツールチェインは使わず，引数を記録して空の出力を作るだけの代役 (GCC 4.6.4 と名乗る) を置く。make の SHELL も記録用の台本に替え，レシピと `$(shell ...)` を残す。生成物の中身は空なので，最後のリンクの後 (`mksysmap`) で止まるが，そこまでの命令はすべて記録に出る。

### 5.1 最初の対象の設定

[stage019/rv32-stone.config](../stage019/rv32-stone.config) を `KCONFIG_ALLCONFIG` に渡して `allnoconfig` で作る。`tiny.config` の中身に，RV32I・1 hart・浮動小数点なし・圧縮命令なし・printk・SBI 経由の console・initramfs・ELF の実行を足したものである。`MODULES` と `KALLSYMS` は無い。code model は `medlow` (`lui` による絶対番地) になる。

### 5.2 規模

| | `rv32_defconfig` (参考) | rv32-stone |
|---|---|---|
| C の単位 (`-c`) | 1461 | 445 |
| `.S` の単位 (試しを含む。rv32-stone の単位は 12。[stage018-ncc.md](stage018-ncc.md) 12.1) | 16 | 15 |
| `-E` (リンカ台本など) | 11 | 11 |
| `-S` (asm-offsets などの定数の見出し) | 14 | 14 |
| `ar` | 362 | 205 |

### 5.3 rv32-stone で呼ばれるもの

| 区分 | 中身 |
|---|---|
| Linux 自身の補助プログラム | fixdep，conf (kconf で置き換える)，mk_elfconfig，modpost，gen_init_cpio，gen_crc32table，dtc |
| 外部の道具 | make，sh，echo，rm，mkdir，printf，cat，sed，head，mv，cmp，ln，grep，expr，wc，getconf (`LFS_CFLAGS`)，bc (`kernel/time/timeconst.bc`)，flex と bison (dtc の字句解析器と構文解析器) |
| ツールチェイン | gcc (`-c`・`-S`・`-E`，`--version` などの問合せ，cc-option の試験)，ld，ar，objcopy，objdump，nm |

sh は Kbuild のすべてのレシピで `trap '...; kill -s HUP $$' HUP` の形を使う (割込みで出力を消す)。`scripts/link-vmlinux.sh` は関数と `local` を使う。

**dtc。** riscv は QEMU が渡す device tree を読むために `OF_FLATTREE` を要し，それが `DTC` を選ぶ。そのため `scripts/dtc` が組まれるが，この設定では `.dts` を 1 つも訳さないので dtc は使われない。dtc の字句解析器と構文解析器は flex / bison で生成するので，stone の中で組むには我々の側に生成の手段が要る。

**dtc は stone の中では組まない (2026-10-13 決定)。** この設定で使われないものを組むために字句解析器と構文解析器の生成器を書くのは釣り合わないからである。scripts の段だけ `CONFIG_DTC` を空にして渡し，`scripts/dtc` を飛ばす。これは上流の Kbuild からの逸脱である。`.dts` を訳す設定が要るようになった時点で，dtc の字句解析器と構文解析器を手で書くか，lex / yacc に当たる生成器を書くかを決め直す。

## 6. 我々の cc に要る拡張 (実測)

`sh tools/linux19.sh pre <kbout>` が，rv32-stone の C の単位 374 個を前処理する。前処理はホストの cpp に任せ，ホストの定義を `-undef -nostdinc` で消して，処理系が前もって定義するもの ([stage019/predef-rv32-gcc46.h](../stage019/predef-rv32-gcc46.h)。GCC 4.6.4 / riscv32 / -Os に合わせる) と処理系の `stdarg.h` ([stage019/include](../stage019/include)) を与える。我々の pp はまだ `-I` の探索順を持たないので，ここでは cc に要るものだけを測る。

374 単位すべてが前処理できた。`arch/riscv/mm/init.o` だけは Makefile が `-mcmodel=medany` を指定し，`__riscv_cmodel_medany` が無ければ `#error` で止まる (MMU を有効にする前に走る `setup_vm()` は PC 相対で番地を求める必要がある)。**我々の cc は，少なくともこの単位について `auipc` による PC 相対の番地を生成する必要がある。**

### 6.1 拡張の使われ方

`sh tools/linux19.sh scan <kbout>` が，字面で数えた目安を出す。共通の header (`linux/kernel.h` など) が使うので，ほぼすべての単位にほぼすべての形が現れる。**1 つでも欠ければどの単位も通らない**ので，単位ごとの優先順位は意味を持たない。

| 形 | 単位 (374 中) |
|---|---|
| `__attribute__`・`__extension__`・`inline`・`long long` | 372 |
| inline asm | 369 |
| 文式 `({ ... })` | 368 |
| `__builtin_constant_p` | 365 |
| `__builtin_va_*` | 363 |
| `case a ... b` | 363 |
| `__alignof__` | 362 |
| `typeof` | 350 |
| `__builtin_expect` | 346 |
| 指定付き初期化子 `.x =` | 341 |
| `__builtin_choose_expr` / `__builtin_types_compatible_p`・`__label__` | 334 |
| `__builtin_offsetof`・`__builtin_unreachable` | 327 |
| 長さ 0 の配列 | 323 |
| `_Static_assert` | 228 |
| asm goto・計算した goto | 0 |

### 6.2 中身

- **組込み関数**: `__builtin_constant_p`・`expect`・`types_compatible_p`・`choose_expr`・`offsetof`・`unreachable`・`memcpy`・`object_size`・`va_list` / `va_start` / `va_arg` / `va_end` / `va_copy`・`return_address`・`prefetch`・`extract_return_addr`・`clzll`
- **属性**: `no_instrument_function`・`unused`・`gnu_inline`・`always_inline`・`error`・`format`・`cold`・`aligned`・`section`・`designated_init`・`const`・`malloc`・`noreturn`・`pure`・`assume_aligned`・`nonnull`・`packed`・`noinline`・`externally_visible`・`alias`・`used`・`weak`・`mode` (`__attribute__((` の直後の名前だけを数えた)
- **inline asm の制約**: `r`・`=r`・`=&r`・`+r`・`rJ`・`rK`・`i`・`m`・`=m`・`+A` (不可分操作の番地)・`+rm`。asm 文は字面で 82,735 個ある
- **レジスタを指定した変数**: `register uintptr_t a0 asm ("a0")` (SBI の呼出しで a0〜a7)，`gp`，`sp`

## 7. 段取り (2026-10-22，案)

Stage 18 で，ホストから駆動した Kbuild が我々の道具 (ncc1・nas1・nld1・nar1・nobj1) だけで rv32-stone の `vmlinux` を組み，我々の SBI の上で initramfs の init まで起動した ([stage018-ncc.md](stage018-ncc.md) 16・17 章)。残るのは 1 章の完了条件 1，すなわち**全体を stone の OS の中で回すこと**である。ホストに残っている役目は次のとおり。

| 役目 | 今 (Stage 18) | stone の中で要るもの |
|---|---|---|
| 前処理 | ホストの cpp | pp の新しい世代 (`-I`・`-isystem`・`-include`・`-D`・`-U`・`-Wp,-MMD`) |
| make | GNU make | mk の新しい世代 (Kbuild が使う GNU make の部分集合) |
| sh と小道具 | bash・coreutils | sh の新しい世代と，echo・rm・mkdir・printf・cat・sed・head・mv・ln・grep・expr・wc・getconf・bc |
| 設定 | 上流の conf (flex / bison) | kconf1 (4 章) を stone の cc で組む |
| Linux の補助プログラム | ホストの cc | fixdep・mk_elfconfig・modpost・gen_init_cpio・gen_crc32table を stone の cc (cc15at と libc。12 章) で組む。dtc は組まない (5.3) |
| 駆動 | kb18cc.sh (ホストの sh) | gcc の命令行を受けるドライバ `ncc` (stage018-ncc.md 3 章) |

### 7.1 測ったこと

- **ncc1 の速さ** (stage018-ncc.md 11 章の 3): cc15as で組んだ ncc1 は，stone の OS の上で 1.48 MB の `.i` (2 単位) を起動の分を除いて約 14 秒で訳した (ホスト版と同じ `.s`)。374 単位 388 MB で 1 時間ほどになる。**ncc1 の自己ホストは要らない**
- **木の大きさ**: Kbuild の依存の記録 (`.*.cmd`) が引くソースと header は 1,556 ファイル 17 MB，Makefile・Kbuild・Kconfig は木全体で 7.6 MB である。木全体 (1.2 GB) を詰める必要はない
- **sh が走らせる命令** (kblog の shell.log，レシピと `$(shell ...)`): `trap` 33,627・`kill` 16,775 (どのレシピも `trap ...HUP` の形)・`set` 3,433・`echo` 809・`rm` 641・`mkdir` 290・`printf` 222・`make` 214・`cat` 155・`sed` 11・`sh` 10・`head` 9・`mv` 7・`getconf` 6・`ln`・`grep`・`expr`・`wc`・`bc` は数回

### 7.2 進め方 (2026-10-22 決定)

**最初から stone の OS の上で回す。** 我々の道具をホストの cc で組んで測る段は設けない。stone の libc 固有の関数の代わりを書く手間がかからない代わりに，1 回の試行は遅くなる。試行を速くするため，Kbuild を最初から全体で回すのではなく，道具ごとに Kbuild が使う形を取り出した小さな入力で確かめてから合わせる。

| 部 | 内容 | 終わりの判定 |
|---|---|---|
| S1 | pp の新しい世代 (`-I`・`-isystem`・`-include`・`-D`・`-U`・`-Wp,-MMD`) | stone の上で，374 の C の単位・`.S`・リンカ台本・asm-offsets の `.i` がホストの cpp と同じになる。依存の記録を fixdep が読める |
| S2 | ドライバ ncc (C で書く。stage018-ncc.md 3 章) | stone の上で，Kbuild が出す gcc の命令行のまま単位を組める |
| S3 | mk の新しい世代 | stone の上で Kbuild の Makefile を読んで，回すべき命令を回す |
| S4 | sh の新しい世代と小道具，bc | Kbuild のレシピと scripts/*.sh が走る |
| S5 | kconf1・Linux の補助プログラムを stone の cc で組む。OS と libc に `popen`・`rename` など足りないもの (環境変数は S3 へ移した。10.2) | 設定の目標と `vmlinux` の目標が stone の中で通る |
| S6 | 全体を stone の OS の中で回す | 1 章の完了条件 1・2 |

mk・sh・sed などの道具は，これまでの世代と同じく，今の世代 (mk20・sh5・sed3 など) を全文複製した新しい世代に足していく (2026-10-22 決定)。

### 7.3 Stage 18 からの引継ぎ

stage018-ncc.md 4.3 の変更 (除去されずに残った `error` 属性の関数の呼出しを `ebreak` にし警告を出す。rv32-stone では 2 箇所) は承認された (2026-10-22)。

## 8. S1: 前処理器 npp1 (2026-10-22)

`stage019/npp1.c`。C89 で書き，stage018 の道具と同じく cc15as と libc26 で組む (`tools/build/stage019.sh`)。pp21 (stage017) は sc の方言で書かれ，バンドルを入力に取り `-I` しか持たないので，広げずに新しく書いた。

### 8.1 受けるもの

GCC の cc1 の前処理の部分集合で，Linux 5.4 の rv32-stone が使うもの。

- 選択肢: `-I`・`-isystem`・`-iquote`・`-include`・`-D`・`-U`・`-P`・`-x c|assembler-with-cpp`・`-MD <file>`・`-MMD <file>`・`-MF`・`-MT`・`-o`。`-nostdinc`・`-undef`・`-E` は読み捨てる (前もって定義するものは持たず，ドライバが `-include stage019/predef-rv32-gcc46.h` で与える)。知らない選択肢は誤り。入力 `-` は標準入力
- 展開: 字句の列と hide set による展開 (Prosser の方式)。`#`・`##`・配置用の字句，GNU の `args...` と `, ## __VA_ARGS__`，`__LINE__`・`__FILE__`・`__COUNTER__`，`_Pragma` (被演算子もマクロを展開する。Linux の `__diag` が使う)
- 指令: `#if`・`#elif` (64 bit の符号付き・符号無しの算術)・`#ifdef`・`#ifndef`・`#else`・`#endif`・`#define`・`#undef`・`#include`・`#include_next`・`#error`・`#warning`・`#pragma` (`once` を含む)・`#line`・`#ident`。include guard を見分けて 2 度目を開かない
- assembler-with-cpp: 行の頭の `#` で始まる知らない行 (注釈) を残す。閉じない `'` を通す。1 つの字句にならない `##` は誤りにせず 2 つの字句のまま並べる

### 8.2 GCC と合わせたこと

出力の空白と依存の記録は，意味を持たない所も GCC 13 (ホストの cpp) と同じにした。Kbuild はどちらも読む (`gcc-version.sh` は出力の最後の行を読み，fixdep は依存の記録を読む)。

- `-P` では空行を出さない
- 字句の間の空白は，元に空白があった所と，展開の境 (置換の前後・実引数の前後・空に展開した後) で 2 つの字句がつながって読める所 (`cpp_avoid_paste` の表) にだけ置く。ファイルやマクロの本体で隣り合っていた字句はそのまま並べる (`.data..percpu` を壊さない)
- 依存の記録: 頭の `./` を除く。`-include` は読む順に記録する。同じファイルを `(書かれた名前, 見つけた探索の階層)` が違う形で 2 度読めば 2 度記録する (`-include` の絶対経路と `#include <...>`，`<linux/taskstats.h>` と `<uapi/linux/taskstats.h>`)。libcpp がファイルをその組で覚えるからである
- `-include` は作業の場所から先に探す
- `__LINE__` は字句の行を返す。マクロの本体から来た字句はマクロの名前の行，実引数の中の字句は自身の行になる (複数行にわたる呼出しで閉じ括弧の行にならない)
- `, ## __VA_ARGS__` は可変長の実引数が書かれていない時 (`F(a)`) だけ読点を消し，書かれて空の時 (`F(a,)`) は残す
- `#line` は展開してから読み，次の行の番号と `__FILE__` の名前を替える
- `#if` の `&&`・`||`・`?:` で結果に効かない被演算子は 0 で割っても誤りにしない

### 8.1.1 記憶域

libc26 の `malloc` は K&R の方式で，`free` がアドレス順のフリーリストを線形に辿る。npp1 は展開の度に小さな塊を確保・解放するので，そのままでは断片が増えて stone の上で処理が二乗になる (ホストの libc では表れない)。npp1 は塊を 2 の冪の級に切り上げ，解放した塊を級ごとの列に持って次の確保に使い，libc へは返さない (`xmalloc`・`xrealloc`・`xfree`)。

### 8.3 確かめたこと

| 何を | どう | 結果 |
|---|---|---|
| C の単位 374 | `tools/linux19.sh npp`: npp1 の `.i` を ncc1 に通した `.s` を，ホストの cpp の `.i` から作った `.s` と比べ，`.i` も空白を除いてホストの cpp と比べる | 374 すべて一致 |
| `.S` の単位 12 | `tools/linux19.sh npp <kbout> asm`: nas1 で組み立てた `.o` と，行の中の空白を詰めた `.s` を比べる | 9 一致，1 は `.incbin` の材料が記録の木に無いので `.s` だけ比べて一致，2 は標準入力の単位 (前処理しない) |
| リンカ台本 2・asm-offsets | `tools/linux19.sh npp-x` | すべて一致 |
| Kbuild 全体 | `tools/kb18.sh run` を KB18_NPP 付きと無しで回し，`tools/kb18.sh cmp` で比べる | 1,260 個 (`.o`・`.a`・`.so`・`vmlinux`・`Image`・`.config`・依存の記録 `.cmd` 637) がすべて一致。起動 (tools/boot18.sh) も通る |
| stone の上 | `tools/npp19.sh stone`: stone の npp1 に Kbuild と同じ命令行を走らせ，ホストの npp1 と `.i`・`.d` をバイト単位で比べる | `mm/highmem.o`・`kernel/exit.o`・`arch/riscv/kernel/head.o`・`vmlinux.lds`・`asm-offsets.s` がすべて一致 (tests/stage019)。1 単位は起動と詰める時間を含めて約 2.5 分 |

比べる相手のホストの cpp には `-U__has_attribute` を渡す (`linux19.sh` の `PP=ref`)。GCC 13 の cpp は `__has_attribute` を組み込みで持ち，GCC 4.6 は持たない。Linux は無い時に `__GCC4_has_attribute_*` の表を引くので，そのままでは `__designated_init__` などの属性が GCC 4.6 と違う形で付く。

### 8.4 S1 で直した Stage 18 の道具

- `tools/kb18cc.sh`: 依存を求められていない時にも `-MT` を付けていた。gcc は `-MD` / `-MMD` の無い `-MT` を誤りとするので，Kconfig と Kbuild の試し (`cc-option` など，`-o` を伴うもの) がすべて落ちていた。Stage 18 の rv32-stone はそのため `-march=rv32ima` など少ない選択肢で組まれていた。直した後は試しが通り，`CONFIG_CC_HAS_ASM_INLINE` などが入る。この設定でも起動は通る
- `tools/kb18cc.sh`: 中間の `.i`・`.s` を出力の隣に置いていたので，`-o /dev/null` の試しを並べて走らせると取り合った。一時ファイルに移した
- `tools/kb18.sh`: `KBUILD_BUILD_TIMESTAMP`・`KBUILD_BUILD_USER`・`KBUILD_BUILD_HOST` を固定し，同じ入力から同じ `vmlinux` を作る

## 9. S2: ドライバ ncc と kernel30 (2026-10-26)

### 9.1 ncc

`stage019/ncc.c`。Kbuild が CROSS_COMPILE の gcc として呼ぶドライバで，Stage 18 の `tools/kb18cc.sh` (ホストの sh で書いた同じ役目のもの) を C で書き直したものである。命令行を読み，npp1・ncc1・nas1・nld1 を別のプログラムとして順に起動する (2026-10-26 決定。道具を 1 つに結合すると起動は速いが，npp1 と ncc1 を結合できる形に直す手間がかかる)。

| 形 | 動き |
|---|---|
| `-E` | npp1 だけ。`-o` が無ければ標準出力へ |
| `-S` / `-c` の `.c` | npp1 → ncc1 (→ nas1) |
| `-c` の `.S` | npp1 (assembler-with-cpp) → nas1 |
| `-c -x assembler` | nas1 (前処理しない) |
| それ以外 | nld1 で結合する (`-Wl,` を分け，`-shared`・`-s`・`-r`・`-T` を渡す)。入力が `-` なら読み捨てて通す (Kconfig の試し) |
| `--version`・`-dumpversion`・`-print-file-name=…`・`-v` | GCC 4.6.4 として答える (kb18cc.sh と同じ文字列) |

- 前処理の選択肢: `-Wp,-MMD,<f>` は `-MMD <f>` にする。依存を求められた時だけ `-MT <出力>` を足す (`-o` が無ければ GCC と同じく入力の名前から `.o` を作る)。処理系の前定義は `-include` で必ず渡す。`-mcmodel=medany` は npp1 (`__riscv_cmodel_*`) と ncc1 に伝える。知らない `-W*`・`-f*`・`-m*` などは読み捨てる
- 置き場: 道具・前定義・処理系の include の階層は，環境変数 `NCC_BIN`・`NCC_PREDEF`・`NCC_INCLUDE`，無ければ `/lib/ncc` の下を使う。S2 の時点の stone の OS は環境変数を渡さなかった (libc26 の `getenv` は常に 0) ので，stone では `/lib/ncc` に置く。S3 で ncc は libc27 とリンクし，stone でも環境変数で置き場を変えられる (10.5)
- 中間ファイル: 出力の名前に `.ncc.i` / `.ncc.s` を足した所に置き，終わりに消す。出力が `/dev/` の下 (Kconfig の試しの `-o /dev/null`) か無い時は，作業の場所に `ncc-tmp-<番号>` で置く。ホストでは番号はプロセスの番号で，並べて走る試しでも取り合わない。stone の走行は逐次で `getpid` は常に 1 を返すが，取り合う相手が居ない
- 子の起動: stone では libc の `spawn` (S2 は libc26，S3 から libc27)，ホスト (`-DNCC_HOST`) では `fork`・`execv`・`waitpid`。同じソースを両方で組む

### 9.2 kernel30

`stage019/kernel30.c`。kernel29 の全文複製に spawn の引数の上限の拡大だけを入れた。Kbuild の gcc の命令行は最大 87 語・2.2 KB ある (rv32-stone の全命令の `.cmd` から数えた) が，kernel29 は 64 語・4096 バイトまでしか写さず，65 語目で E2BIG を返す。

| | kernel29 | kernel30 |
|---|---|---|
| 引数の数 (`NARGV`) | 64 | 1024 |
| 引数の文字列の全長 (`NARGS`) | 4096 バイト | 32768 バイト |

引数はユーザスタックの上端の下に写すので，フレームスタック 16 MiB のうち約 36 KiB を占める。syscall と配置は変えていない。7.2 では OS の変更を S5 に置いたが，S2 の終わりの判定 (stone の上で Kbuild の gcc の命令行のまま組める) に要るので S2 で入れた。`tools/os18.sh` は `OS18_KERNEL` でカーネルを選べる (既定は kernel29 のまま)。

### 9.3 確かめたこと

| 何を | どう | 結果 |
|---|---|---|
| Kbuild 全体 | `tools/kb18.sh run` を `KB18_NCC` (ホスト版の ncc) で回し，ホストの cpp で回した基準と `tools/kb18.sh cmp` で比べる | 1,260 個 (`Image` と依存の記録 `.cmd` を含む) がすべて一致。中間ファイルは残らない |
| stone の上 | `tools/ncc19.sh stone`: Kbuild の記録の gcc の命令行を，頭の gcc を `/lib/ncc/ncc` に替えただけでそのまま kernel30 の上で走らせ，ホスト版の ncc と出力・依存の記録をバイト単位で比べる | `mm/highmem.o` (`-c` の `.c`)・`arch/riscv/kernel/head.o` (`.S`)・`asm-offsets.s` (`-S`)・`vdso.so.dbg` (`-shared -s` の結合) がすべて一致。4 つで約 4 分 |
| 引数の上限 | 101 語の引数で ncc を起動する (tests/stage019) | kernel30 は通り，kernel29 は通らない |

`-Wl,-T,<台本>` のように `-Wl,` の中に書かれた名前も，stone の根へ写すファイルとして拾う必要があった (ncc19.sh)。

## 10. S3: mk の新しい世代 mk21 と環境変数 (2026-10-28〜12-01)

### 10.1 測ったこと

rv32-stone の Kbuild が読む Makefile は 231 個・384 KB・11,007 行 (トップの Makefile，scripts/Kbuild.include・Makefile.*，arch/riscv/Makefile，降りる階層の Makefile と Kbuild)。サブ make は 212 回起動される。2 度目からは各階層の `.<名前>.cmd` (計 16 MB) も -include で読む。

| 種類 | 使われ方 (出現の数) |
|---|---|
| 関数 | call 244・if 124・filter 52・patsubst 51・addprefix 50・shell 48・wildcard 43・filter-out 40・sort 38・subst 37・foreach 33・strip 20・notdir 19・dir 17・findstring 16・firstword 10・basename 10・error 8・origin 7・eval 7・abspath 6・warning 5・realpath 5・addsuffix 4・words 3・lastword 3 |
| 指令 | ifeq 110・ifdef 97・ifneq 65・export 59・else 49・include 42・define 10・ifndef 9・-include 9・unexport 3 |
| 特別な目標 | .PHONY・.DELETE_ON_ERROR・.SECONDARY・.SECONDEXPANSION |
| 自動変数 | `$@` 235・`$<` 68・`$*` 15・`$(@D)` 14・`$^` 7・`$(@F)` 7・`$?` 2 |
| 規則の形 | 静的型規則 12・順序だけの依存 (`|`) 1・置換参照 (`$(m:.o=-y)`) 9 |
| make の変数 | MAKECMDGOALS 26・MAKEFLAGS 14・CURDIR 4・MAKEFILE_LIST 3・MAKE_VERSION 2 |

mk20 (1,743 行) は固定の大きさの表 (規則 256・変数 512・展開 16 KiB) で，`define`・`eval`・`export`・静的型規則・複数の目標・二次展開・読み込んだ Makefile の作り直しを持たない。

### 10.2 決めたこと (2026-10-28)

- mk21 は mk20 を全文複製したうえで作り直す。表は動的に確保し，規則の扱い (複数の目標・静的型規則・順序だけの依存・目標特有と型特有の変数・`.SECONDEXPANSION`) を作り直す。GNU make のソースは参照せず，GNU make の文書が定める振舞いを実装する
- 環境変数は S3 で OS に入れる (kernel31・libc27)。mk21 は `export` した変数と `MAKEFLAGS` を環境として子へ渡す。7.2 では S5 に置いていた
- 確かめは ncc と同じく，mk21 をホスト向けにも組み (`MK_HOST`)，ホストの sh で命令を走らせて Kbuild 全体を GNU make と比べる。stone の上では，S4 の sh を待たずに確かめられる範囲 (小さな記述と sh2 で走る命令) で確かめる

### 10.3 mk21 が持つもの

- 読み: 行の継続，注釈，`=`・`:=`・`::=`・`+=`・`?=`，`override`・`export`・`unexport`，`define`/`endef`，`ifeq`/`ifneq`/`ifdef`/`ifndef`/`else` (`else ifeq` の形を含む)，`include`/`-include`/`sinclude`
- 展開: `$(v)`・`${v}`・`$v`，名前の展開，置換参照，関数 (10.1 の全部と `info`・`word`・`wordlist`・`suffix`・`and`・`value`・`flavor`)。`eval` は展開した文字列を記述として読む
- 規則: 複数の目標，型規則 (複数の目標の型規則は 1 回で全部を作る)，静的型規則，順序だけの依存，`::`，目標特有と型特有の変数，`.PHONY`・`.DELETE_ON_ERROR`・`.SECONDARY`・`.SECONDEXPANSION`
- 実行: 命令は行ごとに展開し，行ごとに `$(SHELL) -c` で走らせる (stone では /bin/sh に置いた sh6。11.3 節。S3 の間は sh2 に一時ファイルで渡していた)。`@`・`-`・`+` の頭。`$(MAKE)` を含む行は `-n` でも走らせる。古さは時刻で判定する
- 再帰: `$(MAKE)` は自身。命令行の変数の代入と選択肢は `MAKEFLAGS` で子へ渡す。`MAKELEVEL`・`CURDIR`・`MAKECMDGOALS`・`MAKEFILE_LIST`。`MAKE_VERSION` は比べる相手の GNU make と同じ 4.4.1 と答える
- 読み込んだ Makefile に規則があれば作り直し，作り直したら最初から読み直す (Kbuild の `include/config/auto.conf`)
- 選択肢: `-f`・`-C`・`-n`・`-s`・`-k`・`-r`・`-R`・`-B`・`-j` (受けて逐次に走らせる)・`--no-print-directory`・`V=` などの変数

### 10.4 確かめたこと (mk21，2026-10-31)

| 何を | どう | 結果 |
|---|---|---|
| Kbuild の初回 | `tools/kb18.sh run` を `KB18_MAKE` (ホスト版の mk21) と `KB18_NCC` で回し，GNU make で回した基準と `tools/kb18.sh cmp` で比べる | 設定から `vmlinux`・`Image` まで通り，1,260 個がすべて一致 |
| Kbuild の 2 度目 | 同じ objtree でもう 1 度回し，走った命令の列を GNU make のものと比べる | 行ごとに一致 (どちらも 2 つの命令だけを走らせる) |
| 小さな記述 | tests/stage019/mk の 4 つ (変数と関数，規則の形，古さ，`-n` での記述の作り直し) を GNU make で走らせた出力を期待とし，stone の上の mk21 (cc15as で組んだもの) の出力と比べる | すべて一致 |

Kbuild で見つかり直したこと (どれも GNU make 4.4.1 で振舞いを確かめてから合わせた):

- `MAKEFLAGS`: 記述が `MAKEFLAGS += --include-dir=...` で後ろに足した選択肢は ` -- ` の後でも選択肢として読む。`-I` は長い選択肢の前に，命令行の変数は逆順に並べる。`MAKEOVERRIDES` を立てる
- `define` の本体の `\` と改行は空白 1 つにまとめる (命令として使う時も同じ)。ファイルの終わりの `\` は除く
- 命令を持つ規則の依存を先頭に置く (`$<` はその最初の依存)
- 名前の頭の `./` は，目標と依存の名前，型規則の目標と依存の型のどちらからも除く
- 環境から来た変数は，記述が書き換えても子へ輸出する。`$(shell)` の環境を組む時に，展開の途中の変数へ戻る輸出の変数はその環境から外す
- `patsubst` の 2 つ目以降の引数の空白はそのまま使う
- `$(MAKE)` は `-C` で移る前の場所で解く。`/` を含まない `SHELL` は PATH から探す

レビューで見つかり直したこと (同じく GNU make 4.4.1 で確かめた。tests/stage019/mk の rules.mk と dryrun.mk に加えた):

- 重なった通常の依存は残す。`$+` は重なりごと並べ，`$^` と `$?` は重なりを除く。`$|` は重なりと通常の依存にもある名前を除く
- `::` の規則は規則ごとに依存と命令を持ち，それぞれの古さで走らせる。依存の無い `::` の規則は常に走らせる
- `-n` でも読み込む記述は作り直して読み直す (命令行の目標に挙げたものは除く)。`-n` で命令を出しただけの目標にも `is up to date` と言わない

stone の上では，sh2 が `>` で結んだ出力を mk21 の子 (sh2) が継ぐと書いた内容が残らない。試験は出力を端末に出して console から切り出す。

### 10.5 環境変数 (kernel31・libc27，2026-12-01)

mk21 が `export` した変数を子へ渡すため，OS に環境変数を入れた。

| 層 | 変えたこと |
|---|---|
| kernel31 | 子のスタックを Linux と同じ `[argc][argv...][0][envp...][0]` にした。前置部は argc と argv しか読まないので，既存のプログラムはそのまま動く。spawn3 (504) は spawn2 の記録に envp を足した 6 語を受ける。getenvp (505) は走っているプロセスが受け取った envp の番地を返す。spawn (500)・spawn2 (501)，および envp が 0 の spawn3 の子は，呼んだプロセスが受け取った環境をそのまま受け取る。環境の文字列は引数と同じ器 (32 KiB・1,024 語) に写し，溢れたら E2BIG で落とす。最初のプロセスの環境は空である |
| libc27 | libc26 の複製に posix/env.c を足した。`environ` は `*__environp()` を指すマクロで，最初に使われた時に getenvp で番地を訊いて取り込む。`getenv`・`setenv`・`unsetenv`・`putenv` を持ち，書き換えは表を確保した領域へ写してから行う。`spawn`・`spawn2` は `environ` を，`spawne` は与えた envp を spawn3 で渡す。spawn3 を持たないカーネルの上では spawn2 で起動し直す (環境は渡らない) |
| mk21 | stone でも環境を変数として取り込み，命令と `$(shell)` を `spawne` で走らせて `build_env` の環境を渡す。読み込む記述を作り直した後の起動し直しでも `MAKE_RESTARTS` を渡す。一時ファイルの名前に `MAKELEVEL` を入れる (子の mk21 が親の sh2 の読んでいる命令を切り詰めないように) |

sh2 は libc26 のまま組んであり，spawn (500) で命令を起動する。kernel31 はその子に sh2 が受け取った環境を渡すので，mk21 -> sh2 -> 子の経路で環境が届く。npp1・ncc・mk21 は libc27 とリンクする。

確かめは tests/stage019/mk/env.mk で行う。`export` した変数を，`$(MAKE)` で起動した子の mk21 が環境から読んで出す。stone の上で mk21 -> sh2 -> mk21 と渡り，GNU make と同じ出力になる。

## 11. S4: sh の新しい世代 sh6 (2026-12-12〜)

### 11.1 測ったこと (rv32-stone の Kbuild，2026-12-12)

`tools/kbuildlog.sh` と同じ方法で，GNU make の `SHELL` を記録する台本に替えて rv32-stone の設定 (allnoconfig + `KCONFIG_ALLCONFIG`) から `vmlinux` まで回した。環境は `env -i PATH=... HOME=...` から始めた (呼ぶ側の環境の大きさが混ざらないように)。

**レシピの形。** `sh -c` の起動は 4,209 回。

| 形 | 数 | 例・註 |
|---|---|---|
| `trap` | 33,627 | ほぼすべてのレシピが `trap 'rm -f X; trap - HUP; kill -s HUP $$' HUP` を HUP・INT・QUIT・TERM・PIPE について並べる |
| `kill` | 16,775 | 上の trap の中だけ |
| `$$` | 17,055 | trap の中と，`TMP=.tmp_$$` などの一時の名前 |
| `set -e` | 3,433 | |
| `echo`・`rm`・`printf`・`mkdir` | 804・638・222・77 | |
| `if` | 77 | `if [ ! -r X ] || ! cmp -s X Y; then ...` の形がある |
| `sed`・`mv`・`head`・`grep`・`cd`・`wc`・`bc` | 11・7・6・2・2・1・1 | |
| リダイレクト | `2>&1` 72・`2>/dev/null` 12・`>&2` 9・`<<` 1 | `{ ...; } > file` の形がある (timeconst.h) |
| 算術展開 `$(( ))` | 0 | |

ほかに，最初のレシピで `uname | sed`・`getconf LFS_CFLAGS 2>/dev/null`，try-run で `set -e; TMP=.tmp_$$/tmp; ...; trap "rm -rf .tmp_$$" EXIT; if ( ... )` (サブシェル) が現れる。

**sh で起動される台本。**

| 台本 | 使うもの (sh5 に無いものを含む) |
|---|---|
| usr/gen_initramfs_list.sh | 関数 14・`local`・`printf`・`shift`・`return`・`type`・`read`・`while`・`case`・`set -e`・`<<-` と `<<`・`${TMPDIR:-}`・`${x%}`・`${x#}` |
| scripts/link-vmlinux.sh | `set -e`・`set -x`・`local`・`return`・`trap on_exit EXIT`・`trap on_signals HUP INT QUIT TERM`・`. include/config/auto.conf`・`command -v`・`expr 0$(cat .version) + 1`・`${x#}` |
| scripts/mkmakefile | `<<` |
| scripts/mkcompile_h | `set -f`・`export`・関数 |
| scripts/checksyscalls.sh | `function` の語・`while read`・`<<` |
| scripts/setlocalversion | `test`・`printf`・`return`・`local`・`cd`・`${scm:+}`・`${LOCALVERSION+}`・`.` |
| scripts/atomic/check-atomics.sh | `while read`・`<<`・`${x#}`・`${x%%}` |

**bc。** 呼ばれるのは `echo 250 | bc -q kernel/time/timeconst.bc` の 1 回だけである。timeconst.bc は `scale=0`・`define` と `auto`・`while`・`for`・`if`/`else`・`return`・`^`・`%`・`/`・比較・文字列と `\q` を含む `print`・`obase=16` と `obase=10`・`halt`・`read()` を使い，任意精度の整数が要る。

**引数と環境の器 (S3 の残り)。** kernel31 は argv と環境を合わせて 32 KiB・1,024 語の器に写す (10.5)。起動ごとに環境と引数の大きさを記録した結果は次のとおりで，どちらも上限の半分に届かない。

| 起動 | 回数 | 最大 |
|---|---|---|
| `sh -c` | 4,209 | 127 語 (環境 124・引数 3)。14,181 B (環境 123 個 6,762 B・引数 7,419 B) |
| 道具 (gcc など) | 726 | 210 語 (環境 123・引数 87，gcc)。9,303 B (環境 7,991 B・引数 1,312 B，gcc) |

バイト数は文字列の終わりの 0 を含む。上の表の環境は GNU make が輸出したものである。第 4 段で mk21・sh6・bc1 のホスト版で回して測り直した結果も上限の半分に届かない (11.9)。

| 起動 (mk21・sh6) | 回数 | 最大 |
|---|---|---|
| `sh -c` | 4,319 | 121 語 (環境 118・引数 3)。14,143 B (環境 117 個 6,722 B・引数 7,421 B) |
| sh で起動される台本 | 11 | 200 語 (環境 117・引数 83)。8,785 B (環境 6,639 B・引数 2,146 B) |
| ncc (gcc として) | 513 | 207 語 (環境 120・引数 87)。9,400 B (環境 8,115 B・引数 1,285 B) |

測り方は，PATH の先頭に置いた記録用の sh と ncc の入口から本物へ替わる形である。引数の $0 は入口の経路で数えた。

### 11.2 進め方 (2026-12-12)

sh6 は sh5 (stage017) の全文複製に足していく (7.2)。1 つの PR に収めると見通しが悪いので，次の 4 段に分けて積む。

| 段 | 内容 |
|---|---|
| 1 | 計測と設計 (この章)，sh5 の複製，`-c`・環境の取込みと受渡し・`export`，mk21 を `$(SHELL) -c` へ |
| 2 | レシピの構文: `trap`・`kill`・`$$`・`set -e`・`return`・`.`・`exec`・`( )` の分離・`printf`・`cmp`・`getconf`・`${x+}` と `${x-}`，表の動的化。11.5 の出力の引継ぎ |
| 3 | bc1 (timeconst.bc が使う部分集合。11.8) |
| 4 | scripts/*.sh を通し，Kbuild 全体をホスト版の mk21 と sh6 で回して GNU make と比べる。stone の上で確かめる |

第 2 段は，カーネルと libc の世代を上げる部分を先に分けて 2 つの PR に積む (2026-12-13)。2a は出力の受け渡し (11.5・11.6。kernel32・libc28・sh6 のリダイレクト)，2b はレシピの構文である。

### 11.3 第 1 段で足したもの

- `sh -c 文字列 [名前 [引数...]]`。名前が `$0`，その後が `$1` からになる。ほかの 1 文字の選択肢 (`-e` など) は `set -e` と同じく今は読み飛ばす (第 2 段。`-e` と `-f` は 11.7 で受けた)
- 起動時に `environ` を変数表へ取り込み，輸出の印を付ける。外部コマンドへは輸出された変数だけを `spawne` で渡す。環境を組む器はカーネルの器と同じ大きさで，文字列の置き場 (sarena) を使わない (外部コマンドを呼ぶたびに減っていくため)
- `export NAME[=値]` と `export -p`。`export -p` の出力は `eval` で読み直せる形である。値の無い名前を `export` すると印だけが付き，値が入った時に環境へ出る
- `unset` は変数を表から取り除く。sh5 は値を空にするだけだったので，輸出された変数が空の値で子へ渡っていた
- 前置の代入 (`VAR=値 cmd`) は，そのコマンドの間だけ有効で輸出される (sh5 では恒久の代入だった)。特殊組込み (`:`・`eval`・`exit`・`export`・`set`・`shift`・`unset`) の前とコマンドが無い行では恒久である。関数の前の代入も関数の間だけである (dash と同じ)。値の展開はコマンドの語を展開した後に行う (`X=1 echo $X` は元の X を出す)
- `SH_HOST` を定義するとホストの cc で組める。`spawne` を fork と execve で置き換えるだけで，入出力の受け方は stone と同じにした (名前は切り詰めて開く)。違いは，斜線を含まない名前を PATH から探すことである (stone のカーネルは名前をそのままファイルとして引く)

mk21 は stone の上でもホストと同じく `$(SHELL) -c 命令` で起動する (`$(SHELL)` の既定は `/bin/sh` で，stone では sh6 をそこへ置く)。命令を一時ファイルに書く手順は無くなった。`$(shell)` の出力は今までどおり一時ファイル (`_mk<MAKELEVEL>.out`) で受ける。

### 11.4 確かめたこと (第 1 段)

| 何を | どう | 結果 |
|---|---|---|
| `-c` と環境 | tests/stage019/sh の 2 つの台本 (c.sh・env.sh) を，ホストの dash (`env -i PATH=/usr/bin:/bin`) で走らせた出力を期待とし，ホスト版の sh6 と stone の上の sh6 の出力と比べる (tools/sh6.sh) | すべて一致 |
| mk21 から sh6 へ | tests/stage019/mk の記述を stone の上の mk21 で走らせる (命令は `/bin/sh -c`) | 10.4・10.5 と同じ期待に一致 |

### 11.5 出力の引継ぎ (10.4 の末尾)

stone の上で `>` で結んだ出力を子が継ぐと，子が書いた内容が残らない。kernel31 のコードを読むと，spawn は親の fd 1 の結び先と位置を退避し，子に同じ結び先と位置を渡す。子が終わると親の位置を spawn の前の値へ戻すので，**子が書いた分だけ親の位置が進まず，親が後で書くと上書きする** (Unix では親子が位置を共有する)。

あわせて，spawn は出力をファイル名で受けて必ず切り詰めるので，sh の `>>` と，`{ ...; } > file` の中の外部コマンドの出力は追記にならない。どちらも第 2 段で，カーネルの次の世代 (受け継いだ結び先の位置を親へ返す，追記の印を受ける) と sh6 のつなぎ替えを合わせて直す。それまでの試験は，出力を端末に出して console から切り出す。

この節の不具合は第 2 段 a (11.6) で直した。kernel31 と旧 sh6 で stone の上で走らせると，tests/stage019/sh/out.sh のうち子と孫の出力の継承・`>>`・`>&2`・命令置換・群のリダイレクトが dash と食い違うことを確かめてから直した。

### 11.6 第 2 段 a: 出力の受け渡し (kernel32・libc28，2026-12-13)

| 何を | 変えたこと |
|---|---|
| kernel32 | 開いたファイルの記述の表 (`odent`・`odpos`・`odapp`，24 個) を持ち，fd 0〜2 は記述の番号 (`sfd`，-1 は端末) を指す。spawn は子のために名前で受けた入出力の記述を積み，子が終わると積んだ分を降ろす。親から継いだ fd は同じ記述を指すので，子が書いた分だけ親の位置も進む。積み降ろしが入れ子の順なので参照の数は持たない。退避の記録は sfd[0..2] と積む前の高さを持つ。spawn4 (506) は spawn3 の 6 語に印の語を足した 7 語を受ける。印は 1 (出力を追記で開く)・2 (エラー出力を追記で開く)・4 (エラー出力が無い時，子の fd 2 を親の fd 1 にする)・8 (出力が無い時，子の fd 1 を親の fd 2 にする)。spawn (500) と，エラー出力の名前が無い spawn2・spawn3 の子は親の fd 2 を継ぐ (kernel31 までは端末)。getpid (172) は起動ごとに 1 ずつ増える番号を返す (最初のプロセスは 1) |
| libc28 | libc27 の複製に `spawnf(path, argv, in, out, err, envp, flags)` (spawn4。印は `SPAWN_OAPP`・`SPAWN_EAPP`・`SPAWN_E1`・`SPAWN_O2`) と `getpid` を足した。spawn4 を持たないカーネルの上では，印が 0 の時だけ spawne で起動し直す |
| sh6 | 出力の状態を「ファイル名」か「継いだ fd 1 または 2」で持ち，リダイレクトを左から順に当てる。`>` の先はリダイレクトを当てた時に作り直し，その後の書込みはすべて追記にする。`2>&1` と `>&2` は状態を写す。組込みの出力も同じ状態を通る。外部コマンドは状態から spawn4 の印を決めて `spawnf` で起動する。`2>>` を足し，`{ }` と `( )` の後ろのリダイレクトが本体のものと混ざっていたのを直した。sh6 と re2 は libc28 とリンクする |

確かめたこと:

| 何を | どう | 結果 |
|---|---|---|
| 出力の受け渡し | tests/stage019/sh/out.sh (16 例: 子と孫の出力の継承，群の `>` と `2>`，`>>`，`> f 2>&1`，組込みの `>&2`，継いだエラー出力，命令置換，timeconst のレシピの形，`2>&1 >f` の順，`2>>` など) を dash の期待と比べる | ホスト版・stone の上 (kernel32) とも一致 |
| 第 1 段の台本 | c.sh・env.sh | ホスト版・stone の上とも一致 |
| mk21 | tests/stage019/mk の記述を stone の上の mk21 で走らせる | 10.4・10.5 と同じ期待に一致 |

### 11.7 第 2 段 b: レシピの構文 (2026-12-13)

11.1 で数えたレシピの形と，try-run・scripts/*.sh の頭で使う構文を足した。どれも dash の振舞いに合わせ，期待は dash で作った (tests/stage019/sh/recipe.sh)。

| 何を | 振舞い |
|---|---|
| `$$` | getpid の値 (kernel32 では起動ごとに増える番号)。サブシェルの中でも親と同じ値 |
| `trap` | 動作と `EXIT`・`0`・信号名 (`HUP` `INT` `QUIT` `TERM` `PIPE` `USR1` など，`SIG` 付きも可) と番号を受ける。`trap - 名前` と番号だけの `trap 15` で既定に戻し，`trap "" 名前` で無視する。引数無しの `trap` は dash と同じ形 (`trap -- '動作' 名前`，EXIT を先頭に信号の番号順) で並べる。EXIT の動作はシェルの終わりに 1 度走り，中の `$?` は終わりの状態，中の `exit` はその状態にする |
| `kill` | `kill [-s 名前 \| -名前 \| -番号] $$` と `kill -l [番号]`。stone には信号の配送が無いので，相手は自分 (`$$`) だけを受け，その場で trap の動作を走らせる。trap が無ければ 128+番号で終わる (EXIT の動作は走らせない)。`CHLD` などの既定で無視する信号は何もしない。ほかの番号へは「no such process」で状態 1 を返す |
| `set` | `-e`・`-f` と `-o errexit`・`-o noglob`，`+` で戻す。`set -- 語...` と `set 語...` で位置引数を替える。`sh -e -c`・`sh -ec` も受ける。ほかの選択肢 (`-x`・`-u` など) は読み飛ばす |
| `set -e` | 単純命令・パイプライン・`( )` が 0 以外で終わるとシェルを終える。if・while・until の条件，`&&` と `\|\|` の左，`!` の後ろ，パイプラインの左側では止めない。条件として呼んだ関数の中でも止めない (POSIX) |
| `return` | 関数と `.` の中から抜ける。外では，そのシェル (サブシェルならそのサブシェル) をその状態で終える (dash と同じ) |
| `.` | 斜線を含まない名前は PATH から探す。開けなければ状態 2 でシェルを終える |
| `exec` | 命令が無ければリダイレクトをシェルに残す。命令があればそれを走らせてその状態で終わる (stone は自分の像を置き換えられないので，走らせた後で抜ける)。EXIT の動作は走らせない |
| `( )` | 変数・関数・位置引数・`set` の選択肢・trap・cwd・入出力を退避して同じプロセスの中で走らせ，終わったら戻す。中の `exit` と `return` はその状態になり，中の EXIT の動作は `)` で走る。命令置換 `$( )` も同じ形で走る |
| `printf` | `%d %i %o %u %x %X %c %s %b %%`，旗 (`-` `+` 空白 `#` `0`)・幅・精度 (`*` も)，引数が残る間の書式の繰り返し，書式と `%b` の中の `\` 付き文字 (8 進を含む)，`%b` の `\c`。数は `0x` と `0` の頭を受ける |
| `cmp` | `cmp [-s] F1 F2`。違えば状態 1 で，`-s` が無ければ `F1 F2 differ: char N, line M` を出す (POSIX の形)。短い方が尽きれば `cmp: EOF on F` を標準エラーに出す。開けなければ状態 2 |
| `getconf` | `LFS_CFLAGS` などの `LFS` の名前に空の行を返す (stone の libc は大きなファイルの切替えを持たないので，x86_64 の glibc と同じ答えになる)。ほかは状態 2 |
| 展開 | `${x-語}` `${x=語}` `${x?語}` `${x+語}` とそれぞれの `:` 付き，`${#x}`，2 桁以上の位置引数 `${10}`，`${#}` `${?}` などの 1 文字の名前。`${x?}` で止まるときは状態 2 |
| here-doc | 本文は `<<` を含む行の改行の後ろから集める。同じ行の後ろの語とリダイレクト (`cat <<X > f`)，1 行に 2 つの `<<` が効く。終端子のどこかを引用すれば本文を展開しない。`<<-` は本文と終端子の行頭のタブを除く。sh5 は `<<` を読んだ時点で行の残りを捨て，引用した終端子を見つけられずに残りを本文にしていた |
| つなぎ替えの誤り | 開けない `<` は誤りにする (sh5 は空の入力として進んだ)。誤りの状態は 2 で，特殊組込みに付いていればシェルを終える (dash と同じ) |

**表の動的化。** sh5 から引き継いだ構文木・語・リダイレクト・変数・関数・局所変数・位置引数・展開の器・引数の列・経路展開の結果・文字列の置き場は，どれも固定の大きさで，超えると黙って切るか落ちていた。どれも realloc で伸びる表にした。文字列の置き場 (sdup) は 64 KiB ずつの塊を足していき，渡した指す先は動かさない。構文木の節は解析の途中で表が動くことがあるので，子を解析した結果は `SETND` で入れる (左辺の `nd[n]` を先に評価すると古い表を指すため)。

**限りがあること。**

- `( )` は同じプロセスの中で走るので，その中の `kill $$` はサブシェルだけを終える (dash では親が終わる)。Kbuild のレシピと try-run にこの形は無い
- `kill` は自分以外のプロセスへ送れない。外から信号が届くことも無いので，trap の動作は `kill $$` からだけ走る
- `trap` の一覧で，動作の中の `'` は `'"'"'` と書く (dash と同じ)。読み直せる形である
- 算術展開 `$(( ))` は持たない。レシピには現れず (11.1)，scripts/*.sh で要るものは第 4 段で扱う

確かめたこと:

| 何を | どう | 結果 |
|---|---|---|
| レシピの構文 | tests/stage019/sh/recipe.sh (`$$`，EXIT の trap，trap の一覧，`kill` と Kbuild の HUP の形，`set -e` の 24 例 (try-run の形を含む)，`return`・`.`・`exec`，サブシェルの分離，`printf`・`cmp`・`getconf`，`${x+}` などの展開，here-doc，引数 300 語・16,384 字の語・関数 100 個・変数 600 個) を dash の期待と比べる | ホスト版・ASan と UBSan を付けたホスト版・stone の上 (kernel32) とも一致 |
| 第 1 段と 2a の台本 | c.sh・env.sh・out.sh | ホスト版・stone の上とも一致 |
| mk21 | tests/stage019/mk の記述を stone の上の mk21 で走らせる | 10.4・10.5 と同じ期待に一致 |

### 11.8 第 3 段: bc1 (2026-12-14)

Kbuild は `include/generated/timeconst.h` を `echo $(CONFIG_HZ) | bc -q kernel/time/timeconst.bc` で作る (Linux の `Kbuild` の `filechk_gentimeconst`)。bc を使うのはこの 1 か所である。`stage019/bc1.c` に，この台本が使う範囲の bc を GNU bc 1.07.1 と同じ出力になるように書いた。C89 で書き，sh6 と同じく cc15as と libc28 で組む。ホストの cc でもそのまま組める (`tools/bc1.sh host`)。

timeconst.bc が使うもの: `scale=0`，`define` と `auto`・`return`，`while`・`for (s = 0; 1; s++)`・`if`/`else`，`^ % / * + -` と比較，文字列と式を並べた `print` (`\n` `\t` `\q`)，`obase=16` と `obase=10`，関数の中の `halt`，`read()`。数は 2^90 ほどまで大きくなる。

| 何を | 振舞い |
|---|---|
| 数 | 整数の多倍長 (2^16 進の桁の列と符号)。割り算は Knuth の算法 D。0 へ切り捨て，剰余の符号は被除数に従う。負の冪は scale が 0 なので ±1 の冪のほかは 0 |
| 演算子 | GNU bc の bc.y と同じ強さ (弱い方から `\|\|` `&&` `!` 比較 代入 `+ -` `* / %` `^` 単項の `-` `++ --`)。代入はすぐ左の名前に結び付く (`2*a=4` は `2*(a=4)`)。`&&` と `\|\|` は短絡する |
| 印字 | 式の文は値を印字する。最も外が括弧の無い代入 (単項の `-` と `!` を通したものも含む) なら印字しない。文字列だけの文はそのまま出し，`print` の文字列は `\a \b \f \n \q \r \t \\` を脱出し，知らない脱出は 2 字とも出さない |
| 折返し | `BC_LINE_LENGTH` (既定 70，0 で折り返さない，3 未満は 70)。列が長さ - 1 に達したら `\` と改行を挟む (1 行に 68 字と `\`)。数も文字列も同じ列を数える |
| 定数と ibase | 定数は実行する時の ibase で値にする (`ibase=16; 10` は同じ行でも 16)。1 桁ならその字の値，2 桁以上では ibase 以上の字を ibase - 1 として読む |
| 実行の単位 | 入力は 1 行ずつ訳してから実行する。行末の改行より先は読まないので，その行の `read()` は次の行から読む。`define` は行の頭に置く |
| 文 | `if`・`else`・`while`・`for` (空の部分を受ける)・`break`・`continue`・`{ }`・`return` (値は括弧があっても無くても)・`halt` (実行した時に終わる)・`quit` (読んだ時に終わる)。`else` は then の文と同じ行に置く。`( )` と `else` の後では改行してよい。`auto` は関数の頭に 1 文だけ |
| 関数 | 引数は値で渡す。変数は動的な有効範囲 (引数と `auto` を名前ごとの積み重ねに積む)。呼出しの深さは 1,000 まで |
| 入力 | 引数のファイルを順に読み，最後に標準入力を台本として読む。`-q` は受けて捨てる。`read()` は標準入力から数を 1 つ読んで行の残りを捨てる |
| 註 | `/* */` と `#` から行末。行末の `\` で行を継ぐ |

**GNU bc と違うこと。**

- 構文の誤りでは診断を出して状態 1 で止まる (GNU は行を捨てて続け，状態は 0)
- 実行時の誤り (0 での割り算，定義の無い関数，引数の数の違いなど) では診断を出してその行を捨てて続ける。ここは GNU と同じだが，終わりの状態を 1 にする (GNU は 0)。診断の文面も違う
- 小数，`scale` の 0 以外の値，配列，`length`・`sqrt`・`-l` の数学関数，`obase` と `ibase` の 17 以上は持たない。どれも誤りにする (GNU は範囲外の `ibase`・`obase` を丸めて警告する)
- GNU は `read()` を使うと標準入力の残りを読み捨て，ファイルの後に標準入力を台本として読まない。bc1 は読んだ所から続ける。timeconst.bc は `halt` で終わるので差は出ない

**期待の作り方。** 期待はホストの GNU bc 1.07.1 で作って commit した (2026-12-14 決定。開発の容器に bc を足さない)。`tools/bc1.sh expect` で作り直せる。timeconst.bc の出力は上流の台本の文面を含むので，出力そのものではなく SHA-256 を `tests/stage019/bc/timeconst.sha256` に置いた。HZ=250 の出力は，Kbuild をホストの道具で回した `include/generated/timeconst.h` とも一致した。

確かめたこと:

| 何を | どう | 結果 |
|---|---|---|
| timeconst.bc | `echo HZ \| bc1 -q timeconst.bc` を HZ = 1，24，100，250，300，1000，1024，1200 で走らせ，GNU bc の出力の SHA-256 と比べる。stone の上では sh6 の `\|` を経る | ホスト版・ASan と UBSan を付けたホスト版・stone の上 (kernel32) とも一致。ホストでは HZ を 0 から 2^32-1 まで 28 通り GNU bc と比べて一致 |
| 多倍長の算術 | tests/stage019/bc/arith.bc: 疑似乱数の数の組 60 個と決まった形の組 12 個の `+ - * / %` と比較，2^16 進の桁を 0・1・2^15-1・2^15・2^16-1 に寄せた組 400 個の商と余り (算法 D の足し戻しを 6 回通る)，冪，`obase` 16・2・8，折返し | ホスト版・ASan 版・stone の上とも一致。ほかに，乱数の種を替えた 1,500 組 × 4 と桁を寄せた 19,602 組 (足し戻し 292 回) をホスト版で，その 1 つずつを stone の上で GNU bc と比べて一致 |
| 構文と実行の規則 | syntax.bc (印字の規則，`++ --`，複合代入，演算子の強さ，短絡，定数と ibase，文字列，註と継続，制御，関数と再帰，動的な有効範囲，定義し直し，関数の中の `halt`) | 3 つとも一致 |
| 入力 | read.bc (`read()` と ibase。標準入力は read.in)，stdin.bc (ファイルの後に標準入力 stdin.in を台本として読み，`quit` で終わる) | 3 つとも一致 |
| 実行時の誤り | errors.bc。標準出力だけを比べ，状態が 1 であることを見る | 3 つとも一致 |
| 折返しの長さ | wrap.bc を `BC_LINE_LENGTH` 30 と 0 で | ホスト版で一致 (stone の上の go.sh からは環境を替えて起動しないので見ていない) |

### 11.9 第 4 段: scripts/*.sh と Kbuild 全体 (2026-12-14)

Kbuild のレシピ (`$(SHELL) -c`) と sh で起動される台本 (11.1 の 7 本と mksysmap の 8 本，計 11 回) をすべて sh6 で走らせ，bc を bc1 にして，ホスト版の mk21 と ncc で `vmlinux` と `Image` まで組む。`tools/kb18.sh run` に次を足した。

| 変数 | 振舞い |
|---|---|
| `KB18_SH` | sh6 の経路。`<出力>/kb18/sh-bin/sh` をそれにして PATH の先頭に置き，`SHELL=sh` で回す。`CONFIG_SHELL` は既定の `sh` のままなので，記録 (.cmd) は GNU make で回したものと同じ文面になる |
| `KB18_BC` | bc1 の経路。`sh-bin/bc` をそれにする |

`KB18_SH` を与えたときは make を `env -i` から始め，PATH・HOME・`KB18_ROOT`・`KB18_BIN`・`KBUILD_BUILD_*` だけを渡す。sh6 の環境の器は stone と同じ 32 KiB・1,024 語であり，呼ぶ側の環境を混ぜない。

`kb18.sh tree <出力 1> <出力 2>` は，`kb18/` を除く木全体の名前と種類 (ファイル・ディレクトリ・記号リンク) の一覧，ファイルの中身 (出力先の経路を置き換えて)，記号リンクの指す先を比べる。`cmp` が見ない一時のディレクトリの残りや作り損ねた物を見つける。

**sh6 に足したもの。**

| 何を | 振舞い |
|---|---|
| `head` | `-n N`・`-nN`・`-N`・`--`。数でなければ状態 1。Kbuild の `$(CC) --version \| head -n 1` |
| `cat` | 引数が無ければ標準入力 (つなぎ替えた先か fd 0) を読む。`-` も標準入力，`--` を受ける。gen_initramfs_list.sh の `cat X \| cat - > Y` |
| `expr` | POSIX の全演算子 (`\|` `&` 比較 `+ -` `* / %` `:` と括弧) を再帰下降で読む。比較は両辺が整数なら数で，そうでなければ文字列で行う。`:` は先頭に固定した BRE で，`\( \)` があれば合った部分を，無ければ合った長さを返す。整数でない引数と 0 での割り算は状態 2，結果が空か 0 なら状態 1。Kbuild の `expr $(VERSION) \* 65536 + ...` (5 項) と link-vmlinux.sh の `expr 0$(cat .version) + 1` |
| `rm` | `-r`・`-R`・`-f`・`--`。`-r` は中身を消してからディレクトリを消す (種類は lstat で見るので，ホストで記号リンクの先は辿らない)。`-f` は無い名前を飛ばす。try-run の `trap "rm -rf .tmp_$$" EXIT` |
| `ln` | `-s`・`-f`・`-n`。下の表 |
| `read` | POSIX どおり。`-r`，IFS で欄に割り余りを最後の名前に入れる，逆斜線と改行で行を継ぐ，改行の前に尽きたら状態 1 (読めた分は入れる)。つなぎ替えた入力は読んだ位置を覚えて行ごとに進む (下)。標準入力は 1 バイトずつ読み，行の先を読み過ぎない。checksyscalls.sh と check-atomics.sh の `while read` |
| `sort` | `-n`・`-r`・`-u`。`-n` の鍵が等しい行は行全体の文字の順で決め，`-u` は鍵だけで比べて入力の順の最初の 1 行を残す (GNU sort と同じ)。ほかの選択肢は誤り (状態 2)。checksyscalls.sh の `sort -n` |
| `set -x` | `-x` と `-o xtrace`。簡単コマンドを展開した後に，つなぎ替える前の標準エラーへ `+ ` と代入と語を空白で並べて出す。語は引用しない (dash と同じ)。link-vmlinux.sh は V=1 で `set -x` にする |

**つなぎ替えた入力の読んだ位置。** つなぎ替え (`<`・here-doc・パイプの右) のたびに位置の器を新しく作り，`curin` と組で退避・復元する。退避・復元するのは器の番地で，値ではない。`while read l; do ...; done < f` では 1 回当てた器を中の `read` が進めるので行ごとに先へ進み，`read a < f; read b < f` はどちらも 1 行目を読む。外部コマンドはつなぎ替えた先をファイルの頭から読む (fd を親と共有しない)。

**ln。** sfs2 に記号リンクも硬いリンクも無い。

| 形 | ホスト版 | stone |
|---|---|---|
| `ln SRC DST` | 複写 | 複写 |
| `ln -s SRC DST` (SRC がファイル) | 記号リンク | 複写 |
| `ln -s SRC DST` (SRC がディレクトリ) | 記号リンク | 作らず，`sfs2 has no symbolic links` を出して状態 1 |

DST が既にあるディレクトリなら中に SRC の最後の成分の名前で作る (`-n` なら DST の記号リンクを辿らない)。DST が既にあれば，`-f` で消してから作り，`-f` が無ければ状態 1 である。Kbuild は O= で組むときに `ln -fsn $(srctree) source` を走らせるので，stone の上で O= の組立は止まる。stone の上では木の中で組む (12.1)。

**kernel32・libc28。** `rm -r` のために，unlinkat (35) に `AT_REMOVEDIR` (0x200) を足した。空のディレクトリだけを消す。

| 断る場合 | 返す値 |
|---|---|
| ディレクトリでない | ENOTDIR |
| 子が残っている (消されたがまだ開いている項目は数えない) | ENOTEMPTY (39) |
| 走っているプロセスか，spawn で退避している親の作業ディレクトリである | EBUSY |
| 走っているプロセスか，退避している親の fd が指している | EBUSY |

作業ディレクトリや fd が指したまま消すと，その項目番号が後で別のファイルに割り当たり別の物を指すので断る。libc28 に `rmdir()`・`ENOTEMPTY`・`AT_REMOVEDIR` を足した。

**Kbuild の記録 (V=1 の命令の写し) に残る違い。** Kbuild は命令を `echo '...'` で写す。dash の echo は逆斜線を解釈するので `EXTERN(\1)` が `EXTERN(` と 0x01 と `)` になる。sh6 の echo は逆斜線を解釈しない (POSIX は処理系定義とする)。生成物と記録 (.cmd) には出ない。

**PWD。** sh6 は PWD を設けない。Kbuild の台本は使わない。

確かめたこと:

| 何を | どう | 結果 |
|---|---|---|
| Kbuild 全体 | `kb18.sh run` を mk21・ncc・sh6・bc1 のホスト版で回し，GNU make とホストの cpp で回したものと `kb18.sh cmp` で比べる | vmlinux と Image まで組めた。1,260 個がすべて一致 |
| 木全体 | mk21 とホストの sh (dash) で回したものと `kb18.sh tree` で比べる | 1,531 個のファイルと名前・種類・記号リンクの先がすべて一致 (try-run の `.tmp_*` が残らず，source は記号リンク) |
| sh6 を通ったか | PATH の sh を記録用の入口にして回す | `sh -c` 4,319 回と台本 11 回がすべて sh6 で走った |
| checksyscalls.sh | 前処理器の `#warning` を比べる | mk21 とホストの sh で回したものと同じ警告が同じ行で出る |
| 台本が使う道具と組込み | tests/stage019/sh/scripts.sh (head・cat・expr・rm -r・ln・read・sort・set -x) を dash の出力と比べる | ホスト版・stone の上 (kernel32) とも一致。既存の 4 本も両方で一致 |
| stone の ln -s | tests/stage019/sh/ln-stone.sh (期待は手で書いた) | ディレクトリへ向けた `ln -s` は状態 1 で作らない |

## 12. S5: 設定と Linux の補助プログラムを stone で組む (2026-12-17〜)

### 12.1 決めたこと (2026-12-17)

| 項目 | 決定 |
|---|---|
| 範囲 | 7.2 の表どおり。設定の目標と `vmlinux`・`Image` の目標を stone の中で通し，ホストの GNU make とホストの cpp で組んだ基準と一致させる。起動は S6 で見る |
| 組む場所 | ソースの木の中で組む (O= を使わない)。O= の組立は `ln -fsn $(srctree) source` で止まる (11.9) |
| 補助プログラム | 上流の補助プログラムを，stone の上の HOSTCC の駆動で上流の Makefile どおりに組む |
| 設定 | 上流の `conf` は flex / bison の生成物から組むので，stone の上では `conf` の代わりに kconf1 (4 章) を置く。上流の Kbuild からの逸脱である |
| dtc | 組まない (5.3)。make の命令行に `CONFIG_DTC=` を渡す。比べる基準も同じ逸脱で組む |
| 補助プログラムを訳す cc | cc15 の第 46 世代 `cc15at` (12.3) |

`tools/kb18.sh run` は `KB18_INTREE` を与えると木の中で組む。最初の回に上流の木 (`.git` を除く) を `<出力>` へ写し，そこで `make -C` する。2 回目からは写した木で続きを組む。

### 12.2 測ったこと (2026-12-17)

**木の中の基準。** GNU make とホストの cpp で木の中に組んだものと，mk21・ncc・sh6・bc1 のホスト版で木の中に組んだものを `kb18.sh cmp` で比べ，1,275 個がすべて一致した。

**詰めるもの。** 基準の組立が開いたファイルは，木の元のファイル 3,057 個 (22 MB)，ディレクトリ 1,379 個，生成物 1,500 個 (36 MB) である。経路は最長 62 字，名前は最長 24 字。項目は約 6,000 個，像は道具を除いて約 60 MB になり，`tools/os18.sh` の 64 MiB の像には収まらない。

**外部の命令。** sh6 の組込みに無く，stone に要るもの:

| 命令 | 使うところ |
|---|---|
| sed | SUBARCH，asm-offsets，ksymtab，行末の空白。sed3 は `-n` と `-e` を続けた `-ne` を受けず，asm-offsets の台本を `unterminated [` で断る |
| cut | `cut -b -64` (mkcompile_h) |
| sha1sum・tail | check-atomics.sh |
| mktemp・date | gen_initramfs_list.sh (`date -d`) |
| find | firmware_loader の Makefile |

**補助プログラムが使う libc。** libc28 に無いもの: `popen`・`pclose`，`rename` (kernel32 にも無い)，`getopt`・`optarg`・`optind`，`perror`，`strndup`，`strsep`，`vprintf` (fixdep)，`S_IFLNK`・`S_IFCHR`・`S_IFBLK`・`S_IFIFO`・`S_IFSOCK`，`mmap` (modpost・file2alias はファイルを `PROT_WRITE`・`MAP_PRIVATE` で写す)，見出しの `elf.h`・`netinet/in.h`・`stdbool.h`・`stdint.h` (file2alias・sumversion)。libc28 の `sscanf` は `%d` しか読まず，gen_init_cpio が一覧の行を読む `%s`・`%o`・`%u`・`%c`・`%n` と幅を読まない。

**補助プログラムが使う構文。** 各単位を libc28 の見出しで前処理し，最上位の宣言・定義ごとに cc15as にかけた。cc15as が断ったのは指示付きの初期化子 (gen_init_cpio の 2 つの表，modpost の `export_list`・`sectioncheck`) と typeof (file2alias の 17 個の関数。`DEF_FIELD` の形) だけである。そのほかに断ったものは libc の不足 (上の `S_IF*` と `getopt`) による。

**stone の上の速さ。** kernel30 の上で ncc が `init/main.o` を組むのに起動の分を除いて約 110 秒かかり，うち約 80 秒が `-E` (1.95 MB の `.i`) である。ホスト版の npp1 は同じ単位を 0.19 秒で前処理する。この単位で npp1 は `openat` を 7,840 回呼び，5,423 回は探索の経路で見つからず，583 個の見出しを計 2,417 回開く。Kbuild が gcc で組む単位は 386 個あり，同じ割合なら全体で約 11 時間かかる。sh6 の起動は 1 回約 0.06 秒，レシピは約 4,000 回である。

### 12.3 cc15at

cc15as に指示付きの初期化子と `typeof` を足し，大きな整数リテラルを正しく読み，`&`・`|`・`^` の結果に通常の算術変換の型を付けるようにした世代である ([stage015/cc15at.md](../stage015/cc15at.md))。10 進の整数リテラルは 2^64 - 1 (20 桁) まで読み，64 bit に収まらない 10 進・16 進の整数リテラルは拒む。`unsigned int` を含む `&`・`|`・`^` の結果は `unsigned int` で，続く右シフト・除算・剰余・大小比較・64 bit と浮動小数点への変換は符号なしで行う。上流の補助プログラムは書き換えずに組む。

| 単位 | 最上位の項目 | cc15at が断るもの | 理由 |
|---|---|---|---|
| fixdep | 157 | 0 | |
| mk_elfconfig | 162 | 0 | |
| gen_crc32table | 55 | 0 | |
| sumversion | 260 | 0 | |
| file2alias | 358 | 0 | |
| modpost | 355 | 1 | `main` (`getopt`) |
| gen_init_cpio | 173 | 5 | `S_IF*` の 3 つ (`cpio_mkslink`・`generic_type_table`・`cpio_mknod`) と，それを呼ぶ `cpio_mkgeneric_line`，`main` (`getopt`) |

断るものはすべて libc の不足による。`S_IF*` を数で，`getopt` を宣言で補うと，gen_init_cpio と modpost は単位全体が通る。

確かめたこと:

| 何を | どう | 結果 |
|---|---|---|
| 固定点 | cc15as → cc15at0 → cc15at，cc15at で自分を訳し直す | 一致 |
| ビルドチェーン | `tmp/build/` の 259 個の `.i` を cc15as と cc15at で訳す | 256 個は同じ `.o`。awk1・nas1・rtfp は `&` の結果を 64 bit か浮動小数点へ変える 1 か所ずつが符号なしの変換になり，どれも値が 31 bit に収まるか下位 32 bit だけを使うので出力は変わらない |
| 値 | `tools/diff17.sh` の probe desig・typeofx・biglit・bitu をホストの gcc と比べる。biglit2・biglit3 (64 bit に収まらないリテラル) はホストも誤りにすることを見る | 一致 |

### 12.4 進め方 (2026-12-18)

| 段 | 内容 | 終わりの判定 |
|---|---|---|
| 1 | cc15at | 12.3 |
| 2 | libc と kernel に 12.2 の不足を足す。cc15at とリンカを stone の OS のコマンドにし，HOSTCC の駆動を置く。kconf1 を stone の上で組む。sed の新しい世代と cut・sha1sum・tail・mktemp・date・find | 各道具がホスト版と同じ出力を出す |
| 3 | 補助プログラムを stone の上で組む | ホストで組んだものと同じ出力を出す |
| 4 | Kbuild 全体を stone の上で回す | 設定の目標と `vmlinux`・`Image` が通り，木の中の基準と `kb19.sh cmp` で一致する。`kb18.sh cmp`・`kb18.sh tree` で違ってよいのは，写さない上流のファイル，kconf1 が受け持つ `scripts/kconfig/` の生成物，hcc で組む補助プログラムとその `.o`・`elfconfig.h` だけとする (12.12) |

段 4 の前に npp1 を速くする (12.11)。

### 12.5 libc29 と kernel32 の rename (段 2)

libc29 は libc28 に 12.2 の不足を足した世代である。

| 項目 | 決定 |
|---|---|
| `rename` | kernel32 に stone 独自の呼出し 507 を足す。kernel32 の呼出しは引数 3 つまでで，RV32 の Linux の番号は引数 5 つの `renameat2` しか持たないため。既存の名前が行き先にあれば，ファイルは消し (開いていれば消去済みの印を付け)，ディレクトリは空のときだけ置き換える。ディレクトリを自分の下へ動かすのは `EINVAL`。データと更新時刻は変えない |
| `popen`・`pclose` | パイプが無いので一時ファイル `/tmp.popen.<pid>.<番号>` で中継する。`"r"` は `popen` の中で `/bin/sh -c` を走らせ終え，出力を読ませる。`"w"` は書かれたものを `pclose` で命令の入力にして走らせる。`pclose` は終了コードを 256 倍した値を返し，`/bin/sh` を起動できなければコードは 127 |
| `mmap`・`munmap` | `MAP_PRIVATE` だけを受け，領域を確保してファイルの内容を写す (`MAP_ANONYMOUS` は 0 で埋める)。`off` は 4096 の倍数でなければ `EINVAL`。ファイルの位置は戻す。`MAP_SHARED` は `EINVAL` |
| `elf.h` | System V ABI の値で書く。32・64 ビットの見出し・節・記号・再配置の型と，補助プログラムが使う定数とマクロ |
| `netinet/in.h` | `htonl`・`ntohl`・`htons`・`ntohs` をバイトの入替えのマクロで置く |
| `sscanf`・`vsscanf` | C89 の書式を読む: 変換 `d`・`i`・`u`・`o`・`x`・`X`・`s`・`c`・`n`・`%`・`[...]`，`*`，幅，長さの `h`・`l`。浮動小数点は読まない。最初の変換の前に入力が尽きれば `EOF` |
| そのほか | `getopt`・`optarg`・`optind`・`opterr`・`optopt`，`strndup`，`strsep`，`perror`，`vprintf`，`S_IF*`，`stdbool.h`，`stdint.h` (`inttypes.h` はこれを読む) |

確かめたこと:

| 何を | どう | 結果 |
|---|---|---|
| 値 | `elf.h`・`netinet/in.h` の定数・大きさ・位置を出す probe (156 行) を，cc15at と libc29 で組んで kernel32 の上で走らせ，ホストの gcc と glibc の出力と比べる | 一致 |
| 振舞い | `rename`・`popen`・`mmap` の各場合を出すプログラムを同じく比べる。一時ファイルが残らないこと | 一致，残らない |
| kconf1 | cc15at と libc29 で訳してリンクする | 未定義の記号なし (走らせるのは段 2 の残り) |
| 既存の検査 | `tests/stage019/test.sh` 全体 (kernel32 を変えたため) | 78 件すべて成功 |

### 12.6 HOSTCC の駆動 hcc (段 2)

stone の上で Kbuild の `HOSTCC` に置く駆動である (`stage019/hcc.c`)。Kbuild が補助プログラムを組む gcc の命令行をそのまま受け，stone の OS のコマンドを順に起動する。

| 項目 | 決定 |
|---|---|
| 置き場 | 駆動は `/bin/hcc`。道具と libc29 は `/lib/hcc` (環境変数 `HCC_LIB` で変える) の下に `npp1`・`cc15at`・`ld17`・`include/`・`obj/` として置く。`tools/hcc19.sh root <root>` が置く |
| 前処理 | npp1 に `-nostdinc -isystem /lib/hcc/include` を与える。処理系が前もって定義するマクロは渡さない |
| 訳し | cc15at を ld16 で `E` の前置部と組み直した OS のコマンド (`cc15atcmd`。stage017 の cmdlink と同じ方法)。入力の終わりを 004 で知るので，hcc が npp1 の出力の末尾に足す |
| 結合 | `ld17cmd`。`obj/` にある libc29 の部品 (`l29_src_morecore.o` を除く。`posix_morecore` と名前がぶつかる) と `rt64.o`・`rtfp.o` を名前の順に先に並べ，命令行の `.o` と訳した `.o` を後に並べる。ld17 は渡したものをすべて組む |
| 受ける命令行 | `-c`，`-E`，`-o`，`.c` と `.o` の混ざった結合，`-I`・`-isystem`・`-iquote`・`-include`・`-D`・`-U`，`-Wp,-MMD,<f>`・`-Wp,-MD,<f>`・`-MD`・`-MMD`・`-MF`・`-MT`。`-W*`・`-O*`・`-f*`・`-std=`・`-g` などは読み捨てる。`-x` は `c` だけを受け，ほかの言語は誤り (`scripts/gcc-plugin.sh` の C++ の確かめを通さない)。`-S` と `-l` は誤り |
| 依存の記録 | 目標は gcc と同じく，`-c` と `-E` では出力の名前，結合では入力の名前の `.o` (ディレクトリを除く) |
| 誤り | cc15at か ld17 が失敗したら，それが出力に書いた診断を標準エラーへ写し，出力を消す |
| 中間のファイル | 出力の名前に `.hcc.<番号>.i`・`.hcc.<番号>.o`・`.hcc.ld` を足した所に置き，終わりに消す。出力が `/dev/` の下にある時と出力の無い時は作業の場所の `hcc-tmp-<pid>` を使う |
| 問合せ | `--version`・`-dumpversion`・`-print-file-name=`・`-v` に答える |
| `HOST_ELFCLASS` | stone は ILP32 なので，mk_elfconfig は `ELFCLASS32` を出す。5.4 の `scripts/mod` はこの値を使わない。木の中の基準との違いはこの 1 行だけとして扱う |

確かめたこと:

| 何を | どう | 結果 |
|---|---|---|
| hcc | 二つの単位を `-c` で訳して結合したもの，二つの `.c` から直に結合したものを kernel32 の上で走らせ，ホストの gcc と glibc の出力と比べる (`sscanf`・`vprintf`・`stdint.h`) | 一致 |
| 依存の記録 | `-Wp,-MMD` の `.d` を gcc のものと比べる | 一致 |
| cc15atcmd | stone の上の hcc が訳した `.o` を，同じ `.i` を素の実行の cc15at で訳したものと比べる | 一致 |
| 補助プログラム | fixdep・mk_elfconfig・modpost (3 単位)・gen_init_cpio を stone の上で Kbuild の命令行のまま組み，Kbuild がホストの gcc で組んだものと同じ入力で走らせて比べる (fixdep の `.cmd`，gen_init_cpio の既定の一覧の cpio，modpost の `vmlinux.o` の `Module.symvers` と診断，mk_elfconfig の `elfconfig.h`) | 一致。`elfconfig.h` は `HOST_ELFCLASS` の 1 行だけ違う |
| 速さ | 上の 7 単位を stone の上で組んで走らせる | 起動を含めて約 1 分 |
| 既存の検査 | `tests/stage019/test.sh` 全体 | 91 件すべて成功 |

### 12.7 kconf1 を stone の上で回す (段 2)

kconf1 は Kconfig の `$(shell,...)` を `popen` で `/bin/sh -c` に渡す (12.5)。stone の上ではその `/bin/sh` を sh6 にする。rv32-stone の allnoconfig は `$(shell,...)` を 34 回呼び，`scripts/` の下の台本 (gcc-version.sh・cc-can-link.sh・tools-support-relr.sh など) を名前で起動する。

**sh6 の第 3 段。**

| 項目 | 決定 |
|---|---|
| 台本の実行 | カーネルは ELF でないファイルの spawn を `ENOEXEC` で断り，`#!` を見ない。sh6 はそのときファイルの先頭 255 バイトを読み，`#!` があればその解釈系と行の残り (1 つの引数) で，無ければ `/bin/sh` で走らせる。ホスト版も execve が `ENOEXEC` のとき `/bin/sh` で走らせる |
| `set -u` | 読み捨てる (`#!/bin/sh -eu` の `-u`) |
| `command` | `-v`・`-p`・`--`。`-v` は組込み・道具・関数の名前ならその名前を，`/` を含む名前なら実行できるときその名前を出す。ほかの名前は PATH で探した経路を出す (12.8)。見つからなければ状態 127。`-v` が無ければ命令を走らせる |
| `env` | `-i` (`-`)・`-u 名前`・`--`・`名前=値`。命令が無ければ環境を出し，あれば変えた環境で走らせる。終われば元の環境に戻す。知らない選択肢は状態 125 |
| `tail` | `-n N`・`-nN`・`-N`・`+N`・`-n +N`・`--`。ファイルか `-` (標準入力) |
| `mktemp` | `-d`・`-q`・`-t`・型紙。既定は `${TMPDIR:-/tmp}/tmp.XXXXXXXXXX`。X は 3 つ以上。ファイルは `O_EXCL`，ディレクトリは 0700 で作り，`EEXIST` なら名前を変えて 100 回まで試す |
| `tr` | 範囲 (`A-Z` など) を展開する |
| `chmod` | ホスト版は 8 進の数の mode を当てる。stone は何もしない (sfs2 に mode は無い) |
| 一時ファイル | stone の上の here-doc・パイプ・コマンド置換の一時ファイルは `/tmp.sh6.<pid>.<番号>`。台本から起動した入れ子の sh6 と名前が重ならない。here-doc のものはつなぎ替えを戻すときに消す |

**kconf1 の root。** `tools/kconf19.sh root <root> <srctree> <CROSS_COMPILE>` が置く。

| 項目 | 決定 |
|---|---|
| 置くもの | sh6 (`/bin/sh`)，hcc (12.6)，ncc の道具 (`/lib/ncc`)，`<CROSS_COMPILE>` の gcc・ld・nm・objcopy・objdump (`/lib/ncc` の道具を起動する台本)，`Kconfig*` のすべてと，それが `$(srctree)/scripts/` で呼ぶ台本，`/kconf1.c`，`/tmp` (mktemp の置き場) |
| 経路 | `<srctree>` と `<CROSS_COMPILE>` はホストと同じ絶対経路に置く。auto.conf.cmd に経路が記録されるため |
| 組む | `/bin/sh /kconf1.sh build` が `/bin/hcc -O2 -std=gnu89` で `/bin/kconf1` を組む |
| 走らせる | `/bin/sh /kconf1.sh run <dir> <目標> [変数=値...]` が `<dir>` で `kconf1 -s --<目標> Kconfig` を走らせる。環境は Kbuild が conf に渡すもののうち Kconfig が参照するもの: ARCH・SRCARCH (riscv)，KERNELVERSION (`<srctree>/Makefile` から)，srctree，CC・LD・NM・OBJCOPY (`<CROSS_COMPILE>` の道具)，HOSTCC・HOSTCXX (上流の既定の gcc・g++)，CC_VERSION_TEXT (`$(CC) --version` の 1 行目) |

**sfs4 の展開。** kernel32 の rename (12.5) は項目の親と名前を書き換えるだけなので，親の索引が子より大きいことがある (kconf1 は一時ファイルを書いてから親を作り，名前を付け替える)。`tools/sfs4.sh` は全項目を読んでから親を辿って経路を組み立てる。

確かめたこと:

| 何を | どう | 結果 |
|---|---|---|
| sh6 | tests/stage019/sh/kconfig.sh (command・台本の実行・env・tail・mktemp・tr の範囲) を dash の出力と比べる | ホスト版・stone の上 (kernel32) とも一致。既存の 5 本も両方で一致 |
| 一時ファイル | sh6 の試験を stone で走らせた後の root を見る | `/tmp.sh6.*` も `/tmp` の下も残らない |
| kconf1 | stone の上で hcc で組み，allnoconfig (`KCONFIG_ALLCONFIG=stage019/rv32-stone.config`)，その `.config` からの syncconfig，`rv32-stone.config` だけを `.config` にした olddefconfig を回し，上流の conf で同じ入力から作ったものと比べる | 3 つの目標とも `.config`・`include/config`・`include/generated` が一致。一時ファイルは残らない |
| 速さ | kconf1 を組み，上の 3 つの目標を続けて回す | 像の作成と展開を含めて約 7 分 |
| 既存の検査 | `tests/stage019/test.sh` 全体 | 100 件すべて成功 |

### 12.8 sed4 と外部の命令の探し方 (段 2)

sed4 は sed3 (stage017) を全文複製した sed の新しい世代である (`stage019/sed4.c`)。stage017 の re2 を libc28 の見出しで訳した `re2_19.o` と組む。

| 項目 | 決定 |
|---|---|
| 選択肢の連結 | `-n`・`-e`・`-f` を 1 語にまとめて書ける (`-ne 台本`・`-nes/a/b/p`・`-nf ファイル`)。`-e`・`-f` の引数は同じ語の残りか，残りが空なら次の語 |
| 区切り文字 | 番地の `/.../` と `s` の正規表現では，角括弧の式 (`[...]`) の中の字を区切りと見ない。式の頭の `^` と `]`，および `[:名:]`・`[=字=]`・`[.字.]` の中の `]` は式の終わりと見ない。`s` の置換の側と `y` は区切り文字で切る |
| 置き場 | stone では `/bin/sed` |

**外部の命令の探し方。** sh6 は，組込みと道具に無く斜線を含まない名前を，環境の PATH の各ディレクトリから探す (POSIX 2.9.1.1。空の項目は今のディレクトリ)。PATH が無ければ，ホスト版は `/usr/bin:/bin`，stone では `/bin` を探す。見つからなければ `<名前>: not found` を出して状態 127。stone のカーネルは名前をそのままファイルとして引くので，sh6 は探した経路を spawn に渡し，argv[0] は名前のままにする。ELF でないファイル (12.7) は探した経路で読ませる。`command -v` は同じ探し方で経路を出す。斜線を含む名前は探さない。

`tools/sed4.sh` が確かめを駆動する。`tools/kb18.sh run` は `KB18_SED` に sed4 のホスト版を与えると，PATH の先頭に置いた sed をそれにする。

確かめたこと:

| 何を | どう | 結果 |
|---|---|---|
| sed4 | tests/stage019/sed の 11 の場合 (Kbuild が呼ぶ形: `-e` の並び・`-ne` と asm-offsets の台本・`$d` とファイル・行末の空白・ksymtab の `EXTERN`，角括弧の中の区切り，選択肢の連結) を GNU sed 4.9 の出力と比べる | ホスト版・stone の上 (kernel32) とも一致。sed3 は 4 つの場合を断る |
| Kbuild の呼出し | 木の中の Kbuild が呼ぶ sed の 12 回を，それぞれ同じ引数と入力で GNU sed と sed4 のホスト版に渡す | 出力と終了状態がすべて一致 |
| Kbuild | mk21・sh6・bc1・sed4 のホスト版で回す | GNU make で回したものと 1,260 個が一致。sed だけが違う mk21・sh6・bc1 のものと木全体 (1,531 個) が一致。sed3 を置くと vmlinux の目標が失敗する |
| PATH | stone の上の sh6 で `command -v sed`，PATH を消した `sed`，`PATH=/nowhere sed`，PATH の先の `#!` の無い台本，`./hello` を走らせる | `/bin/sed` と答える，`/bin` を探す，127，`/bin/sh` で読む，PATH を引かない |
| 既存の検査 | `tests/stage019/test.sh` 全体 | 128 件すべて成功 |

### 12.9 Kbuild の台本が呼ぶ道具 (段 2)

木の中の Kbuild は台本から cut・sha1sum・date・find を呼ぶ。sh6 はこれらを道具として持つ (組込みと同じく PATH を探さない)。

| 呼ぶ所 | 形 |
|---|---|
| scripts/mkcompile_h | `cut -b -64` (UTS_TRUNCATE) |
| scripts/atomic/check-atomics.sh | `echo '' \| sha1sum -` (有無の確かめ) と `sed '$d' 見出し \| sha1sum` |
| usr/gen_initramfs_list.sh | `date -d"$KBUILD_BUILD_TIMESTAMP" +%s` (cpio の時刻) |
| drivers/base/firmware_loader/builtin/Makefile | `find $(obj) -name \*.gen.S` (clean-files) |

| 道具 | 決定 |
|---|---|
| `cut` | `-b`・`-c`・`-f` の並び (`N`・`N-`・`-M`・`N-M` を `,` で並べる)，`-d 字`・`-s`。選択肢の値は同じ語の残りか次の語。`-c` は `-b` と同じ (字を 1 バイトと見る)。ファイルか `-` (標準入力)。並びが無いか読めなければ状態 1 |
| `sha1sum` | FIPS 180-4 の SHA-1。ファイルか `-`，無ければ標準入力。`<40 桁の 16 進>  <名前>` を出し，標準入力の名前は `-`。開けないファイルがあれば状態 1 |
| `date` | `-d 文字列`・`-d文字列`・`--date=文字列` と `+書式`。`-u` は読み捨てる。時刻の帯は UTC だけ。文字列は `@秒`，date の既定の出力の形 (`[曜日] 月名 日 時:分[:秒] [UTC\|GMT] 年`)，`年-月-日 [時:分[:秒]] [UTC\|GMT\|Z]`。書式は `%s %Y %y %m %d %e %H %M %S %j %u %w %a %b %F %T %%`，既定は `%a %b %e %H:%M:%S UTC %Y`。今の時刻は読まないので `-d` が無ければ状態 1。読めない文字列は状態 1。stone の long は 32 bit なので秒は 1901-12-13 20:45:52 から 2038-01-19 03:14:07 まで |
| `find` | 経路 (無ければ `.`) と，左から AND で結ぶ `-name 型`・`-type d\|f\|l`・`-print`，および `-maxdepth N`・`-mindepth N`。`-print` が無ければ真になった経路を出す。型は経路展開と同じ照合。ディレクトリの中は readdir の順に辿る。無い経路は状態 1 |
| stone の確かめの root | `tools/sh6.sh stone` は sed4 を `/bin/sed` に置く |

確かめたこと:

| 何を | どう | 結果 |
|---|---|---|
| 道具 | tests/stage019/sh/kbtools.sh (上の 4 つの呼ぶ形，SHA-1 の詰め物の境目の 55・56・64 バイトと 1000 バイト，閏日・1970 年より前・2038 年の境，find の各主) を dash と GNU coreutils 9.4・findutils 4.9 の出力と比べる | ホスト版・stone の上 (kernel32) とも一致。既存の 6 本も両方で一致 |
| check-atomics.sh | 木の 3 つの生成された見出しの末尾の和を，ホスト版の sh6 の sha1sum で確かめる | 警告なし (和が一致) |
| Kbuild | mk21・sh6・bc1 と，mk21・sh6・bc1・sed4 のホスト版で回す。sh6 の道具が上の 3 つの台本の呼出しを受ける | GNU make で回したものと 1,260 個が一致。木全体 (1,531 個) も 12.8 と同じく一致 |
| 既存の検査 | `tests/stage019/test.sh` 全体 | 130 件すべて成功 |

### 12.10 補助プログラムを stone で組む (段 3)

木の中の Kbuild を stone の上で設定から回し，上流の補助プログラム (fixdep・mk_elfconfig・modpost・gen_crc32table・gen_init_cpio) を上流の Makefile どおりに HOSTCC で組んで使う。`tools/kb19.sh` が基準の組立，stone の root の用意，実行，比較を受け持つ。

| 項目 | 決定 |
|---|---|
| 目標 | `lib/crc32.o` と `usr/initramfs_data.o`。前段 (prepare) と scripts を経て 5 つの補助プログラムを組み，その出力 (`lib/crc32table.h`・`scripts/mod/elfconfig.h`・initramfs の cpio・fixdep が書く依存の記録) を使う所まで進む。`make usr/` だけでは gen_init_cpio を組まない |
| 基準 | `kb19.sh ref <木>`: ホストの GNU make・gcc (HOSTCC)・上流の conf と，ホスト版の ncc (`KB18_NCC`) で，木の中に allnoconfig (`KCONFIG_ALLCONFIG=stage019/rv32-stone.config`，`CONFIG_DTC=`) から組む |
| stone の root | `kb19.sh root <root> <木>`: `kconf19.sh` の root (sh6・hcc・ncc の道具・kconf1) に，mk21 を `/bin/make`，bc1 を `/bin/bc`，sed4 を `/bin/sed`，hcc を `/bin/gcc` に置く (HOSTCC は gcc のまま)。木は基準と同じ絶対経路に置き，CROSS_COMPILE の gcc と ar は `/lib/ncc` の ncc と nar1 を起動する台本にする。処理系の資料 (`stage019/predef-rv32-gcc46.h`・`stage019/include`) も基準と同じ経路に置く |
| 写す木のファイル | `stage019/kb19-helpers.files` の 2,140 個。基準の組立が開いたファイルと，読んだディレクトリの直下の通常ファイルである。一覧はホストの strace (`-ff`) で基準の組立を追って取った |
| stone の上の手順 | kconf1 を組み，`kconf1.sh run <木> allnoconfig` と `syncconfig` (`srctree=.`) の後，`env -i PATH=/bin HOME=/` と `KBUILD_BUILD_TIMESTAMP`・`KBUILD_BUILD_USER`・`KBUILD_BUILD_HOST` を固定して `make -k ARCH=riscv CROSS_COMPILE=<木>/kb18/bin/riscv32-stone- CONFIG_DTC= V=1 <目標>` |
| 比べ方 | `kb19.sh cmp <木> <取り出した木>`: 生成物 (上流の木に無いファイル。`kb18/` を除く) の名前の一覧と中身を比べる。補助プログラムの実行形式・その `.o`・`.cmd` は比べない (ホストは gcc，stone は hcc で組む)。`scripts/mod/elfconfig.h` は `HOST_ELFCLASS` の行を除いて比べる (ホストは 64 ビット，stone は 32 ビットの ELF)。`scripts/kconfig/` の下は kconf1 が置き換えるので名前の一覧から除く |
| mk21 の `$(MAKE)` | `argv[0]` に `/` が無ければ `argv[0]` のまま，あれば実行形式の絶対経路にする (GNU make と同じ)。外部の命令と `$(SHELL)` は PATH から探す (既定は host が `/usr/bin:/bin`，stone が `/bin`) |
| sh6 の `exec` | `VAR=値 exec 命令` の代入はシェルに残り，命令の環境へも輸出する。命令の無い `exec` では輸出しない (dash と同じ) |
| kernel32 の入れ子 | spawn の入れ子を 16 段までにする。深さごとの表 (`pidof`・`sbase`・時間) と記述の表 (`NOD` = 3 × 16) も合わせる。Kbuild の checksyscalls.sh は sh2・sh・make・sh・make・sh・台本・gcc の台本・ncc・npp1 と 9 段を超えて入れ子にする |

確かめたこと:

| 何を | どう | 結果 |
|---|---|---|
| 補助プログラム | `kb19.sh run` で stone の上 (kernel32) に組み，`kb19.sh cmp` で基準と比べる | kconf1・allnoconfig・syncconfig・make がどれも状態 0。生成物 263 個が一致し，名前の一覧も一致する (一時ファイルが残らない)。比べないものは補助プログラムとその記録の 16 個。QEMU の上で約 9 分 |
| mk21 | tests/stage019/mk/name.mk を stone の上で `/bin/sh -c 'make ...'` として走らせ，GNU make の出力と比べる | 一致 |
| sh6 | tests/stage019/sh/recipe.sh に `exec` の前の代入の 2 例を足し，dash の出力と比べる | ホスト版・stone の上 (kernel32) とも一致 |
| 既存の検査 | `tests/stage019/test.sh` 全体 (kernel32・sh6・mk21 を変えたため) | 134 件すべて成功 |

### 12.11 npp1 を速くする (段 4 の前)

stone の上の npp1 の時間は，libc27 の `fread` が 1 バイトごとに `read` を呼ぶことと，緩衝の無い FILE へ字句ごとに書くことが大半を占める。npp1 と libc27 を次のように変える。出力は変えない。

| 項目 | 決定 |
|---|---|
| libc27 の `fread` | 押し戻した 1 バイトを先に渡し，残りを `read` でまとめて読む。`read` が少なく返せば尽きるか求めた量に達するまで繰り返す |
| 出力 | npp1 の中に 64 KiB の緩衝を持ち，溢れた時と終わりと誤りで止まる時に `fwrite` で書く |
| `#include` の探索 | 試した経路の有無を名前の表に覚え，同じ経路を 2 度開かない。include guard と `#pragma once` の記録も経路の名前に持つ |
| 隠し集合 | 同じ (残り，要素) の節を 1 つにまとめ，和の結果を組ごとの表に残す。空の集合との和は相手をそのまま返す |
| 字句 | 継続の無い 1 文字の先読みと読み進めを先に処理する。継続を含まない識別子は読み込んだ領域から直に名前の表へ引く。区切り子は先頭の文字が合うものだけ試す。注釈の中は `*` と `\` のほかを読み飛ばす |
| 読み飛ばす枝 | asm でない時，行の頭が `#` でない行は字句に分けずに行末まで飛ばす。注釈と文字列・文字の定数の中は見て進む |
| 記憶域 | 4 KiB までの級の新しい塊は 256 KiB の領域から切り出す |

確かめたこと:

| 何を | どう | 結果 |
|---|---|---|
| 出力 | `tests/stage019/test.sh` が残す Kbuild の 393 個の npp1 の命令行を，改修前と改修後のホスト版で走らせて比べる | `.i`・`.d`・誤りの出力・終了状態がすべて一致 |
| stone の上の出力 | `init/main.c` を stone の上 (kernel32) で前処理し，ホスト版と比べる | `.i`・`.d` (処理系の前定義の経路を除く) とも一致 |
| 速さ | 同じ root で何もしない起動を引いて測る (kernel32) | `init/main.c` の前処理が約 74 秒から約 10 秒。前処理済みの 1.95 MB の `.i` を読んで書くだけで約 32 秒から約 6 秒。ncc で `init/main.o` まで組むと約 106 秒から約 36 秒で，386 単位では約 4 時間になる |
| 既存の検査 | `tests/stage019/test.sh` | 134 件すべて成功 |

未決: ncc1・nas1・nld1 (stage018。libc26 とリンク) も入力を `getc` で 1 バイトずつ読む。`init/main.o` の約 36 秒のうち前処理を除く約 26 秒がこれらの時間で，段 4 の時間を見て直すかを決める。

### 12.12 Kbuild 全体を stone で組む (段 4)

木の中の Kbuild を stone の上で設定から回し，`vmlinux` と `Image` まで組む。手順は段 3 (12.10) と同じで，`KB19_ALL=1` の時の `tools/kb19.sh` が受け持つ。

| 項目 | 決定 |
|---|---|
| 目標 | `vmlinux` と `Image` |
| 基準 | `KB19_ALL=1 kb19.sh ref <木>`。段 3 と同じ道具で目標だけを変える |
| 写す木のファイル | `stage019/kb19-all.files` の 3,425 個 (約 26 MB)。ホスト版の mk21・sh6・bc1・sed4・ncc で木の中に同じ目標を組む様子を strace (`-f`) で追い，開いたか有ることを確かめた上流のファイルと，中を読んだディレクトリ (木の頭・`arch/riscv/configs`・`drivers/base/firmware_loader/builtin`) の直下の通常ファイルに，`stage019/kb19-helpers.files` を合わせたもの |
| sfs の像 | 512 MiB (kernel32 の窓の大きさ。`OS18_IMGSIZE`)。組立は合わせて 2 GB ほどを書き，ファイルへは約 450 MB を書く。項目の数は root の項目に 4,096 を足す |
| kernel32 の詰め直し | ファイルを伸ばす時にカーソルから窓の終わりまでに空きが無ければ，使っている項目の中身を置き場の順に表の直後から詰めて置き直し，カーソルを詰めた後ろへ動かしてから伸ばし直す。並べ替えの作業域は spawn の保存域の上端に取り (項目ごとに 4 バイト)，それも取れなければ従来どおり空きが無いとして返す。消したファイルと動かしたファイルの元の場所はこの時に取り戻す |
| spawn の入れ子 | kernel32 が重ねられる spawn を 32 段とする。Kbuild の一番深いディレクトリ (`drivers/video/fbdev/omap2/omapfb/displays`) では make と sh が 7 段ずつ重なり，sh2 と go.sh を合わせて 16 段を超える。32 段を超える spawn は起動できず，sh には `not found` (127) として返る |
| 時間 | QEMU の上で 6 時間ほど (kconf1 から `Image` まで)。`KB19_ALL=1` の時の `kb19.sh run` は時間切れを 12 時間 (`STONE_QEMU_TIMEOUT` の既定を 43200) とする。`tests/stage019/test.sh` は `STAGE019_KBUILD_ALL=1` の時だけこの段を回す |
| 比べ方 | `KB19_ALL=1 kb19.sh cmp` (12.10 と同じ。`vmlinux`・`Image`・`System.map` を含む生成物すべての名前と中身)。`KB18_INTREE=1 kb18.sh cmp`・`kb18.sh tree` も回し，違ってよいのは写さない上流のファイル，kconf1 が受け持つ `scripts/kconfig/` の生成物，hcc で組む補助プログラムとその `.o`・`elfconfig.h` だけとする |

確かめたこと:

| 何を | どう | 結果 |
|---|---|---|
| 詰め直し | tests/stage019/sh/pack-stone.sh を 16 MiB の像の上の sh6 で走らせる。合わせて 80 MiB ほどを書いては消し，伸ばし続けるファイルと途中で作るファイルを残す | 残したファイルの sha1sum と取り出した中身がホストで作ったものと一致し，消したファイルは残らない |
| spawn の入れ子 | tests/stage019/sh/nest-stone.sh で sh6 から sh6 を 30 段と 31 段重ねる (31 段では sh2 と go.sh の分を合わせて 32 段を超える) | 30 段は底まで届いてすべて 0 で戻り，31 段目は `not found` (127) を返し，残りは 0 で戻る |
| ホスト版の道具 | 写す木のファイルを決めるための組立 (mk21・sh6・bc1・sed4・ncc のホスト版) を基準と `kb18.sh cmp` で比べる | 1,248 個がすべて一致 |
| Kbuild 全体 | `KB19_ALL=1 kb19.sh run` で stone の上 (kernel32) に組み，`KB19_ALL=1 kb19.sh cmp` で基準と比べる | kconf1・allnoconfig・syncconfig・make が状態 0 で終わり，生成物 1,461 個の名前と中身が一致する (`vmlinux`・`Image`・`System.map` はバイト単位で一致)。除いたのは補助プログラムとその記録の 16 個 |
| Kbuild 全体 (`kb18.sh cmp`) | `KB18_INTREE=1 kb18.sh cmp <基準の木> <stone の木>` | 1,248 個のうち 1,215 個が一致し，33 個が違う。違う 3 個は hcc で組む modpost の `.o` (`scripts/mod/` の file2alias・modpost・sumversion)，stone の木に無い 30 個は kconf1 が受け持つ `scripts/kconfig/` の記録 17 個と，写さない他の arch の上流の `.lds` 13 個 |
| Kbuild 全体 (`kb18.sh tree`) | `KB18_INTREE=1 kb18.sh tree <基準の木> <stone の木>` | stone の木に余分な名前は無い。無い名前は写さない上流のファイルと `scripts/kconfig/` の生成物で，記号リンク 35 本もここに入る。両方にあるファイルで中身が違うのは補助プログラム 5 本 (fixdep・mk_elfconfig・modpost・gen_crc32table・gen_init_cpio)，modpost の `.o` 3 個と `elfconfig.h` の 9 個 |
| 既存の検査 | `tests/stage019/test.sh` 全体 | 138 件がすべて成功する (Kbuild 全体の節は `STAGE019_KBUILD_ALL=1` でないので回さない) |

## 13. S6: stone で組んだ Linux を起動する (2026-12-25)

stone の上で組んだ `Image` を，同じく stone の上で組んだ SBI・init・initramfs で QEMU virt (rv32) に起動し，initramfs の init が syscall を確かめて電源を切る所まで通す (1 章の完了条件 2)。`tools/boot19.sh` が stone の上の組立，ホストの組立との比較，起動を受け持つ。

| 項目 | 決定 |
|---|---|
| カーネル | `KB19_ALL=1 kb19.sh run` が stone の上で組んだ `arch/riscv/boot/Image` (12.12) |
| SBI と init | Stage 18 の sbi1 (`stage018/sbi1s.s`・`sbi1.c`) と init1 (`init1s.s`・`init1.c`・`init1.lds`) をそのまま使う。stone の上 (kernel32) で npp1 (`-E -P -undef -nostdinc -x c`。処理系の前定義を与えない)・ncc1・nas1・nld1 で組む。組み方は `tools/boot18.sh build` のホストの組立と同じで，前処理だけがホストの cpp から npp1 に替わる |
| initramfs | stone の上の Kbuild が hcc で組んだ `usr/gen_init_cpio` で，`/dev`・`/dev/console`・`/init` の 3 項の一覧から作る。`-t 0` を与え，ディレクトリと装置の項の時刻を 0 にする (ファイルの項には init の更新時刻が入る)。`CONFIG_INITRAMFS_SOURCE` は空のままとし，`-initrd` で渡す |
| stone の root | sh6 を `/bin/sh`，npp1・ncc1・nas1・nld1 を `/lib/ncc`，gen_init_cpio を `/bin/gen_init_cpio` に置き，ソースと一覧を `/src` に置く。出力は `/boot19` に書き，各段の終了状態を `/boot19/status` に残す |
| 比べ方 | `boot19.sh cmp <ホストの木> <作業>`: SBI と init (`.s`・ELF) をホストの組立とバイト単位で比べる。initramfs は，ホストの木の gen_init_cpio (ホストの gcc で組んだもの) に同じ一覧と stone で組んだ init を渡して作ったものと比べる。init の更新時刻は sfs から取り出す時に戻してあるものを使う |
| 起動の形 | `boot18.sh run` と同じ。`qemu-system-riscv32 -M virt -m 128M -smp 1 -bios <SBI> -kernel <Image> -initrd <cpio> -append "earlycon=sbi console=hvc0 rdinit=/init"`。init は syscall を 8 つ確かめて `reboot(POWER_OFF)` を呼び，SBI の shutdown が test finisher に書いて QEMU が終了コード 0 で止まる |
| 起動の判定 | QEMU の終了コードが 0 で，console に `Linux version 5.4.302`，`Run /init as init process`，`init: ok` の 8 行，`stone sbi: shutdown` があり，`init: FAIL` が無いこと |
| 検査 | `tests/stage019/test.sh` は補助プログラムの節 (12.10) の木で SBI・init・initramfs を組んで比べる。起動は Kbuild 全体の節と同じく `STAGE019_KBUILD_ALL=1` の時だけ回す |

確かめたこと:

| 何を | どう | 結果 |
|---|---|---|
| SBI・init・initramfs | 補助プログラムの段の木 (12.10) の gen_init_cpio で `boot19.sh build` を stone の上 (kernel32) で回し，`boot19.sh cmp` でホストの組立と比べる | 7 段がどれも状態 0。`sbi1.o.s`・`init1.o.s`・`sbi1.elf`・`init`・`initramfs.cpio` がバイト単位で一致する (`.o` も一致する。`.i` は行頭の空白だけが違う)。root の用意から取り出しまで約 6 秒 |
| 部品だけの起動 | 上の SBI と initramfs で，ホストで組んだ基準 (`KB19_ALL=1 kb19.sh ref`) の `Image` を `boot19.sh run` で起動する | QEMU が終了コード 0 で止まり，init の 8 つの確かめが通る |
| Kbuild 全体 | `KB19_ALL=1 kb19.sh run` で stone の上 (kernel32) に組み直し，`KB19_ALL=1 kb19.sh cmp` で基準と比べる | kconf1・allnoconfig・syncconfig・make が状態 0。生成物 1,461 個の名前と中身が一致し，`Image` はバイト単位で一致する。QEMU の上で約 4 時間 50 分 |
| SBI・init・initramfs (Kbuild 全体の木) | 上の木の gen_init_cpio で `boot19.sh build` と `boot19.sh cmp` を回す | 7 段がどれも状態 0。5 つがホストの組立とバイト単位で一致する |
| 起動 | 上の `Image` を，上の SBI と initramfs で `boot19.sh run` で起動する | QEMU が終了コード 0 で止まる。console に `Linux version 5.4.302 (stone@stone) (gcc version 4.6.4 (stone))`，`Run /init as init process`，init の 8 つの `init: ok`，`reboot: Power down`，`stone sbi: shutdown` が出る |
| 既存の検査 | `tests/stage019/test.sh` 全体 | 141 件がすべて成功する (Kbuild 全体と起動の節は `STAGE019_KBUILD_ALL=1` でないので回さない) |

以上で 1 章の完了条件 1・2 を満たす。
