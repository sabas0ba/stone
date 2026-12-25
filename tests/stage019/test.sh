#!/bin/bash
# Stage 19 の検査。設計は docs/stage019-linux.md。
#
# S1 (前処理器 npp1。同 8 章) で見るのは
#
#   1. cc15as で組んだ npp1 が stone の OS の上で走ること
#   2. C の規格の例 (C99 6.10.3.5 の例 3・4・5・7) が，規格に書かれた結果になること
#   3. Linux が使う GNU の拡張 (, ## __VA_ARGS__・名前付きの可変長・_Pragma・
#      __COUNTER__・#include_next・include guard・#if の符号無しの算術) と
#      assembler-with-cpp の扱いが期待どおりであること
#   4. 依存の記録 (-MMD) が GCC と同じ形であること
#   5. Kbuild を npp1 で回した出力が，ホストの cpp で回した出力と一致すること
#      (.o・.a・vmlinux・Image・設定・依存の記録 .cmd)
#   6. stone の OS の上の npp1 が，Linux の C・.S・リンカ台本・asm-offsets で，
#      ホストの cc で組んだ npp1 と同じ .i と .d を出すこと
#
# S2 (ドライバ ncc と kernel30。同 9 章) で見るのは
#
#   7. Kbuild を ncc で回した出力が，ホストの cpp で回した出力と一致すること
#   8. stone の OS (kernel30) の上で，ncc が Kbuild の gcc の命令行のまま
#      .c・.S・-S・結合 (-shared) を組み，ホストの ncc と同じ出力と依存の記録
#      を出すこと
#   9. kernel30 が 64 語を超える引数を子に渡せること (kernel29 は E2BIG)
#
# S3 (mk21。同 10 章) で見るのは
#
#  10. Kbuild を GNU make の代わりに mk21 で回した出力が GNU make のものと一致し，
#      2 度目に走る命令の列も行ごとに一致すること
#  11. 小さな記述 (tests/stage019/mk) を stone の上の mk21 で走らせた出力が，
#      GNU make で作った期待と一致すること
#  12. mk21 が輸出した変数が，kernel32 と libc28 により sh6 ($(SHELL) -c) を経て
#      子の mk21 の環境に届くこと
#
# S4 (sh6。同 11 章) で見るのは
#
#  13. sh6 の -c と環境 (export・unset・前置の代入・子への受け渡し) が，ホストの
#      dash と同じ振舞いをすること。ホスト版と stone の上の sh6 の両方で見る
#  14. リダイレクトと出力の受け渡し (子と孫への出力の継承・>>・2>&1・>&2・群・
#      命令置換) が dash と同じであること。stone の上では kernel32 の開いた
#      ファイルの記述の表と spawn4 を経る (同 11.5 節)
#  15. レシピと scripts/*.sh が使う構文 ($$・trap・kill・set -e・return・.・
#      exec・( ) の分離・printf・cmp・getconf・${x+}/${x-} 等・here-doc) が
#      dash と同じであり，引数・語・関数・変数が固定の表の上限を超えても
#      動くこと (同 11.7 節)
#  16. bc1 が Kbuild の `echo HZ | bc -q kernel/time/timeconst.bc` で GNU bc と
#      同じ timeconst.h を出し，多倍長の算術・構文・read()・標準入力・実行時の
#      誤りで GNU bc と同じ標準出力を出すこと (同 11.8 節)。ホスト版と stone
#      の上の bc1 の両方で見る。timeconst は Linux のソースが無ければ飛ばす
#  17. Kbuild のレシピと台本を mk21・sh6・bc1 のホスト版で回した出力が GNU make の
#      ものと一致し，mk21 とホストの sh で回したものと木全体 (一時のディレクトリの
#      片づけと source の記号リンクを含む) が一致すること。台本が使う道具と組込み
#      (head・cat・expr・rm -r・ln・read・sort -n・set -x) が dash と同じであり，
#      stone の上ではディレクトリへ向けた ln -s が誤りになること (同 11.9 節)
#
# S5 (stone の上の Kbuild。同 12 章) で見るのは
#
#  18. libc29 の getopt・strndup・strsep・perror・S_IF*・stdbool.h・elf.h・
#      netinet/in.h・rename・popen・pclose・mmap が，cc15at で訳した検査の
#      プログラムを kernel32 の上で走らせて，ホストの glibc と同じ結果を出す
#      こと。rename は kernel32 の rename (507) による
#  19. stone の上の hcc が Kbuild の HOSTCC の命令行 (-Wp,-MMD・-c・.o の結合・
#      .c からの直の結合・-E・C++ の確かめ) のまま組み，組んだプログラムが
#      ホストの glibc と同じ結果を出すこと。依存の記録が gcc と同じ形であること。
#      OS のコマンドにした cc15at が素の実行の cc15at と同じ .o を出すこと。
#      結合の誤りを標準エラーに出し，出力を残さないこと
#  20. hcc が stone の上で Linux の補助プログラム (fixdep・mk_elfconfig・modpost・
#      gen_init_cpio) を組み，その出力が Kbuild がホストの gcc で組んだものと
#      同じであること。elfconfig.h の HOST_ELFCLASS だけは stone が ILP32 なので
#      ELFCLASS32 になる。5 の Kbuild の生成物を使うので，5 を飛ばせば飛ばす
#  21. hcc が stone の上で kconf1 を組み，kconf1 が Kbuild の渡す環境のまま
#      allnoconfig・syncconfig・olddefconfig を回して，上流の conf と同じ
#      .config・include/config・include/generated を出すこと。Kconfig の $(shell)
#      が一時ファイルを残さないこと。5 の ncc の道具を CC に使うので，5 を飛ばせば
#      飛ばす
#  22. sed4 が Kbuild の呼ぶ形 (-e の並び・-ne の連結・asm-offsets の台本・
#      正規表現の角括弧の中の区切り文字・$d とファイル・-f) で GNU sed と同じ
#      出力を出すこと。ホスト版と stone の上の sed4 の両方で見る。stone の上の
#      sh6 が斜線を含まない名前を PATH から探し (PATH が無ければ /bin)，
#      見つからなければ 127 を返すこと。Kbuild を mk21・sh6・bc1・sed4 の
#      ホスト版で回した出力が GNU make のものと一致し，sed だけが違う 17 の
#      ものと木全体が一致すること
#  23. sh6 の道具の cut・sha1sum・date・find が Kbuild の台本の呼ぶ形
#      (mkcompile_h の cut -b -64・check-atomics.sh の sha1sum・
#      gen_initramfs_list.sh の date -d・firmware_loader の find -name) で
#      dash と GNU coreutils・findutils と同じ出力を出すこと。ホスト版と stone
#      の上の sh6 の両方で見る (13 の節。同 12.9 節)
#  24. kernel32 が sfs の窓の空きが尽きた時に使っている領域を詰め直し，
#      像の大きさを超える量を書いては消しても，残したファイルの中身が
#      変わらないこと (同 12.12 節)
#  25. stone の上で mk21・sh6・hcc・ncc が木の中に vmlinux と Image を組み，
#      生成物の名前と中身がホストの GNU make・gcc・ncc で組んだ基準と一致する
#      こと。数時間かかるので STAGE019_KBUILD_ALL=1 の時だけ回す (同 12.12 節)
#
# S6 (起動。同 13 章) で見るのは
#
#  26. stone の上の npp1・ncc1・nas1・nld1 が SBI (sbi1) と init (init1) を組み，
#      Kbuild が stone の上で hcc で組んだ gen_init_cpio が initramfs を作り，
#      SBI と init がホストの組立 (tools/boot18.sh build) とバイト単位で一致し，
#      initramfs がホストの gen_init_cpio で同じ一覧から作ったものと一致する
#      こと。補助プログラムの節 (同 12.10 節) の木を使う
#  27. 25 で stone の上で組んだ Image を，25 の木の gen_init_cpio を使って 26 と
#      同じく組んで比べた SBI と initramfs で QEMU virt (rv32) に起動し，init が
#      syscall の確かめを 8 つ通して電源を切り，QEMU が終了コード 0 で止まる
#      こと。25 と同じく STAGE019_KBUILD_ALL=1 の時だけ回す
#
# 2〜4 の期待は手で書いた (2 は規格の文面，3・4 はホストの gcc で一度確かめた)。
# 比べる時は，空白の量に意味の無いもの (2) は空白を除き，空白の位置を見るもの
# (3・4) は行の中の空白の量だけ詰める。
# 5〜8 は Linux のソースと flex (tools/kconfref.sh flex) が要るので，無ければ
# 飛ばし，飛ばしたことを出す。
set -u

