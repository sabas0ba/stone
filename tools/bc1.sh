#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# bc1 (stage019/bc1.c) の確かめの駆動 (docs/stage019-linux.md 11.8 節)。
#
#   bc1.sh host               ホスト版を tmp/bc1/bc1 に組む
#   bc1.sh check-host <作業>  tests/stage019/bc の台本をホスト版の bc1 で走らせる
#   bc1.sh stone <作業>       同じ台本を stone の OS の上の bc1 で走らせる
#   bc1.sh expect             期待をホストの GNU bc で作り直す (bc が要る)
#
# 台本 <名前>.bc は標準入力に <名前>.in (無ければ空) を受ける。標準出力を
# <作業>/<名前>.out に，終了状態を <作業>/<名前>.st に置く。標準エラーは
# 比べない (実行時の誤りの文面は GNU bc と違う)。期待 <名前>.expect は
# ホストの GNU bc 1.07.1 で `env -i bc -q <名前>.bc < <名前>.in` として作った。
#
# timeconst は Linux の kernel/time/timeconst.bc (docs/external/linux54。repo
# には入れない) を Kbuild と同じ `echo <HZ> | bc -q timeconst.bc` の形で走らせ，
# 出力を <作業>/timeconst-<HZ>.out に置く。出力は上流の台本の文面を含むので，
# 期待は出力そのものではなく SHA-256 を timeconst.sha256 に置いた。Linux の
# ソースが無ければ走らせない。
#
# wrap.bc は BC_LINE_LENGTH を 30 と 0 にして走らせ，wrap30.out と wrap0.out
# に置く。ホストでだけ見る。
#
# stone の上では sh6 を /bin/sh に置き，台本ごとの命令を並べた run.sh を sh6 で
# 走らせる。timeconst は sh6 の | を経る。標準出力は端末に出して console から
# 台本ごとに切り出す (tools/sh6.sh と同じ)。標準エラーはファイルに受けて，
# 走らせた後の根から <作業>/<名前>.err に写す。
set -eu

repo_root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
cd "$repo_root"
HOSTCC=${HOSTCC:-gcc}
t=tests/stage019/bc
scripts="arith syntax read stdin errors"
hzs="1 24 100 250 300 1000 1024 1200"
timeconst=docs/external/linux54/kernel/time/timeconst.bc

die() { echo "bc1.sh: $*" >&2; exit 1; }

build_host() {
    mkdir -p tmp/bc1
    "$HOSTCC" -std=c89 -pedantic -Wall -Wextra -Werror -O1 \
        -o tmp/bc1/bc1 stage019/bc1.c
    echo "built tmp/bc1/bc1" >&2
}

# 台本を 1 つ走らせる: run_one <bc> <名前> <作業>
run_one() {
    in=/dev/null
    [ -f "$t/$2.in" ] && in=$t/$2.in
    st=0
    env -i PATH=/usr/bin:/bin "$1" -q "$t/$2.bc" < "$in" > "$3/$2.out" 2> "$3/$2.err" \
        || st=$?
    echo "$st" > "$3/$2.st"
}

run_timeconst() {
    for hz in $hzs; do
        st=0
        echo "$hz" | env -i PATH=/usr/bin:/bin "$1" -q "$timeconst" \
            > "$2/timeconst-$hz.out" 2> "$2/timeconst-$hz.err" || st=$?
        echo "$st" > "$2/timeconst-$hz.st"
    done
}

run_wrap() {
    for w in 30 0; do
        env -i PATH=/usr/bin:/bin BC_LINE_LENGTH=$w "$1" -q "$t/wrap.bc" \
            < /dev/null > "$2/wrap$w.out" 2>&1 || true
    done
}

check_host() {
    work=$1
    [ -x tmp/bc1/bc1 ] || die "ホスト版が無い: tmp/bc1/bc1 (sh tools/bc1.sh host)"
    rm -rf "$work"
    mkdir -p "$work"
    bc1=$repo_root/tmp/bc1/bc1
    for n in $scripts; do
        run_one "$bc1" "$n" "$work"
    done
    run_wrap "$bc1" "$work"
    if [ -f "$timeconst" ]; then
        run_timeconst "$bc1" "$work"
    fi
}

stone() {
    work=$1
    for f in bc1 sh6 sh2.bin kernel32.bin; do
        [ -s "tmp/build/$f" ] || die "stone の生成物が無い: tmp/build/$f (sh tools/build.sh stage019)"
    done
    rm -rf "$work"
    mkdir -p "$work/root/bin" "$work/root/t"
    cp tmp/build/sh6 "$work/root/bin/sh"
    cp tmp/build/bc1 "$work/root/bin/bc1"
    : > "$work/root/t/empty"
    tc=
    if [ -f "$timeconst" ]; then
        cp "$timeconst" "$work/root/t/timeconst.bc"
        tc=$hzs
    fi
    {
        echo "cd /t"
        for n in $scripts; do
            cp "$t/$n.bc" "$work/root/t/"
            in=empty
            if [ -f "$t/$n.in" ]; then
                cp "$t/$n.in" "$work/root/t/"
                in=$n.in
            fi
            echo "echo \"== $n\""
            echo "/bin/bc1 -q $n.bc < $in 2> $n.err"
            echo 'echo "st=$?"'
        done
        for hz in $tc; do
            echo "echo \"== timeconst-$hz\""
            echo "echo $hz | /bin/bc1 -q timeconst.bc 2> timeconst-$hz.err"
            echo 'echo "st=$?"'
        done
        echo 'echo "== end"'
    } > "$work/root/t/run.sh"
    echo "/bin/sh /t/run.sh" > "$work/root/go.sh"
    OS18_KERNEL=kernel32.bin sh tools/os18.sh run "$work/root" "$work/out"
    for n in $scripts $(for hz in $tc; do echo "timeconst-$hz"; done); do
        sed -n "/^== $n\$/,/^== /p" "$work/out.console" | sed '1d;$d' > "$work/$n.all"
        sed '$d' "$work/$n.all" > "$work/$n.out"
        sed -n '$s/^st=//p' "$work/$n.all" > "$work/$n.st"
        cp "$work/out/t/$n.err" "$work/$n.err" 2> /dev/null || : > "$work/$n.err"
    done
}

# 期待をホストの GNU bc で作り直す
expect() {
    command -v bc > /dev/null || die "ホストに bc が無い"
    work=tmp/bc1/expect
    rm -rf "$work"
    mkdir -p "$work"
    for n in $scripts; do
        run_one "$(command -v bc)" "$n" "$work"
        cp "$work/$n.out" "$t/$n.expect"
    done
    run_wrap "$(command -v bc)" "$work"
    cp "$work/wrap30.out" "$t/wrap30.expect"
    cp "$work/wrap0.out" "$t/wrap0.expect"
    [ -f "$timeconst" ] || die "Linux のソースが無い (sh tools/fetch.sh linux54)"
    run_timeconst "$(command -v bc)" "$work"
    for hz in $hzs; do
        printf '%s  %s\n' "$(sha256sum < "$work/timeconst-$hz.out" | cut -d' ' -f1)" "$hz"
    done > "$t/timeconst.sha256"
    bc --version | head -n 1 >&2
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
expect) expect ;;
*)
    echo "usage: bc1.sh {host | check-host <作業の置き場> | stone <作業の置き場> | expect}" >&2
    exit 2
    ;;
esac
