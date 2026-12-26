#!/bin/sh
# ncc2 の試験の駆動 (docs/stage020-cxx.md 5 章)。
#
#   ncc20.sh host                    ncc2・nas1・nld1 をホストの cc で組む (tmp/ncc2/host/)
#   ncc20.sh sf [<組の数>]           sf1.h と sfdec1.h をホストの FPU・strtod と突き合わせる
#   ncc20.sh expect [<test.c>...]    ホストの gcc で試験を組んで走らせ，期待 (.expect) を作る
#   ncc20.sh check [<test.c>...]     ホスト版で組み，QEMU で走らせて .expect と比べる
#                                    (既定は tests/stage020/c/*.c と tests/stage018/c/*.c)
#   ncc20.sh same <file.i>...        ncc1 と ncc2 の .s がバイト単位で同じかを見る
#
# 試験の C の書き方は tools/ncc18.sh と同じ (前処理器の指令を使わない)。
# ホスト版は開発中の測定に使う。正規の試験は tests/stage020/test.sh が
# stone で組んだもので行う。
set -eu

repo_root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
cd "$repo_root"
# コンテナの中の QEMU にはリポジトリからの相対経路で渡す
work=tmp/ncc2
h="$work/host"
HOSTCC=${HOSTCC:-gcc}
cflags='-std=c89 -pedantic -Wno-long-long -Wall -Wextra -Werror -O1'
jobs=${STONE_NCC20_JOBS:-$(nproc)}

die() { echo "ncc20.sh: $*" >&2; exit 1; }

build_host() {
    mkdir -p "$h"
    # shellcheck disable=SC2086
    for p in stage018/nas1 stage018/nld1 stage018/ncc1 stage020/ncc2; do
        "$HOSTCC" $cflags -o "$h/${p#*/}" "$p.c" || die "組めない: $p.c"
    done
    echo "built $h/{nas1,nld1,ncc1,ncc2}" >&2
}

sf() {
    mkdir -p "$h"
    for p in sf1host sfdechost; do
        # shellcheck disable=SC2086
        "$HOSTCC" $cflags -Wno-format -Wno-unused-function -Istage020 \
            -o "$h/$p" "tests/stage020/$p.c" || die "組めない: $p"
        "$h/$p" "$@" || die "$p: ホストと違う"
    done
}

tests() {
    if [ $# -gt 0 ]; then
        printf '%s\n' "$@"
    else
        ls tests/stage020/c/*.c tests/stage018/c/*.c
    fi
}

expect() {
    mkdir -p "$work/expect"
    [ $# -gt 0 ] || set -- tests/stage020/c/*.c
    for t in "$@"; do
        b=$(basename "$t" .c)
        "$HOSTCC" -O0 -w -funsigned-char -fno-strict-aliasing -fwrapv -o "$work/expect/$b" "$t" \
            || die "ホストで組めない: $t"
        rc=0
        "$work/expect/$b" > "${t%.c}.expect" || rc=$?
        echo "rc $rc" >> "${t%.c}.expect"
        echo "expect: ${t%.c}.expect" >&2
    done
}

# 実行時 (起動・libc・浮動小数点) を 1 度だけ組む。sf1.h の取込みは
# ホストの cpp に展開させる
runtime() {
    d="$work/rt"
    mkdir -p "$d"
    "$h/nas1" -o "$d/start.o" tests/stage018/rt/start.s
    "$h/ncc2" -o "$d/libc.s" tests/stage018/rt/libc.c
    "$h/nas1" -o "$d/libc.o" "$d/libc.s"
    "$HOSTCC" -E -undef -nostdinc -Istage020 -o "$d/libsf1.i" stage020/libsf1.c
    "$h/ncc2" -o "$d/libsf1.s" "$d/libsf1.i"
    "$h/nas1" -o "$d/libsf1.o" "$d/libsf1.s"
}

check1() {
    t=$1
    b=$(basename "$t" .c)
    d="$work/c/$b"
    mkdir -p "$d"
    if ! { "$h/ncc2" -o "$d/t.s" "$t" && "$h/nas1" -o "$d/t.o" "$d/t.s" \
        && { [ ! -f "${t%.c}.s" ] || "$h/nas1" -o "$d/asm.o" "${t%.c}.s"; } \
        && "$h/nld1" -o "$d/t.elf" "$work/rt/start.o" "$work/rt/libc.o" \
            "$work/rt/libsf1.o" "$d/t.o" $([ ! -f "${t%.c}.s" ] || echo "$d/asm.o"); } \
        > "$d/log" 2>&1; then
        echo "FAIL  $b (組めない: $d/log)"
        return 1
    fi
    rc=0
    sh tools/env.sh qemu "$d/t.elf" < /dev/null > "$d/out" 2>&1 || rc=$?
    echo "rc $rc" >> "$d/out"
    if diff -u "${t%.c}.expect" "$d/out" > "$d/diff"; then
        echo "ok    $b"
    else
        echo "FAIL  $b ($d/diff)"
        return 1
    fi
}

# Linux の単位などで，C の出力を ncc1 から変えていないことを見る
same() {
    rc=0
    mkdir -p "$work/same"
    for f in "$@"; do
        # 並列に呼ばれるので，出力の名前は入力の経路から作る
        o="$work/same/$(printf '%s' "$f" | tr / _)"
        r1=0; r2=0
        "$h/ncc1" -mcmodel=medany -o "$o.1" "$f" 2> "$o.e1" || r1=$?
        "$h/ncc2" -mcmodel=medany -o "$o.2" "$f" 2> "$o.e2" || r2=$?
        if [ "$r1" = 0 ] && [ "$r2" = 0 ] && cmp -s "$o.1" "$o.2"; then
            echo "same  $f"
        else
            echo "DIFF  $f (ncc1 $r1, ncc2 $r2)"
            rc=1
        fi
        rm -f "$o".*
    done
    return $rc
}

cmd=${1:-}
[ $# -gt 0 ] && shift
case "$cmd" in
host) build_host ;;
sf) sf "$@" ;;
expect) expect "$@" ;;
check1) check1 "$1" ;;
check)
    runtime
    tests "$@" | xargs -P "$jobs" -n 1 sh tools/ncc20.sh check1
    ;;
same) same "$@" ;;
*)
    echo "usage: ncc20.sh {host | sf [<n>] | expect [<test.c>...] | check [<test.c>...] | same <file.i>...}" >&2
    exit 2
    ;;
esac