repo_root=$(CDPATH='' cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$repo_root"
. tests/lib.sh
out=tmp/s19t
rm -rf "$out"
mkdir -p "$out"
pp=tests/stage019/pp
HOSTCC=${HOSTCC:-gcc}

ensure_build stage019

section "npp1: stone の OS の上で走る (docs/stage019-linux.md 8 章)"

[ "$(od -An -c -N 4 tmp/build/npp1 | tr -d ' ')" = '177ELF' ]
report $? "build: npp1 が OS の実行形式 (ELF) として組まれている"

root="$out/pp/root"
mkdir -p "$root"
cp tmp/build/npp1 "$root/"
cp -R "$pp"/. "$root/"
{
    for t in ex3 ex4 ex5 ex7; do
        echo "npp1 -P -o $t.i $t.c"
        echo "echo \"rc $t \$?\""
    done
    echo 'npp1 -P -Iinc1 -Iinc2 -o gnu.i gnu.c'
    echo 'echo "rc gnu $?"'
    echo 'npp1 -P -o asm.i asm.S'
    echo 'echo "rc asm $?"'
    echo 'npp1 -P -isystem sys -include pre.h -MMD dep.d -MT dep.o -o dep.i dep.c'
    echo 'echo "rc dep $?"'
    # 誤り: 閉じない #if・## が字句を作らない (C)・無いファイル
    printf '#if 1\nx\n' > "$root/bad_if.c"
    printf '#define c(a, b) a ## b\nc(+, /)\n' > "$root/bad_paste.c"
    printf '#include "no_such.h"\n' > "$root/bad_inc.c"
    for b in bad_if bad_paste bad_inc; do
        echo "npp1 -P -o $b.i $b.c"
        echo "echo \"rc $b \$?\""
    done
} > "$root/go.sh"
sh tools/os18.sh run "$root" "$out/pp/out"
for t in ex3 ex4 ex5 ex7 gnu asm dep bad_if bad_paste bad_inc; do
    rc=$(sed -n "s/^rc $t //p" "$out/pp/out.console")
    eval "rc_$t=\${rc:-none}"
done
[ "$rc_ex3" = 0 ] && [ "$rc_gnu" = 0 ] && [ "$rc_asm" = 0 ] && [ "$rc_dep" = 0 ]
report $? "run: npp1 が stone の上で前処理を終える"

section "npp1: C の規格の例 (C99 6.10.3.5)"

strip_ws() { tr -d ' \t\n'; }
squeeze() { tr -s ' \t' '  ' | sed 's/^ //; s/ $//'; }

for t in ex3 ex4 ex5 ex7; do
    [ "$(eval echo "\$rc_$t")" = 0 ] \
        && [ "$(strip_ws < "$out/pp/out/$t.i")" = "$(strip_ws < "$pp/$t.expect")" ]
    case "$t" in
    ex3) what="例 3 (再走査・# と ## と空の実引数)" ;;
    ex4) what="例 4 (文字列化・#include の名前をマクロで作る)" ;;
    ex5) what="例 5 (## と配置用の字句)" ;;
    ex7) what="例 7 (__VA_ARGS__)" ;;
    esac
    report $? "std: $what"
done

section "npp1: GNU の拡張・assembler-with-cpp・依存の記録"

squeeze < "$out/pp/out/gnu.i" | diff "$pp/gnu.expect" - > "$out/gnu.diff"
report $? "gnu: , ## __VA_ARGS__・args...・_Pragma の展開・__COUNTER__・#if・include guard・#include_next・展開の境の空白"
# 行の頭の空白も GCC と同じに出るかを見るので，頭は除かない
tr -s ' \t' '  ' < "$out/pp/out/asm.i" | sed 's/ $//' | diff "$pp/asm.expect" - > "$out/asm.diff"
report $? "asm: # の注釈の行を残す・閉じない ' を通す・字句にならない ## を 2 つの字句のまま並べる"
cmp -s "$pp/dep.expect" "$out/pp/out/dep.d"
report $? "dep: -MMD の記録 (-include の順・処理系の階層を除く・書かれた名前で見分ける)"
for b in bad_if bad_paste bad_inc; do
    [ "$(eval echo "\$rc_$b")" != 0 ] && [ "$(eval echo "\$rc_$b")" != none ]
    report $? "bad: $b.c を誤りとして止める"
done

section "npp1: Kbuild をホストの cpp で回した出力と一致する (docs/stage019-linux.md 8 章)"

