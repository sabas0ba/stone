#!/bin/sh
# Linux 5.4 の Kbuild を我々の道具で回す (docs/stage018-ncc.md 10 章の M5)。
#
#   kb18.sh run <出力> <設定の目標> [make の変数=値...]
#       O=<出力> に設定を作り，vmlinux と arch/riscv/boot/Image まで組む。道具は CROSS_COMPILE で
#       我々のものに差し替える。KB18_NPP を与えると前処理を npp1 で行う (tools/kb18cc.sh)。
#       KB18_NCC にドライバ ncc (ホスト版) の経路を与えると，gcc として kb18cc.sh の代わりに置く。
#       KB18_MAKE を与えると make の代わりにそれを使う (mk21 のホスト版)
#       KB18_SH に sh6 (ホスト版) の経路を与えると，PATH の先頭に置いた sh を
#       それにし，SHELL=sh として回す (レシピも台本も sh6 が走らせる)。
#       KB18_BC に bc1 (ホスト版) の経路を与えると bc をそれにする。KB18_SH を
#       与えたときは環境を stone と同じく小さくして回す (env -i から始める。
#       sh6 の環境の器は 32 KiB。docs/stage019-linux.md 11.9)
#       KB18_SED に sed4 (ホスト版) の経路を与えると，PATH の先頭に置いた sed を
#       それにする (docs/stage019-linux.md 12.8)
#       KB18_INTREE を与えると O= を使わず，<出力> に写した上流の木の中で組む
#       (stone の上での組み方。docs/stage019-linux.md 12.1)
#       KB18_GOALS を与えると vmlinux と Image の代わりにその目標を組む
#       (補助プログラムだけを組む段。同 12.10)
#
#   kb18.sh cmp <出力 1> <出力 2>
#       2 つの出力の生成物と依存の記録を比べる
#
#   kb18.sh tree <出力 1> <出力 2>
#       2 つの出力の木全体 (kb18/ を除く全てのファイル・ディレクトリ・記号
#       リンク) の名前と種類と中身を比べる。中身は出力先の経路を置き換えて
#       から比べる。片づけ損ねた一時ファイルや，作り損ねた物を見つける
#
# 道具の対応:
#   gcc                      tools/kb18cc.sh (ホストの cpp と ncc1・nas1・nld1)
#   ld                       nld1
#   ar                       nar1
#   nm / objcopy / objdump   nobj1
#
# 道具はホストの cc で組んだもの (tools/ncc18.sh host が tmp/nas1/host に
# 置く) を使う。Kbuild が組んで走らせるホストの補助プログラム (fixdep など)
# は HOSTCC (ホストの gcc) のままである。
#
# 設定は tools/kbuildlog.sh と同じく上流の conf で作る (flex が要る)。
# 前回の生成物があれば make はそれを使う (途中から続けられる)。初めから
# 組み直すには <出力> を消す。
set -eu

repo_root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
linux="$repo_root/docs/external/linux54"
flexbin="$repo_root/tmp/kconfref/flex/src/flex"
host="$repo_root/tmp/nas1/host"

die() { echo "kb18.sh: $*" >&2; exit 1; }

# 道具の入口を <dir> に作る
make_tools() {
    d=$1
    mkdir -p "$d"
    for t in ncc1 nas1 nld1 nar1 nobj1; do
        [ -x "$host/$t" ] || die "$t が無い (sh tools/ncc18.sh host)"
    done
    if [ -n "${KB18_NCC:-}" ]; then
        # ドライバ ncc (stage019/ncc.c のホスト版) を gcc として置く。道具は
        # 1 か所に並べ，処理系の資料は kb18cc.sh と同じ経路を渡す (依存の記録と
        # 命令行の -isystem が同じになるように)
        [ -x "$KB18_NCC" ] || die "ncc が無い: $KB18_NCC"
        [ -x "$repo_root/tmp/npp1/npp1" ] || die "npp1 が無い (tmp/npp1/npp1)"
        mkdir -p "$d/ncc-bin"
        ln -sf "$repo_root/tmp/npp1/npp1" "$d/ncc-bin/npp1"
        for t in ncc1 nas1 nld1; do
            ln -sf "$host/$t" "$d/ncc-bin/$t"
        done
        printf '#!/bin/sh\nNCC_BIN="%s" NCC_PREDEF="%s" NCC_INCLUDE="%s" exec "%s" "$@"\n' \
            "$d/ncc-bin" "$repo_root/stage019/predef-rv32-gcc46.h" "$repo_root/stage019/include" \
            "$KB18_NCC" > "$d/riscv32-stone-gcc"
    else
        printf '#!/bin/sh\nexec sh "%s" "$@"\n' "$repo_root/tools/kb18cc.sh" > "$d/riscv32-stone-gcc"
    fi
    printf '#!/bin/sh\nexec "%s" "$@"\n' "$host/nld1" > "$d/riscv32-stone-ld"
    printf '#!/bin/sh\nexec "%s" "$@"\n' "$host/nar1" > "$d/riscv32-stone-ar"
    for t in nm objcopy objdump; do
        printf '#!/bin/sh\nexec "%s" %s "$@"\n' "$host/nobj1" "$t" > "$d/riscv32-stone-$t"
    done
    chmod +x "$d"/riscv32-stone-*
}

