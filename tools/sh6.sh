#!/bin/sh
# sh6 (stage019/sh6.c) の確かめの駆動 (docs/stage019-linux.md 11 章)。
#
#   sh6.sh host             ホスト版を tmp/sh6/sh6 に組む (SH_HOST)
#   sh6.sh check-host <作業> tests/stage019/sh の台本をホスト版の sh6 で走らせ，
#                            台本ごとの出力を <作業>/<名前>.out に置く
#   sh6.sh stone <作業>      同じ台本と stone だけの台本 (stone_only) を stone の OS の
#                            上の sh6 で走らせる
#
# 台本は $1 に試すシェルの経路を受ける。期待 (<名前>.expect) はホストの dash で
# `env -i PATH=/usr/bin:/bin dash <台本> dash` として作った。stone だけの台本の
# 期待は手で書いた (ホストと振舞いが違う所を見るため)。
#
# stone の上では sh6 を /bin/sh に，sed4 を /bin/sed に置き，go.sh (sh2) から
# 台本ごとに起動する。
# 出力は端末に出して console から台本ごとに切り出す (tools/mk21.sh と同じ)。
set -eu

repo_root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
cd "$repo_root"
HOSTCC=${HOSTCC:-gcc}
t=tests/stage019/sh
scripts="c env out recipe scripts kconfig kbtools"
# stone の上だけで走らせる台本 (期待は手で書いた。ホストと振舞いが違う所を見る)
stone_only="ln-stone nest-stone"

die() { echo "sh6.sh: $*" >&2; exit 1; }

# sh5 から引き継いだ部分に write の戻り値を見ない所と使っていない関数が
# 残っているので，それらの警告は止めて組む
build_host() {
    mkdir -p tmp/sh6
    "$HOSTCC" -std=c89 -pedantic -Wno-long-long -Wall -Wextra -Werror \
        -Wno-unused-result -Wno-unused-function -Wno-unused-variable \
        -Wno-unused-but-set-variable -O1 -D_XOPEN_SOURCE=700 -DSH_HOST \
        -Istage017 -o tmp/sh6/sh6 stage019/sh6.c stage017/re2.c
    echo "built tmp/sh6/sh6" >&2
}

check_host() {
    work=$1
    [ -x tmp/sh6/sh6 ] || die "ホスト版が無い: tmp/sh6/sh6 (sh tools/sh6.sh host)"
    rm -rf "$work"
    mkdir -p "$work"
    sh6=$repo_root/tmp/sh6/sh6
    for n in $scripts; do
        (cd "$work" && env -i PATH=/usr/bin:/bin "$sh6" "$repo_root/$t/$n.sh" "$sh6") \
            > "$work/$n.out" 2>&1 || true
    done
}

stone() {
    work=$1
    for f in sh6 sed4 sh2.bin kernel32.bin; do
        [ -s "tmp/build/$f" ] || die "stone の生成物が無い: tmp/build/$f (sh tools/build.sh stage019)"
    done
    rm -rf "$work"
    # mktemp の既定の置き場 (${TMPDIR:-/tmp}) を根に作っておく
    mkdir -p "$work/root/bin" "$work/root/t" "$work/root/tmp"
    cp tmp/build/sh6 "$work/root/bin/sh"
    # kbtools.sh の sed '$d' (check-atomics.sh の形) は /bin/sed の sed4 で回す
    cp tmp/build/sed4 "$work/root/bin/sed"
    for n in $scripts $stone_only; do cp "$t/$n.sh" "$work/root/t/"; done
    {
        echo "cd /t"
        for n in $scripts $stone_only; do
            echo "echo \"== $n\""
            echo "/bin/sh /t/$n.sh /bin/sh"
        done
        echo 'echo "== end"'
    } > "$work/root/go.sh"
    OS18_KERNEL=kernel32.bin sh tools/os18.sh run "$work/root" "$work/out"
    for n in $scripts $stone_only; do
        sed -n "/^== $n\$/,/^== /p" "$work/out.console" | sed '1d;$d' > "$work/$n.out"
    done
}

cmd=${1:-}
case "$cmd" in
host) build_host ;;
check-host)
    [ $# -eq 2 ] || die "check-host <作業の置き場>"
    check_host "$2"
    ;;
stone)
    [ $# -eq 2 ] || die "stone <作業の置き場>"
    stone "$2"
    ;;
*)
    echo "usage: sh6.sh {host | check-host <作業の置き場> | stone <作業の置き場>}" >&2
    exit 2
    ;;
esac