linux=docs/external/linux54
if [ -f "$linux/Makefile" ] && [ -x tmp/kconfref/flex/src/flex ] && command -v "$HOSTCC" > /dev/null 2>&1; then
    sh tools/ncc18.sh host > /dev/null 2>&1
    mkdir -p "$out/log"
    sh tools/ncc19.sh host > /dev/null 2>&1
    report $? "host: npp1 と ncc をホストの cc で組む (C89 で警告無し)"
    cfg="KCONFIG_ALLCONFIG=$repo_root/stage019/rv32-stone.config"
    rm -rf "$out/kb-ref" "$out/kb-npp" "$out/kb-ncc"
    sh tools/kb18.sh run "$out/kb-ref" allnoconfig "$cfg" > "$out/kb-ref.log" 2>&1 &
    ref_pid=$!
    KB18_NCC="$repo_root/tmp/npp1/ncc" \
        sh tools/kb18.sh run "$out/kb-ncc" allnoconfig "$cfg" > "$out/kb-ncc.log" 2>&1 &
    ncc_pid=$!
    KB18_NPP="$repo_root/tmp/npp1/npp1" KB18_NPP_LOG="$repo_root/$out/log" \
        sh tools/kb18.sh run "$out/kb-npp" allnoconfig "$cfg" > "$out/kb-npp.log" 2>&1
    r1=$?
    wait "$ref_pid"
    r2=$?
    wait "$ncc_pid"
    r3=$?
    [ $r1 -eq 0 ] && [ $r2 -eq 0 ]
    report $? "kbuild: npp1 とホストの cpp の両方で vmlinux と Image まで組む"
    sh tools/kb18.sh cmp "$out/kb-ref" "$out/kb-npp" > "$out/kb-cmp.log" 2>&1
    r=$?
    tail -n 1 "$out/kb-cmp.log"
    report $r "kbuild: 生成物と依存の記録 (.cmd) がすべて一致する"

    section "npp1: stone の上で Linux の前処理がホスト版と一致する"

    units="mm/highmem.o kernel/exit.o arch/riscv/kernel/head.o arch/riscv/kernel/vmlinux.lds arch/riscv/kernel/asm-offsets.s"
    # shellcheck disable=SC2086
    sh tools/npp19.sh stone "$out/log" "$out/stone" $units > "$out/stone.tsv" 2> "$out/stone.err"
    for u in $units; do
        grep -q "^$u	same\$" "$out/stone.tsv"
        report $? "stone: $u の .i と .d がホストの npp1 と一致する"
    done

    section "ncc: Kbuild をドライバ ncc で回した出力が一致する (docs/stage019-linux.md 9 章)"

    [ $r3 -eq 0 ]
    report $? "kbuild: ncc を gcc として vmlinux と Image まで組む"
    sh tools/kb18.sh cmp "$out/kb-ref" "$out/kb-ncc" > "$out/kb-cmp-ncc.log" 2>&1
    r=$?
    tail -n 1 "$out/kb-cmp-ncc.log"
    report $r "kbuild: ホストの cpp で回したものと生成物と依存の記録 (.cmd) がすべて一致する"
    left=$(find "$out/kb-ncc" -name '*.ncc.[is]' -o -name 'ncc-tmp-*' | wc -l)
    [ "$left" -eq 0 ]
    report $? "kbuild: ncc の中間ファイルが残らない"

    section "ncc: stone の上で Kbuild の gcc の命令行のまま組める (kernel30)"

    nunits="mm/highmem.o arch/riscv/kernel/head.o arch/riscv/kernel/asm-offsets.s arch/riscv/kernel/vdso/vdso.so.dbg"
    # shellcheck disable=SC2086
    sh tools/ncc19.sh stone "$out/kb-ncc" "$out/nstone" $nunits > "$out/nstone.tsv" 2> "$out/nstone.err"
    for u in $nunits; do
        case "$u" in
        *.o) what=".c を -c で組む" ;;
        *.s) what=".c を -S で訳す" ;;
        *) what="-shared -s で結合する" ;;
        esac
        case "$u" in
        */head.o) what=".S を -c で組む" ;;
        esac
        grep -q "^$u	same\$" "$out/nstone.tsv"
        report $? "stone: $u ($what) の出力と依存の記録がホストの ncc と一致する"
    done

    section "mk21: Kbuild を GNU make の代わりに回して一致する (docs/stage019-linux.md 10 章)"

    sh tools/mk21.sh host > /dev/null 2>&1
    report $? "host: mk21 をホストの cc で組む (C89 で警告無し)"
    rm -rf "$out/kb-mk"
    KB18_MAKE="$repo_root/tmp/mk21/mk21" KB18_NCC="$repo_root/tmp/npp1/ncc" \
        sh tools/kb18.sh run "$out/kb-mk" allnoconfig "$cfg" > "$out/kb-mk.log" 2>&1
    report $? "kbuild: mk21 で設定と vmlinux・Image まで組む"
    sh tools/kb18.sh cmp "$out/kb-ref" "$out/kb-mk" > "$out/kb-cmp-mk.log" 2>&1
    r=$?
    tail -n 1 "$out/kb-cmp-mk.log"
    report $r "kbuild: GNU make で回したものと生成物と依存の記録 (.cmd) がすべて一致する"
    # 2 度目: 記録 (.cmd) を読み，GNU make と同じ命令だけを走らせる
    for t in ref mk; do
        mkprog=make
        [ "$t" = mk ] && mkprog="$repo_root/tmp/mk21/mk21"
        o="$repo_root/$out/kb-$t"
        (
            KB18_ROOT=$repo_root KB18_BIN=$repo_root/tmp/nas1/host
            KBUILD_BUILD_TIMESTAMP='Thu Jan  1 00:00:00 UTC 1970' KBUILD_BUILD_USER=stone KBUILD_BUILD_HOST=stone
            export KB18_ROOT KB18_BIN KBUILD_BUILD_TIMESTAMP KBUILD_BUILD_USER KBUILD_BUILD_HOST
            "$mkprog" -k -C "$linux" O="$o" ARCH=riscv CROSS_COMPILE="$o/kb18/bin/riscv32-stone-" \
                LEX="$repo_root/tmp/kconfref/flex/src/flex" YACC=bison V=1 vmlinux Image
        ) 2>&1 | grep -v 'Entering directory\|Leaving directory\|warning: #warning\|警告: #warning' \
            | sed "s|$o|@|g; s|$repo_root/tmp/mk21/mk21|MAKE|g; s|^make |MAKE |; s|^mk\[|make[|" > "$out/re-$t.log"
    done
    diff "$out/re-ref.log" "$out/re-mk.log" > "$out/re.diff"
    report $? "kbuild: 2 度目に走る命令の列が GNU make と行ごとに一致する"

    section "sh6・bc1: Kbuild のレシピと台本を sh6 と bc1 で回して一致する (docs/stage019-linux.md 11.9)"

    sh tools/sh6.sh host > /dev/null 2>&1 && sh tools/bc1.sh host > /dev/null 2>&1
    report $? "host: sh6 と bc1 をホストの cc で組む"
    rm -rf "$out/kb-sh"
    KB18_MAKE="$repo_root/tmp/mk21/mk21" KB18_NCC="$repo_root/tmp/npp1/ncc" \
        KB18_SH="$repo_root/tmp/sh6/sh6" KB18_BC="$repo_root/tmp/bc1/bc1" \
        sh tools/kb18.sh run "$out/kb-sh" allnoconfig "$cfg" > "$out/kb-sh.log" 2>&1
    report $? "kbuild: mk21・sh6・bc1 で設定と vmlinux・Image まで組む"
    sh tools/kb18.sh cmp "$out/kb-ref" "$out/kb-sh" > "$out/kb-cmp-sh.log" 2>&1
    r=$?
    tail -n 1 "$out/kb-cmp-sh.log"
    report $r "kbuild: GNU make で回したものと生成物と依存の記録 (.cmd) がすべて一致する"
    # mk21 とホストの sh で回したものと木全体を比べる。片づけ損ねた一時の
    # ディレクトリ (try-run の .tmp_*) や，作り損ねた source の記号リンクも見る
    sh tools/kb18.sh tree "$out/kb-mk" "$out/kb-sh" > "$out/kb-tree-sh.log" 2>&1
    r=$?
    tail -n 1 "$out/kb-tree-sh.log"
    report $r "kbuild: mk21 とホストの sh で回したものと木全体 (名前・種類・中身) が一致する"
    # checksyscalls.sh は grep | sort -n | while read で表を読み，前処理器の
    # #warning を出す。read と sort -n が効いていれば同じ警告が同じ行で出る
    [ "$(grep '#warning syscall' "$out/kb-mk/kb18/build.out")" = "$(grep '#warning syscall' "$out/kb-sh/kb18/build.out")" ]
    report $? "kbuild: checksyscalls.sh の警告が mk21 とホストの sh で回したものと同じ"

    section "sed4: Kbuild の sed を sed4 で回して一致する (docs/stage019-linux.md 12.8)"

    sh tools/sed4.sh host > /dev/null 2>&1
    report $? "host: sed4 をホストの cc で組む"
    rm -rf "$out/kb-sed"
    KB18_MAKE="$repo_root/tmp/mk21/mk21" KB18_NCC="$repo_root/tmp/npp1/ncc" \
        KB18_SH="$repo_root/tmp/sh6/sh6" KB18_BC="$repo_root/tmp/bc1/bc1" \
        KB18_SED="$repo_root/tmp/sed4/sed4" \
        sh tools/kb18.sh run "$out/kb-sed" allnoconfig "$cfg" > "$out/kb-sed.log" 2>&1
    report $? "kbuild: mk21・sh6・bc1・sed4 で設定と vmlinux・Image まで組む"
    sh tools/kb18.sh cmp "$out/kb-ref" "$out/kb-sed" > "$out/kb-cmp-sed.log" 2>&1
    r=$?
    tail -n 1 "$out/kb-cmp-sed.log"
    report $r "kbuild: GNU make で回したものと生成物と依存の記録 (.cmd) がすべて一致する"
    sh tools/kb18.sh tree "$out/kb-sh" "$out/kb-sed" > "$out/kb-tree-sed.log" 2>&1
    r=$?
    tail -n 1 "$out/kb-tree-sed.log"
    report $r "kbuild: sed だけが違う mk21・sh6・bc1 のものと木全体が一致する"