# make を走らせる。KB18_SH があれば sh・bc を差し替え，環境を小さくする。
# KB18_SED があれば sed を差し替える
mkrun() {
    if [ -n "${KB18_SH:-}" ]; then
        env -i PATH="$out/kb18/sh-bin:$PATH" HOME="${HOME:-/}" \
            KB18_ROOT="$KB18_ROOT" KB18_BIN="$KB18_BIN" \
            KBUILD_BUILD_TIMESTAMP="$KBUILD_BUILD_TIMESTAMP" \
            KBUILD_BUILD_USER="$KBUILD_BUILD_USER" KBUILD_BUILD_HOST="$KBUILD_BUILD_HOST" \
            "$mk" "$@" SHELL=sh
    elif [ -n "${KB18_SED:-}" ]; then
        PATH="$out/kb18/sh-bin:$PATH" "$mk" "$@"
    else
        "$mk" "$@"
    fi
}

run_build() {
    out=$1; target=$2; shift 2
    [ -x "$flexbin" ] || die "flex が無い (sh tools/kconfref.sh flex)"
    mkdir -p "$out"
    out=$(CDPATH='' cd -- "$out" && pwd)
    make_tools "$out/kb18/bin"
    if [ -n "${KB18_SH:-}" ]; then
        [ -x "$KB18_SH" ] || die "sh6 が無い: $KB18_SH"
        mkdir -p "$out/kb18/sh-bin"
        ln -sf "$KB18_SH" "$out/kb18/sh-bin/sh"
        if [ -n "${KB18_BC:-}" ]; then
            [ -x "$KB18_BC" ] || die "bc1 が無い: $KB18_BC"
            ln -sf "$KB18_BC" "$out/kb18/sh-bin/bc"
        fi
    fi
    if [ -n "${KB18_SED:-}" ]; then
        [ -x "$KB18_SED" ] || die "sed4 が無い: $KB18_SED"
        mkdir -p "$out/kb18/sh-bin"
        ln -sf "$KB18_SED" "$out/kb18/sh-bin/sed"
    fi
    # make は KB18_MAKE で替えられる (mk21 のホスト版と GNU make を比べる。
    # docs/stage019-linux.md 10 章)
    mk=${KB18_MAKE:-make}
    KB18_ROOT=$repo_root
    KB18_BIN=$host
    export KB18_ROOT KB18_BIN
    # 版の文字列 (init/version.o) と initramfs の時刻を固定し，同じ入力から
    # 同じ vmlinux を作る (2 つの出力を cmp で比べられるように)
    KBUILD_BUILD_TIMESTAMP=${KBUILD_BUILD_TIMESTAMP:-Thu Jan  1 00:00:00 UTC 1970}
    KBUILD_BUILD_USER=${KBUILD_BUILD_USER:-stone}
    KBUILD_BUILD_HOST=${KBUILD_BUILD_HOST:-stone}
    export KBUILD_BUILD_TIMESTAMP KBUILD_BUILD_USER KBUILD_BUILD_HOST
    if [ -n "${KB18_INTREE:-}" ]; then
        # 上流の木を <出力> に写し，その中で組む。写すのは初回だけ (途中から続けられる)
        [ -f "$out/Makefile" ] || tar -C "$linux" --exclude=./.git -cf - . | tar -C "$out" -xf -
        src=$out
        set -- ARCH=riscv CROSS_COMPILE="$out/kb18/bin/riscv32-stone-" \
            LEX="$flexbin" YACC=bison "$@"
    else
        src=$linux
        set -- O="$out" ARCH=riscv CROSS_COMPILE="$out/kb18/bin/riscv32-stone-" \
            LEX="$flexbin" YACC=bison "$@"
    fi
    if [ ! -f "$out/.config" ]; then
        mkrun -C "$src" "$@" "$target" > "$out/kb18/config.out" 2>&1 \
            || die "設定の目標が失敗した ($out/kb18/config.out)"
    fi
    # Image は arch/riscv/boot の objcopy -O binary (起動に使う。docs/stage018-ncc.md 17 章)
    goals=${KB18_GOALS:-vmlinux Image}
    # shellcheck disable=SC2086 # 目標は語に分ける
    if mkrun -k -C "$src" "$@" V=1 $goals > "$out/kb18/build.out" 2>&1; then
        echo "kb18.sh: $goals ができた ($out)"
    else
        echo "kb18.sh: $goals の目標が失敗した ($out/kb18/build.out)" >&2
        return 1
    fi
}

