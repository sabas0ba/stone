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
else
    echo "skip Linux のソースか conf が無い (sh tools/fetch.sh linux54，sh tools/kconfref.sh flex)。**この節は検査していない**"
fi

section "mk21: 小さな記述を stone の上で走らせる (docs/stage019-linux.md 10 章)"

# 期待はホストの GNU make 4.4.1 で作り，ホスト版の mk21 とも一致を確かめた
sh tools/mk21.sh stone "$out/mk" > "$out/mk.log" 2>&1
for n in vars rules uptodate dryrun env; do
    case "$n" in
    vars) what="変数・関数・条件・define と eval・define の命令の分割" ;;
    rules) what="型規則・静的型規則・順序だけの依存・目標特有と型特有の変数・VPATH・複数の目標の型規則・二次展開・重なった依存・:: の規則" ;;
    uptodate) what="依存の順に作る" ;;
    dryrun) what="-n でも読み込む記述を作り直す" ;;
    env) what="輸出した変数が sh6 を経て子の mk21 の環境に届く (kernel32・libc28)" ;;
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
for n in c env out recipe scripts; do
    case "$n" in
    c) what="-c 文字列 [名前 [引数]] と終了状態" ;;
    env) what="export・unset・前置の代入と，子と孫への環境の受け渡し" ;;
    out) what="リダイレクトと，子と孫への出力の受け渡し (kernel32・libc28)" ;;
    recipe) what="レシピの構文 (trap・kill・\$\$・set -e・( )・printf・cmp ほか) と伸びる表" ;;
    scripts) what="Kbuild の台本が使う head・cat・expr・rm -r・ln・read・sort -n・set -x (rm -r は kernel32 の rmdir)" ;;
    esac
    cmp -s "tests/stage019/sh/$n.expect" "$out/sh-host/$n.out"
    report $? "host: $n.sh ($what) が dash と同じ出力を出す"
    cmp -s "tests/stage019/sh/$n.expect" "$out/sh/$n.out"
    report $? "stone: $n.sh ($what) が dash と同じ出力を出す"
done
cmp -s tests/stage019/sh/ln-stone.expect "$out/sh/ln-stone.out"
report $? "stone: ディレクトリへ向けた ln -s は記号リンクが無いと言って状態 1 で終わる (ln-stone.sh)"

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

summary