else
    echo "skip Linux のソースか conf が無い (sh tools/fetch.sh linux54，sh tools/kconfref.sh flex)。**この節は検査していない**"
fi

section "mk21: 小さな記述を stone の上で走らせる (docs/stage019-linux.md 10 章)"

# 期待はホストの GNU make 4.4.1 で作り，ホスト版の mk21 とも一致を確かめた
sh tools/mk21.sh stone "$out/mk" > "$out/mk.log" 2>&1
for n in vars rules uptodate dryrun env name; do
    case "$n" in
    vars) what="変数・関数・条件・define と eval・define の命令の分割" ;;
    rules) what="型規則・静的型規則・順序だけの依存・目標特有と型特有の変数・VPATH・複数の目標の型規則・二次展開・重なった依存・:: の規則" ;;
    uptodate) what="依存の順に作る" ;;
    dryrun) what="-n でも読み込む記述を作り直す" ;;
    env) what="輸出した変数が sh6 を経て子の mk21 の環境に届く (kernel32・libc28)" ;;
    name) what="PATH から起動した make の \$(MAKE) が起動した名前のままで，子の make も PATH から起動する" ;;
    esac
    cmp -s "tests/stage019/mk/$n.expect" "$out/mk/$n.out"
    report $? "stone: $n.mk ($what) が GNU make と同じ出力を出す"
done
[ "$(cat "$out/mk/uptodate2.out")" = "mk: Nothing to be done for 'all'." ]
report $? "stone: 2 度目は何も作らない (時刻で古さを判定する)"

section "sh6: -c・環境・出力の受け渡し・レシピの構文 (docs/stage019-linux.md 11 章)"

# 期待はホストの dash で作った (tools/sh6.sh の頭の註)
sh tools/sh6.sh host > /dev/null 2>&1
report $? "host: sh6 をホストの cc で組む"
sh tools/sh6.sh check-host "$out/sh-host" > /dev/null 2>&1
sh tools/sh6.sh stone "$out/sh" > "$out/sh.log" 2>&1
for n in c env out recipe scripts kconfig kbtools; do
    case "$n" in
    c) what="-c 文字列 [名前 [引数]] と終了状態" ;;
    env) what="export・unset・前置の代入と，子と孫への環境の受け渡し" ;;
    out) what="リダイレクトと，子と孫への出力の受け渡し (kernel32・libc28)" ;;
    recipe) what="レシピの構文 (trap・kill・\$\$・set -e・( )・printf・cmp ほか) と伸びる表" ;;
    scripts) what="Kbuild の台本が使う head・cat・expr・rm -r・ln・read・sort -n・set -x (rm -r は kernel32 の rmdir)" ;;
    kconfig) what="Kconfig の \$(shell) と台本が使う command・env・tail・mktemp・tr の範囲と，台本を名前で走らせること" ;;
    kbtools) what="Kbuild の台本が呼ぶ cut -b・sha1sum・date -d・find -name" ;;
    esac
    cmp -s "tests/stage019/sh/$n.expect" "$out/sh-host/$n.out"
    report $? "host: $n.sh ($what) が dash と同じ出力を出す"
    cmp -s "tests/stage019/sh/$n.expect" "$out/sh/$n.out"
    report $? "stone: $n.sh ($what) が dash と同じ出力を出す"
done
cmp -s tests/stage019/sh/ln-stone.expect "$out/sh/ln-stone.out"
report $? "stone: ディレクトリへ向けた ln -s は記号リンクが無いと言って状態 1 で終わる (ln-stone.sh)"
cmp -s tests/stage019/sh/nest-stone.expect "$out/sh/nest-stone.out"
report $? "stone: kernel32 の spawn が深さ 32 段まで入れ子になり，超えた起動は 127 で返る (nest-stone.sh。docs/stage019-linux.md 12.12)"
# 走らせた後の根に一時ファイル (here-doc・パイプ・コマンド置換の /tmp.sh6.*) と
# mktemp の残り (/tmp の下。kconfig.sh は消している) が無い
[ -z "$(ls -A "$out/sh/out" | grep '^tmp\.sh6\.')" ] && [ -z "$(ls -A "$out/sh/out/tmp")" ]
report $? "stone: sh6 が一時ファイルを残さない"

section "kernel32: sfs の詰め直し (docs/stage019-linux.md 12.12 節)"

# 16 MiB の像で，合わせて 80 MiB ほどを書いては消し，伸ばしては引っ越させる
# (tests/stage019/sh/pack-stone.sh)。期待はホストで同じ中身を作って出す
pk=$out/pack
rm -rf "$pk"
mkdir -p "$pk/root/bin" "$pk/exp"
cp tmp/build/sh6 "$pk/root/bin/sh"
cp tests/stage019/sh/pack-stone.sh "$pk/root/"
awk 'BEGIN { for (i = 0; i < 4096; i++) printf "%07d stone sfs pack test line\n", i }' > "$pk/root/seed"
(cd "$pk/exp" && cat ../root/seed > keep1 && cat ../root/seed ../root/seed > keep2 \
    && for _ in $(seq 32); do cat ../root/seed; done > grow && sha1sum keep1 keep2 grow) > "$pk/expect"
printf 'bin\nkeep1\nkeep2\ngrow\npack-stone.sh\nseed\n' | sort > "$pk/expect-ls"
echo 'cd /' > "$pk/root/go.sh"
echo '/bin/sh /pack-stone.sh /bin/sh' >> "$pk/root/go.sh"
OS18_KERNEL=kernel32.bin OS18_IMGSIZE=16777216 sh tools/os18.sh run "$pk/root" "$pk/res" > "$pk/log" 2>&1
grep -E '^[0-9a-f]{40}  ' "$pk/res.console" > "$pk/got"
cmp -s "$pk/expect" "$pk/got"
report $? "stone: 16 MiB の像に 80 MiB ほど書いて消しても，残したファイルの中身が変わらない"
ok=0
for f in keep1 keep2 grow; do cmp -s "$pk/exp/$f" "$pk/res/$f" || ok=1; done
report $ok "stone: 取り出した根のファイルもホストで作ったものと一致する"
(cd "$pk/res" && ls -A | grep -v -e '^go.sh$' -e '^sh2$' -e '^boot$' -e '^dev$' | sort) > "$pk/got-ls"
cmp -s "$pk/expect-ls" "$pk/got-ls"
report $? "stone: 消したファイル t も sh6 の一時ファイルも根に残らない"

section "bc1: timeconst.bc と bc の部分集合 (docs/stage019-linux.md 11.8 節)"