# 2 つの出力を比べる (前処理器を差し替えた時の確かめ。docs/stage019-linux.md 8 章)。
# .o・.a・.so・vmlinux・Image・設定・依存の記録 (.cmd) は一致を求める。.cmd の
# 中の出力先の経路は置き換えてから比べる。リンカ台本は空行と行の中の空白の量を
# 除いて比べる。バイト列が同じものは置き換えずに一致とする (同じ経路に組んだ
# 木どうし)。組んだ時刻は run が固定するので，違いは全て説明の無いものとする
compare() {
    a=$(CDPATH='' cd -- "$1" && pwd)
    b=$(CDPATH='' cd -- "$2" && pwd)
    n=0; bad=0
    list=$(cd "$a" && find . -type f \( -name '*.o' -o -name '*.a' -o -name '*.so' \
        -o -name '*.lds' -o -name '.*.cmd' -o -name '.config' -o -name 'System.map' \
        -o -name 'vmlinux' -o -name 'Image' \) -not -path './kb18/*' | sort)
    for f in $list; do
        n=$((n + 1))
        if [ ! -f "$b/$f" ]; then
            echo "無い: $f"
            bad=$((bad + 1))
            continue
        fi
        cmp -s "$a/$f" "$b/$f" && continue
        case "$f" in
        *.lds) [ "$(squeeze < "$a/$f")" = "$(squeeze < "$b/$f")" ] && continue ;;
        *.cmd) [ "$(sed "s|$a|@|g" "$a/$f")" = "$(sed "s|$b|@|g" "$b/$f")" ] && continue ;;
        esac
        echo "違う: $f"
        bad=$((bad + 1))
    done
    echo "kb18.sh: $n 個を比べ，違いが $bad 個"
    [ "$bad" -eq 0 ]
}

# 木全体を比べる。名前と種類 (f・d・l) の一覧を比べ，両方にあるファイルの
# 中身を出力先の経路を置き換えてから比べる。記号リンクは指す先を比べる
tree() {
    a=$(CDPATH='' cd -- "$1" && pwd)
    b=$(CDPATH='' cd -- "$2" && pwd)
    bad=0
    la=$(listtree "$a")
    lb=$(listtree "$b")
    if [ "$la" != "$lb" ]; then
        printf '%s\n' "$la" > "$b/kb18/tree-a.lst"
        printf '%s\n' "$lb" > "$b/kb18/tree-b.lst"
        diff "$b/kb18/tree-a.lst" "$b/kb18/tree-b.lst" | sed -n 's/^[<>] /名前か種類が違う: /p'
        bad=$((bad + 1))
    fi
    n=0
    for f in $(cd "$a" && find . -path ./kb18 -prune -o -type f -print | sort); do
        n=$((n + 1))
        [ -f "$b/$f" ] || continue
        cmp -s "$a/$f" "$b/$f" && continue
        [ "$(sed "s|$a|@|g" "$a/$f")" = "$(sed "s|$b|@|g" "$b/$f")" ] && continue
        echo "違う: $f"
        bad=$((bad + 1))
    done
    for f in $(cd "$a" && find . -path ./kb18 -prune -o -type l -print | sort); do
        [ "$(readlink "$a/$f")" = "$(readlink "$b/$f" 2>/dev/null)" ] && continue
        echo "指す先が違う: $f"
        bad=$((bad + 1))
    done
    echo "kb18.sh: 木のファイル $n 個を比べ，違いが $bad 個"
    [ "$bad" -eq 0 ]
}

listtree() {
    (cd "$1" && find . -path ./kb18 -prune -o \( -type f -printf 'f %p\n' \) \
        -o \( -type d -printf 'd %p\n' \) -o \( -type l -printf 'l %p\n' \) | sort)
}

squeeze() {
    tr -s ' \t' '  ' | sed 's/^ //; s/ $//; /^$/d'
}

cmd=${1:-}
case "$cmd" in
run)
    [ $# -ge 3 ] || die "run <出力> <設定の目標> [変数=値...]"
    shift
    run_build "$@"
    ;;
cmp)
    [ $# -eq 3 ] || die "cmp <出力 1> <出力 2>"
    compare "$2" "$3"
    ;;
tree)
    [ $# -eq 3 ] || die "tree <出力 1> <出力 2>"
    tree "$2" "$3"
    ;;
*)
    echo "usage: kb18.sh {run <出力> <設定の目標> [変数=値...] | cmp <出力 1> <出力 2> | tree <出力 1> <出力 2>}" >&2
    exit 2
    ;;
esac