# 期待はホストの GNU bc 1.07.1 で作った (tools/bc1.sh の頭の註)
bc=tests/stage019/bc
sh tools/bc1.sh host > /dev/null 2>&1
report $? "host: bc1 をホストの cc で組む"
sh tools/bc1.sh check-host "$out/bc-host" > /dev/null 2>&1
sh tools/bc1.sh stone "$out/bc" > "$out/bc.log" 2>&1
for n in arith syntax read stdin errors; do
    case "$n" in
    arith) what="多倍長の + - * / % ^ と比較・obase・折返し"; st=0 ;;
    syntax) what="演算子の強さ・印字の規則・制御・関数・動的な有効範囲・halt"; st=0 ;;
    read) what="read() と ibase"; st=0 ;;
    stdin) what="ファイルの後に標準入力を台本として読む・quit"; st=0 ;;
    errors) what="実行時の誤りの行を捨てて続け，状態 1 で終わる"; st=1 ;;
    esac
    for w in bc-host bc; do
        case "$w" in bc-host) where=host ;; *) where=stone ;; esac
        cmp -s "$bc/$n.expect" "$out/$w/$n.out" && [ "$(cat "$out/$w/$n.st")" = "$st" ]
        report $? "$where: $n.bc ($what) が GNU bc と同じ出力を出す"
    done
done
cmp -s "$bc/wrap30.expect" "$out/bc-host/wrap30.out" &&
    cmp -s "$bc/wrap0.expect" "$out/bc-host/wrap0.out"
report $? "host: BC_LINE_LENGTH を 30 と 0 にした折返しが GNU bc と同じ"
if [ -f "$linux/kernel/time/timeconst.bc" ]; then
    for w in bc-host bc; do
        case "$w" in bc-host) where=host ;; *) where=stone ;; esac
        ok=0
        while read -r sum hz; do
            [ "$(sha256sum < "$out/$w/timeconst-$hz.out" | cut -d' ' -f1)" = "$sum" ] &&
                [ "$(cat "$out/$w/timeconst-$hz.st")" = 0 ] || ok=1
        done < "$bc/timeconst.sha256"
        [ "$ok" -eq 0 ]
        report $? "$where: timeconst.bc の HZ 8 通りの出力が GNU bc と同じ (echo HZ | bc1 -q)"
    done
else
    echo "skip Linux のソースが無い (sh tools/fetch.sh linux54)。**timeconst.bc は検査していない**"
fi

section "sed4: Kbuild の呼ぶ形と stone の上の PATH (docs/stage019-linux.md 12.8)"

# 期待はホストの GNU sed 4.9 で作った (tools/sed4.sh の頭の註)
sedt=tests/stage019/sed
sh tools/sed4.sh host > /dev/null 2>&1
report $? "host: sed4 をホストの cc で組む"
sh tools/sed4.sh check-host "$out/sed-host" > /dev/null 2>&1
sh tools/sed4.sh stone "$out/sed" > "$out/sed.log" 2>&1
for n in subarch firstword asmoffsets lastline trailing ksymtab bracket group1 group2 group3 group4; do
    case "$n" in
    subarch) what="-e を 12 個並べた SUBARCH の置換" ;;
    firstword) what="s/ .*// で最初の語を残す" ;;
    asmoffsets) what="-ne と asm-offsets の台本 (: の区切り・[[:space:]]・組・{ } と ;)" ;;
    lastline) what="\$d とファイルの引数" ;;
    trailing) what="行末の空白を消す" ;;
    ksymtab) what="-ne と番地付きの s///p (ksymtab の EXTERN)" ;;
    bracket) what="角括弧の式の中の区切り文字 (] の先頭・[^/]・[|]・[^,[:space:]])" ;;
    group1) what="-nes/b/B/p (語の残りを台本にする)" ;;
    group2) what="-ne の後の -e" ;;
    group3) what="-nf 台本のファイル" ;;
    group4) what="-n と -e を分けて書く (従来の形)" ;;
    esac
    for w in sed-host sed; do
        case "$w" in sed-host) where=host ;; *) where=stone ;; esac
        cmp -s "$sedt/$n.expect" "$out/$w/$n.out" && [ "$(cat "$out/$w/$n.st")" = 0 ]
        report $? "$where: $n ($what) が GNU sed と同じ出力を出す"
    done
done
# stone の上の sh6 の PATH の引き方 (tools/sed4.sh の頭の註)
printf '/bin/sed\nb\nst=127\nhello from script\nhello from cwd\n' | cmp -s - "$out/sed/path.out"
report $? "stone: sh6 が PATH から命令を探す (command -v・PATH が無いとき /bin・見つからなければ 127・#! の無い台本・斜線を含む名前)"

section "kernel30: 64 語を超える引数を子に渡す (docs/stage019-linux.md 9 章)"

# ncc -dumpversion に 100 語の読み捨てる引数を付けて起動する。kernel29 は
# 65 語目で E2BIG を返して起動しない
argroot="$out/args/root"
mkdir -p "$argroot"
cp tmp/build/ncc "$argroot/ncc"
{
    printf 'ncc -dumpversion'
    for i in $(seq 1 100); do
        printf ' -Wunused-%03d' "$i"
    done
    printf '\n'
    echo 'echo "rc args $?"'
} > "$argroot/go.sh"
OS18_KERNEL=kernel30.bin sh tools/os18.sh run "$argroot" "$out/args/k30"
grep -q '^4.6.4' "$out/args/k30.console" && grep -q '^rc args 0$' "$out/args/k30.console"
report $? "kernel30: 101 語の引数で起動した ncc が答える"
OS18_KERNEL=kernel29.bin sh tools/os18.sh run "$argroot" "$out/args/k29"
! grep -q '^4.6.4' "$out/args/k29.console" && ! grep -q '^rc args 0$' "$out/args/k29.console"
report $? "kernel29: 同じ起動は通らない (上限 64 語。比べる基準)"


section "libc29: Linux の補助プログラムが使う関数と見出し (docs/stage019-linux.md 12 章)"

# 検査のプログラムを cc15at で訳して libc29 とリンクし，kernel32 の上で
# 走らせる。期待 (*.want) はホストの glibc で組んで走らせた標準出力である
# (l29x は POSIXLY_CORRECT を付けた getopt の振舞い)。l29y の popen は
# /bin/sh に置いた sh6 を起動する
l29=$out/l29
rm -rf "$l29"
mkdir -p "$l29/root/bin"
cp tmp/build/sh6 "$l29/root/bin/sh"
: > "$l29/root/go.sh"
for t in l29x l29e l29y; do
    sh tools/bundle.sh stage019/libc29/include/*.h \
            "sys/time.h=stage019/libc29/include/sys/time.h" \
            "sys/times.h=stage019/libc29/include/sys/times.h" \
            "sys/stat.h=stage019/libc29/include/sys/stat.h" \
            "sys/types.h=stage019/libc29/include/sys/types.h" \
            "sys/mman.h=stage019/libc29/include/sys/mman.h" \
            "netinet/in.h=stage019/libc29/include/netinet/in.h" \
            "tests/stage019/user/$t.c" \
        | sh tools/env.sh qemu tmp/build/pp16.bin > "$l29/$t.i" \
        && sh tools/env.sh qemu tmp/build/cc15at.bin < "$l29/$t.i" > "$l29/$t.o" \
        && sh tools/ld18.sh -o "$l29/root/$t" -L tmp/build/l29_*.o tmp/build/rt64.o \
            tmp/build/rtfp.o -N "$l29/$t.o" > "$l29/$t.ld.log" 2>&1
    report $? "libc29: $t.c を cc15at で訳し libc29 とリンクできる"
    printf '%s > %s.out\n' "$t" "$t" >> "$l29/root/go.sh"
done
OS18_KERNEL=kernel32.bin sh tools/os18.sh run "$l29/root" "$l29/res"
for t in l29x l29e l29y; do
    case "$t" in
    l29x) what="getopt・strndup・strsep・S_IF*・stdbool.h" ;;
    l29e) what="elf.h の値・型の大きさ・欄の位置と netinet/in.h のバイト順" ;;
    l29y) what="rename (kernel32 の 507)・popen と pclose・MAP_PRIVATE の mmap" ;;
    esac
    cmp -s "tests/stage019/user/$t.want" "$l29/res/$t.out"
    report $? "libc29: $what がホストの glibc と同じ結果を出す (kernel32)"
done
grep -q '^perror: error 2' "$l29/res.console"
report $? "libc29: perror が標準エラーに接頭辞と errno の文を書く"
# l29y は作ったものを片づけ，popen の一時ファイルも残さない
[ "$(cd "$l29/res" && ls -A | tr '\n' ' ')" = "bin boot dev go.sh l29e l29e.out l29x l29x.out l29y l29y.out sh2 " ]
report $? "libc29: popen の一時ファイルと検査の作業ファイルが残らない"


section "hcc: stone の上の HOSTCC (docs/stage019-linux.md 12.6)"

# Kbuild の HOSTCC の命令行と同じ形で hcc を起動する。sh6 を /bin/sh に置き，
# go.sh (sh2) から t.sh を走らせる。sh6 は PATH を引かないので経路で書く
hf='-Wall -Wmissing-prototypes -Wstrict-prototypes -O2 -fomit-frame-pointer -std=gnu89'
hr=$out/hcc/root
rm -rf "$out/hcc"
mkdir -p "$hr/bin"
cp tmp/build/sh6 "$hr/bin/sh"
sh tools/hcc19.sh root "$hr"
cp tests/stage019/user/hcc1.h tests/stage019/user/hcc1.c tests/stage019/user/hcc2.c "$hr/"
printf 'int no_such_function(void);\nint main(void) { return no_such_function(); }\n' > "$hr/undef.c"
echo 'bin/sh t.sh > t.out' > "$hr/go.sh"
{
    echo "/bin/hcc -Wp,-MMD,.hcc1.o.d $hf -c -o hcc1.o hcc1.c"
    echo 'echo "c1 $?"'
    echo "/bin/hcc -Wp,-MMD,.hcc2.o.d $hf -c -o hcc2.o hcc2.c"
    echo 'echo "c2 $?"'
    echo '/bin/hcc -o hcc1 hcc1.o hcc2.o'
    echo 'echo "link $?"'
    echo './hcc1 > hcc1.out'
    echo 'echo "run $?"'
    echo "/bin/hcc -Wp,-MMD,.hcc1b.d $hf -o hcc1b hcc1.c hcc2.c"
    echo 'echo "direct $?"'
    echo './hcc1b > hcc1b.out'
    echo 'echo "runb $?"'
    echo "/bin/hcc $hf -E -o hcc1.i hcc1.c"
    echo 'echo "e $?"'
    echo '/bin/hcc -E -x c++ - -o /dev/null -I./scripts/gcc-plugins < hcc1.c 2> cxx.err'
    echo 'echo "cxx $?"'
    echo '/bin/hcc --version > ver.out'
    echo 'echo "ver $?"'
    echo '/bin/hcc -o undef undef.c 2> undef.err'
    echo 'echo "undef $?"'
} > "$hr/t.sh"
OS18_KERNEL=kernel32.bin sh tools/os18.sh run "$hr" "$out/hcc/res"
hres=$out/hcc/res
hrc() { sed -n "s/^$1 //p" "$hres/t.out"; }
[ "$(hrc c1)" = 0 ] && [ "$(hrc c2)" = 0 ] && [ "$(hrc link)" = 0 ] && [ "$(hrc run)" = 0 ] &&
    cmp -s tests/stage019/user/hcc1.want "$hres/hcc1.out"
report $? "hcc: -c で二つの単位を訳し .o を結合したプログラムがホストの glibc と同じ結果を出す (sscanf・vprintf・stdint.h)"
[ "$(hrc direct)" = 0 ] && [ "$(hrc runb)" = 0 ] && cmp -s tests/stage019/user/hcc1.want "$hres/hcc1b.out"
report $? "hcc: 二つの .c から直に結合したプログラムが同じ結果を出す"
cmp -s tests/stage019/user/hcc1.d.want "$hres/.hcc1.o.d" &&
    [ "$(cat "$hres/.hcc1b.d")" = 'hcc2.o: hcc2.c hcc1.h' ]
report $? "hcc: -Wp,-MMD の依存の記録が gcc と同じ形 (-c は出力の名前，直の結合は最後の単位の .o が目標)"
[ "$(hrc e)" = 0 ] && { cat "$hres/hcc1.i"; printf '\004'; } > "$out/hcc/hcc1.i4" &&
    sh tools/env.sh qemu tmp/build/cc15at.bin < "$out/hcc/hcc1.i4" > "$out/hcc/hcc1.o" &&
    cmp -s "$out/hcc/hcc1.o" "$hres/hcc1.o"
report $? "cc15atcmd: OS のコマンドにした cc15at が素の実行の cc15at と同じ .o を出す"
[ "$(hrc cxx)" = 1 ] && grep -q 'c++' "$hres/cxx.err"
report $? "hcc: C++ の確かめ (-x c++) は誤りになる (Kbuild の gcc-plugins の確かめを通さない)"
[ "$(hrc ver)" = 0 ] && grep -q '^hcc ' "$hres/ver.out"
report $? "hcc: --version に答える"
[ "$(hrc undef)" != 0 ] && [ ! -e "$hres/undef" ] && grep -q 'no_such_function' "$hres/undef.err"
report $? "hcc: 結合の誤りは標準エラーに ld17 の診断を出し，出力を残さない"
# 一時のファイル (.hcc.* と hcc-tmp-*) を残さない
[ -z "$(cd "$hres" && ls -A | grep 'hcc\.\|hcc-tmp')" ]
report $? "hcc: 一時のファイルを残さない"

section "hcc: stone の上で Linux の補助プログラムを組む (docs/stage019-linux.md 12.6)"

kref=$out/kb-ref
if [ -f "$linux/Makefile" ] && [ -f "$kref/vmlinux.o" ] && [ -x "$kref/scripts/mod/modpost" ]; then
    lr=$out/hcc/lroot
    mkdir -p "$lr/bin" "$lr/scripts/basic" "$lr/scripts/mod" "$lr/usr" "$lr/include/linux"
    cp tmp/build/sh6 "$lr/bin/sh"
    sh tools/hcc19.sh root "$lr"
    cp "$linux/scripts/basic/fixdep.c" "$lr/scripts/basic/"
    for f in mk_elfconfig.c modpost.c modpost.h file2alias.c sumversion.c; do
        cp "$linux/scripts/mod/$f" "$lr/scripts/mod/"
    done
    cp "$linux/usr/gen_init_cpio.c" "$lr/usr/"
    cp "$linux/include/linux/license.h" "$linux/include/linux/mod_devicetable.h" "$lr/include/linux/"
    # 対象の cc が作るもの (devicetable-offsets.h・empty.o・vmlinux.o) は 5 の Kbuild から取る
    cp "$kref/scripts/mod/devicetable-offsets.h" "$kref/scripts/mod/empty.o" "$lr/scripts/mod/"
    cp "$kref/vmlinux.o" "$lr/"
    sh "$linux/usr/gen_initramfs_list.sh" -d > "$lr/cpio.list"
    echo 'bin/sh t.sh > t.out' > "$lr/go.sh"
    {
        echo "/bin/hcc -Wp,-MMD,scripts/basic/.fixdep.d $hf -o scripts/basic/fixdep scripts/basic/fixdep.c"
        echo 'echo "fixdep $?"'
        echo "/bin/hcc -Wp,-MMD,scripts/mod/.mk_elfconfig.d $hf -o scripts/mod/mk_elfconfig scripts/mod/mk_elfconfig.c"
        echo 'echo "mk_elfconfig $?"'
        echo 'scripts/mod/mk_elfconfig < scripts/mod/empty.o > scripts/mod/elfconfig.h'
        echo 'echo "elfconfig $?"'
        for u in modpost file2alias sumversion; do
            echo "/bin/hcc -Wp,-MMD,scripts/mod/.$u.o.d $hf -c -o scripts/mod/$u.o scripts/mod/$u.c"
            echo "echo \"$u.o \$?\""
        done
        echo '/bin/hcc -o scripts/mod/modpost scripts/mod/modpost.o scripts/mod/file2alias.o scripts/mod/sumversion.o'
        echo 'echo "modpost $?"'
        echo "/bin/hcc -Wp,-MMD,usr/.gen_init_cpio.d $hf -o usr/gen_init_cpio usr/gen_init_cpio.c"
        echo 'echo "gen_init_cpio $?"'
        echo 'scripts/basic/fixdep scripts/mod/.modpost.o.d scripts/mod/modpost.o "gcc x" > modpost.o.cmd'
        echo 'echo "run-fixdep $?"'
        echo 'usr/gen_init_cpio -t 0 cpio.list > cpio.out 2> cpio.err'
        echo 'echo "run-cpio $?"'
        echo 'scripts/mod/modpost -o Module.symvers -E vmlinux.o > modpost.out 2> modpost.err'
        echo 'echo "run-modpost $?"'
    } > "$lr/t.sh"
    OS18_KERNEL=kernel32.bin sh tools/os18.sh run "$lr" "$out/hcc/lres"
    lres=$out/hcc/lres
    lrc() { sed -n "s/^$1 //p" "$lres/t.out"; }
    ok=0
    for u in fixdep mk_elfconfig modpost.o file2alias.o sumversion.o modpost gen_init_cpio; do
        [ "$(lrc "$u")" = 0 ] || ok=1
    done
    [ "$ok" -eq 0 ]
    report $? "hcc: fixdep・mk_elfconfig・modpost (3 単位)・gen_init_cpio を Kbuild の命令行のまま組む"
    # 比べる基準: Kbuild がホストの gcc で組んだ補助プログラムを同じ入力で走らせる
    hx=$out/hcc/host
    mkdir -p "$hx/scripts/mod"
    cp "$lres/scripts/mod/.modpost.o.d" "$hx/scripts/mod/"
    cp "$lr/scripts/mod/modpost.c" "$lr/scripts/mod/modpost.h" "$lres/scripts/mod/elfconfig.h" "$hx/scripts/mod/"
    cp -R "$lr/include" "$hx/"
    cp "$lr/vmlinux.o" "$lr/cpio.list" "$hx/"
    (
        cd "$hx" &&
        "$repo_root/$kref/scripts/basic/fixdep" scripts/mod/.modpost.o.d scripts/mod/modpost.o "gcc x" > modpost.o.cmd &&
        "$repo_root/$kref/usr/gen_init_cpio" -t 0 cpio.list > cpio.out 2> cpio.err &&
        "$repo_root/$kref/scripts/mod/modpost" -o Module.symvers -E vmlinux.o > modpost.out 2> modpost.err
    )
    [ "$(lrc run-fixdep)" = 0 ] && cmp -s "$hx/modpost.o.cmd" "$lres/modpost.o.cmd"
    report $? "fixdep: stone の上で組んだ fixdep の .cmd がホストの gcc で組んだものと同じ"
    [ "$(lrc elfconfig)" = 0 ] &&
        diff "$kref/scripts/mod/elfconfig.h" "$lres/scripts/mod/elfconfig.h" | grep '^[<>]' > "$out/hcc/elfconfig.diff"
    [ "$(cat "$out/hcc/elfconfig.diff")" = '< #define HOST_ELFCLASS ELFCLASS64
> #define HOST_ELFCLASS ELFCLASS32' ]
    report $? "mk_elfconfig: elfconfig.h がホストのものと HOST_ELFCLASS (stone は ILP32) の 1 行だけ違う"
    [ "$(lrc run-cpio)" = 0 ] && cmp -s "$hx/cpio.out" "$lres/cpio.out" && cmp -s "$hx/cpio.err" "$lres/cpio.err"
    report $? "gen_init_cpio: 既定の一覧から作った cpio がホストの gcc で組んだものと同じ (-t 0)"
    [ "$(lrc run-modpost)" = 0 ] && cmp -s "$hx/Module.symvers" "$lres/Module.symvers" &&
        cmp -s "$hx/modpost.out" "$lres/modpost.out" && cmp -s "$hx/modpost.err" "$lres/modpost.err"
    report $? "modpost: vmlinux.o の Module.symvers と診断がホストの gcc で組んだものと同じ"
else
    echo "skip Linux のソースか 5 の Kbuild の生成物が無い。**補助プログラムは検査していない**"
fi

section "kconf1: stone の上で組み，設定の目標が上流の conf と一致する (docs/stage019-linux.md 12.7)"

# 比べる基準は上流の conf (tools/kconfref.sh run)。Kconfig が $(CC) などを走らせて
# 値を決めるので，CC は 5 の ncc の Kbuild の道具 (kb18 の台本) と，stone の上で
# 同じ経路に置いた /lib/ncc の道具にする
kbin=$repo_root/$out/kb-ncc/kb18/bin
if [ -f "$linux/Makefile" ] && [ -x tmp/kconfref/flex/src/flex ] && [ -x "$kbin/riscv32-stone-gcc" ]; then
    kc=$out/kconf
    cross=$kbin/riscv32-stone-
    acfg=$repo_root/stage019/rv32-stone.config
    kcmp() {    # kcmp <基準> <結果>
        cmp -s "$1/.config" "$2/.config" &&
            diff -r "$1/include/config" "$2/include/config" > /dev/null &&
            diff -r "$1/include/generated" "$2/include/generated" > /dev/null
    }
    kref() {    # kref <目標>: 上流の conf の結果を $kc/ref/<目標> に写す
        mkdir -p "$kc/ref/$1/include"
        cp "$kc/o/.config" "$kc/ref/$1/"
        cp -R "$kc/o/include/config" "$kc/o/include/generated" "$kc/ref/$1/include/"
    }
    kclean() { rm -rf "$kc/o/.config.old" "$kc/o/include/config" "$kc/o/include/generated"; }
    # 基準: allnoconfig，その .config からの syncconfig (Kbuild が組む前に回すもの)，
    # rv32-stone.config だけを .config にした olddefconfig
    mkdir -p "$kc/in"
    sh tools/kconfref.sh run "$kc/o" allnoconfig CROSS_COMPILE="$cross" KCONFIG_ALLCONFIG="$acfg" \
        > "$kc/ref.log" 2>&1 && kref allnoconfig &&
        cp "$kc/o/.config" "$kc/in/syncconfig" && kclean &&
        sh tools/kconfref.sh run "$kc/o" syncconfig CROSS_COMPILE="$cross" >> "$kc/ref.log" 2>&1 &&
        kref syncconfig &&
        cp "$acfg" "$kc/o/.config" && cp "$acfg" "$kc/in/olddefconfig" && kclean &&
        sh tools/kconfref.sh run "$kc/o" olddefconfig CROSS_COMPILE="$cross" >> "$kc/ref.log" 2>&1 &&
        kref olddefconfig
    report $? "kconf1: 上流の conf で allnoconfig・syncconfig・olddefconfig の基準を作る"
    kr=$kc/root
    sh tools/kconf19.sh root "$kr" "$repo_root/$linux" "$cross"
    {
        echo '/bin/sh /kconf1.sh build > /build.err 2>&1'
        echo 'echo "build $?"'
        for t in allnoconfig syncconfig olddefconfig; do
            mkdir -p "$kr/k/$t"
            [ -f "$kc/in/$t" ] && cp "$kc/in/$t" "$kr/k/$t/.config"
            a=
            [ "$t" = allnoconfig ] && a="KCONFIG_ALLCONFIG=$acfg"
            echo "/bin/sh /kconf1.sh run /k/$t $t $a > /k/$t.out 2> /k/$t.err"
            echo "echo \"$t \$?\""
        done
    } > "$kr/t.sh"
    mkdir -p "$kr$(dirname "$acfg")"
    cp "$acfg" "$kr$acfg"
    echo 'bin/sh t.sh > t.out 2> t.err' > "$kr/go.sh"
    OS18_KERNEL=kernel32.bin OS18_MAXENT=$(($(find "$kr" | wc -l) + 2048)) \
        sh tools/os18.sh run "$kr" "$kc/res"
    kres=$kc/res
    krc() { sed -n "s/^$1 //p" "$kres/t.out"; }
    [ "$(krc build)" = 0 ]
    report $? "kconf1: hcc が stone の上で kconf1 を組む"
    for t in allnoconfig syncconfig olddefconfig; do
        [ "$(krc "$t")" = 0 ] && [ ! -s "$kres/k/$t.err" ] && kcmp "$kc/ref/$t" "$kres/k/$t"
        report $? "kconf1: stone の上の $t の .config・include/config・include/generated が上流の conf と同じ"
    done
    [ -f "$kres/t.out" ] && [ -z "$(ls -A "$kres" | grep '^tmp\.')" ] && [ -z "$(ls -A "$kres/tmp")" ]
    report $? "kconf1: Kconfig の \$(shell) が一時ファイルを残さない"
else
    echo "skip Linux のソースか conf か 5 の Kbuild の生成物が無い。**kconf1 は stone の上で検査していない**"
fi

section "補助プログラム: stone の上で上流の Makefile から組み，ホストで組んだものと一致する (docs/stage019-linux.md 12.10)"

# 基準はホストの GNU make・gcc (HOSTCC)・ホスト版の ncc で木の中に組んだもの。
# stone の上では mk21・sh6・hcc・ncc が同じ目標を同じ経路で組む
if [ -f "$linux/Makefile" ] && [ -x tmp/kconfref/flex/src/flex ] && [ -x tmp/npp1/ncc ]; then
    kt=$repo_root/$out/kb19/tree
    rm -rf "$out/kb19"
    sh tools/kb19.sh ref "$kt" > "$out/kb19.ref.log" 2>&1
    report $? "補助プログラム: ホストで基準を組む (lib/crc32.o・usr/initramfs_data.o まで)"
    sh tools/kb19.sh run "$kt" "$repo_root/$out/kb19/w" > "$out/kb19.run.log" 2>&1
    report $? "補助プログラム: stone の上で kconf1・allnoconfig・syncconfig・make が状態 0 で終わる"
    sh tools/kb19.sh cmp "$kt" "$out/kb19/w/res$kt" > "$out/kb19.cmp.log" 2>&1
    report $? "補助プログラム: 生成物の名前と中身が基準と一致する (補助プログラムそのものとその記録は除く)"
else
    echo "skip Linux のソースか conf か ncc のホスト版が無い。**補助プログラムは stone の上で検査していない**"
fi

section "起動の部品: stone の上で SBI・init・initramfs を組み，ホストで組んだものと一致する (docs/stage019-linux.md 13 章)"

# 前の節の木を使う。gen_init_cpio はホストの木のものがホストの gcc で，stone の
# 木のものが stone の上の hcc で組んである
kt=$repo_root/$out/kb19/tree
if [ -x "$kt/usr/gen_init_cpio" ] && [ -s "$out/kb19/w/res$kt/usr/gen_init_cpio" ]; then
    rm -rf "$out/boot19"
    sh tools/boot18.sh build "$kt" > "$out/boot18.build.log" 2>&1
    report $? "起動の部品: ホストで SBI・init・initramfs を組む (tools/boot18.sh build)"
    sh tools/boot19.sh build "$out/kb19/w/res$kt" "$out/boot19" > "$out/boot19.build.log" 2>&1
    report $? "起動の部品: stone の上で npp1・ncc1・nas1・nld1 が SBI と init を組み，stone で組んだ gen_init_cpio が initramfs を作る"
    sh tools/boot19.sh cmp "$kt" "$out/boot19" > "$out/boot19.cmp.log" 2>&1
    report $? "起動の部品: SBI・init・initramfs がホストの組立とバイト単位で一致する"
else
    echo "skip 補助プログラムの節の木が無い。**起動の部品は stone の上で検査していない**"
fi

section "Kbuild 全体: stone の上で vmlinux と Image を組み，ホストで組んだものと一致する (docs/stage019-linux.md 12.12)"

# 走らせるのに数時間かかるので，STAGE019_KBUILD_ALL=1 の時だけ回す
if [ "${STAGE019_KBUILD_ALL:-0}" != 1 ]; then
    echo "skip STAGE019_KBUILD_ALL=1 でない。**Kbuild 全体は stone の上で検査していない**"
elif [ -f "$linux/Makefile" ] && [ -x tmp/kconfref/flex/src/flex ] && [ -x tmp/npp1/ncc ]; then
    kt=$repo_root/$out/kb19all/tree
    rm -rf "$out/kb19all"
    KB19_ALL=1 sh tools/kb19.sh ref "$kt" > "$out/kb19all.ref.log" 2>&1
    report $? "Kbuild 全体: ホストで基準を組む (vmlinux・Image まで)"
    KB19_ALL=1 sh tools/kb19.sh run "$kt" "$repo_root/$out/kb19all/w" > "$out/kb19all.run.log" 2>&1
    report $? "Kbuild 全体: stone の上で kconf1・allnoconfig・syncconfig・make が状態 0 で終わる"
    KB19_ALL=1 sh tools/kb19.sh cmp "$kt" "$out/kb19all/w/res$kt" > "$out/kb19all.cmp.log" 2>&1
    report $? "Kbuild 全体: 生成物の名前と中身 (vmlinux・Image を含む) が基準と一致する (補助プログラムそのものとその記録は除く)"
    # stone で組んだ Image を，stone で組んだ SBI と initramfs で起動する (13 章)
    ka="$out/kb19all/w/res$kt"
    rm -rf "$out/boot19all"
    sh tools/boot19.sh build "$ka" "$out/boot19all" > "$out/boot19all.build.log" 2>&1
    report $? "起動: stone の上で SBI・init・initramfs を組む (Kbuild 全体の木の gen_init_cpio)"
    sh tools/boot19.sh cmp "$kt" "$out/boot19all" > "$out/boot19all.cmp.log" 2>&1
    report $? "起動: SBI・init・initramfs がホストの組立とバイト単位で一致する"
    sh tools/boot19.sh run "$ka" "$out/boot19all" > "$out/boot19all.run.log" 2>&1
    report $? "起動: stone で組んだ Image が QEMU virt (rv32) で init まで走り，8 つの確かめを通して電源を切る"
else
    echo "skip Linux のソースか conf か ncc のホスト版が無い。**Kbuild 全体は stone の上で検査していない**"
fi

summary
