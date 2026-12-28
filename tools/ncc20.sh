#!/bin/sh
# ncc2 の試験の駆動 (docs/stage020-cxx.md 5 章)。
#
#   ncc20.sh host                    ncc2・nas2・nld2・nar1 をホストの cc で組む (tmp/ncc2/host/)
#   ncc20.sh sf [<組の数>]           sf1.h と sfdec1.h をホストの FPU・strtod と突き合わせる
#   ncc20.sh expect [<test.c>...]    ホストの gcc で試験を組んで走らせ，期待 (.expect) を作る
#   ncc20.sh check [<test.c>...]     ホスト版で組み，QEMU で走らせて .expect と比べる
#                                    (既定は tests/stage020/c/*.c と tests/stage018/c/*.c)
#   ncc20.sh cxx [<test.cc>...]      C++ の試験をホストの g++ と比べる (既定は
#                                    tests/stage020/cxx/*.cc のうち見出しを読まないもの)
#   ncc20.sh names [<test.cc>...]    定義する関数の名前を g++ -m32 と比べる
#   ncc20.sh lib <出力>              ホスト版の道具で libc30・libsf1・cxxrt1 を組み，書庫
#                                    <出力>/libc30.a にする
#   ncc20.sh app <libの出力> <出力> <file.c>...
#                                    C を stone の OS の実行形式に組む (ホスト版の道具)
#   ncc20.sh os <libの出力> [<test.c>...]
#                                    libc30 と C++ の試験を stone の OS で走らせ，ホストの libc
#                                    の出力・作ったファイルと比べる (既定は
#                                    tests/stage020/libc/*.c{,c})。カーネルは OS18_KERNEL
#   ncc20.sh comdat <libの出力>      2 つの単位に重なる定義が 1 つずつ残ることを見る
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
HOSTCXX=${HOSTCXX:-g++}
cflags='-std=c89 -pedantic -Wno-long-long -Wall -Wextra -Werror -O1'
jobs=${STONE_NCC20_JOBS:-$(nproc)}

die() { echo "ncc20.sh: $*" >&2; exit 1; }

build_host() {
    mkdir -p "$h"
    # shellcheck disable=SC2086
    for p in stage018/nar1 stage020/nar2 stage018/ncc1 stage020/ncc2 stage020/nas2 stage020/nld2; do
        "$HOSTCC" $cflags -o "$h/${p#*/}" "$p.c" || die "組めない: $p.c"
    done
    echo "built $h/{nas2,nld2,nar1,nar2,ncc1,ncc2}" >&2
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
    "$h/nas2" -o "$d/start.o" tests/stage018/rt/start.s
    "$h/ncc2" -o "$d/libc.s" tests/stage018/rt/libc.c
    "$h/nas2" -o "$d/libc.o" "$d/libc.s"
    "$HOSTCC" -E -std=gnu89 -undef -nostdinc -Istage020 -o "$d/libsf1.i" stage020/libsf1.c
    "$h/ncc2" -o "$d/libsf1.s" "$d/libsf1.i"
    "$h/nas2" -o "$d/libsf1.o" "$d/libsf1.s"
}

check1() {
    t=$1
    b=$(basename "$t" .c)
    d="$work/c/$b"
    mkdir -p "$d"
    if ! { "$h/ncc2" -o "$d/t.s" "$t" && "$h/nas2" -o "$d/t.o" "$d/t.s" \
        && { [ ! -f "${t%.c}.s" ] || "$h/nas2" -o "$d/asm.o" "${t%.c}.s"; } \
        && "$h/nld2" -o "$d/t.elf" "$work/rt/start.o" "$work/rt/libc.o" \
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

# libc30 の部品。src/morecore は OS の無い実行側のもので，ここでは使わない
libc_srcs() {
    ls stage020/libsf1.c stage020/cxxrt1/rt.c stage020/libc30/src/*.c stage020/libc30/posix/*.c \
        stage020/libc30/src/*.s stage020/libc30/posix/*.s | grep -v 'src/morecore'
}

# <file.c> か <file.cc> を <file.o> に。前処理はホストの cpp に，見出しは
# libc30 (C++ なら cxxrt1 も) だけを見せる
cc1() {
    case "$1" in
    *.cc) lang='-x c++ -std=gnu++98 -isystem stage020/cxxrt1/include'; flag='-x c++' ;;
    *) lang='-std=gnu89'; flag= ;;
    esac
    # shellcheck disable=SC2086
    "$HOSTCC" -E $lang -undef -nostdinc -include stage020/predef-ncc2.h \
        -Istage020 -Istage017 -Istage020/libc30/include -o "${2%.o}.i" "$1" \
        && "$h/ncc2" $flag -o "${2%.o}.s" "${2%.o}.i" && "$h/nas2" -o "$2" "${2%.o}.s"
}

lib() {
    mkdir -p "$1"
    rm -f "$1"/*.o
    for f in $(libc_srcs); do
        o="$1/$(echo "${f#stage020/}" | tr / _)"
        case "$f" in
        *.s) "$h/nas2" -o "${o%.s}_s.o" "$f" ;;
        *) cc1 "$f" "${o%.c}.o" ;;
        esac || die "組めない: $f"
    done
    rm -f "$1/libc30.a"
    "$h/nar1" rcs "$1/libc30.a" "$1"/*.o || die "書庫にできない: $1/libc30.a"
    echo "built $1/libc30.a ($(ls "$1"/*.o | wc -l) objects)" >&2
}

app() {
    l=$1; out=$2
    shift 2
    objs=
    for f in "$@"; do
        o="$out.$(basename "${f%.*}").o"
        cc1 "$f" "$o" || die "組めない: $f"
        objs="$objs $o"
    done
    # shellcheck disable=SC2086
    "$h/nld2" -T stage020/app30.lds -o "$out" "$l/libc30_posix_crt0_s.o" $objs "$l/libc30.a" || die "結合できない: $out"
}

# C++ の試験 (cstdio を使わず printf だけを宣言する) を素の実行環境で走らせ，
# ホストの g++ と出力を比べる
cxx1() {
    t=$1
    b=$(basename "$t" .cc)
    d="$work/cxx/$b"
    mkdir -p "$d"
    "$HOSTCXX" -std=gnu++98 -w -funsigned-char -fno-exceptions -fno-rtti -o "$d/host" "$t" \
        || die "ホストで組めない: $t"
    rc=0
    "$d/host" > "$d/expect" || rc=$?
    echo "rc $rc" >> "$d/expect"
    if ! { "$h/ncc2" -x c++ -o "$d/t.s" "$t" && "$h/nas2" -o "$d/t.o" "$d/t.s" \
        && "$h/nld2" -o "$d/t.elf" "$work/rt/start.o" "$work/rt/libc.o" \
            "$work/rt/libsf1.o" "$d/t.o"; } > "$d/log" 2>&1; then
        echo "FAIL  $b (組めない: $(head -n 1 "$d/log"))"
        return 1
    fi
    rc=0
    sh tools/env.sh qemu "$d/t.elf" < /dev/null > "$d/out" 2>&1 || rc=$?
    echo "rc $rc" >> "$d/out"
    if diff -u "$d/expect" "$d/out" > "$d/diff"; then
        echo "ok    $b"
    else
        echo "FAIL  $b ($d/diff)"
        return 1
    fi
}

# 出力が定義する関数の名前を g++ -m32 と比べる。基底として作る・壊す入口 (C2・D2)
# は C1・D1 と同じものとし，動的な初期化をまとめる関数と，仮引数に
# 依る式を実引数に持つ型の現れる名前 (3.2 章) は比べない
names() {
    rc=0
    mkdir -p "$work/names"
    [ $# -gt 0 ] || set -- $(grep -L '#include' tests/stage020/cxx/*.cc tests/stage020/libc/*.cc)
    for t in "$@"; do
        b="$work/names/$(basename "$t" .cc)"
        "$HOSTCXX" -m32 -std=gnu++98 -w -funsigned-char -fno-exceptions -fno-rtti -S -o "$b.g.s" "$t" \
            || die "g++ -m32 が訳せない: $t"
        "$h/ncc2" -x c++ -o "$b.s" "$t" || { echo "FAIL  names $t"; rc=1; continue; }
        for f in "$b.g.s" "$b.s"; do
            sed -n 's/^[ \t]*\.type[ \t]*\([^,]*\),[ \t]*[@%]function.*/\1/p' "$f" \
                | grep -v '^__x86\.\|^_GLOBAL_\|^_Z41__static_init' \
                | sed 's/\([CD]\)2\([EI]\)/\11\2/' | grep -v 'IX[b-z][a-z]\|Iu[0-9]' | LC_ALL=C sort -u > "$f.names"
        done
        if diff -u "$b.g.s.names" "$b.s.names" > "$b.diff"; then
            echo "ok    names $(basename "$t") ($(wc -l < "$b.s.names"))"
        else
            echo "FAIL  names $(basename "$t") ($b.diff)"
            rc=1
        fi
    done
    return $rc
}

os() {
    l=$1
    shift
    [ $# -gt 0 ] || set -- tests/stage020/libc/*.c tests/stage020/libc/*.cc
    rc=0
    for t in "$@"; do
        b=$(basename "${t%.*}")
        d="$work/os/$b"
        rm -rf "$d"
        mkdir -p "$d/host" "$d/root"
        case "$t" in
        *.cc) "$HOSTCXX" -std=gnu++98 -w -funsigned-char -fno-exceptions -fno-rtti \
                -o "$d/t.host" "$t" ;;
        *) "$HOSTCC" -w -funsigned-char -o "$d/t.host" "$t" -lm ;;
        esac || die "ホストで組めない: $t"
        (cd "$d/host" && ../t.host arg > ../host.out) || true
        app "$l" "$d/t" "$t"
        cp "$d/t" "$d/root/t"
        echo 't arg' > "$d/root/boot"
        OS18_KERNEL=${OS18_KERNEL:-kernel33.bin} sh tools/os18.sh run "$d/root" "$d/out"
        rm -rf "$d/out/t" "$d/out/boot" "$d/out/dev"
        if diff -u "$d/host.out" "$d/out.console" > "$d/diff" \
            && diff -r "$d/host" "$d/out" >> "$d/diff"; then
            echo "ok    os $b"
        else
            echo "FAIL  os $b ($d/diff)"
            rc=1
        fi
    done
    return $rc
}

comdat() {
    d="$work/comdat"
    rm -rf "$d"
    mkdir -p "$d/root"
    set -- "$1" tests/stage020/comdat/a.cc tests/stage020/comdat/b.cc
    "$HOSTCXX" -std=gnu++98 -w -funsigned-char -fno-exceptions -fno-rtti -o "$d/host" "$2" "$3" \
        || die "ホストで組めない: tests/stage020/comdat"
    "$d/host" > "$d/host.out"
    app "$1" "$d/root/t" "$2" "$3"
    rm -f "$d"/root/t.*
    echo t > "$d/root/boot"
    OS18_KERNEL=${OS18_KERNEL:-kernel33.bin} sh tools/os18.sh run "$d/root" "$d/out"
    n=$(grep -a -o 'COMDAT-1' "$d/root/t" | wc -l)
    [ "$n" -eq 1 ] || { echo "FAIL  comdat (重なる定義が $n 個残った)"; return 1; }
    diff -u "$d/host.out" "$d/out.console" || { echo "FAIL  comdat"; return 1; }
    echo "ok    comdat"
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
cxx1) cxx1 "$1" ;;
cxx)
    runtime
    [ $# -gt 0 ] || set -- $(grep -L '#include\|走らせない' tests/stage020/cxx/*.cc)
    printf '%s\n' "$@" | xargs -P "$jobs" -n 1 sh tools/ncc20.sh cxx1
    ;;
names) names "$@" ;;
lib) lib "$1" ;;
app) app "$@" ;;
os) os "$@" ;;
comdat) comdat "$1" ;;
same) same "$@" ;;
*)
    echo "usage: ncc20.sh {host | sf [<n>] | expect [<test.c>...] | check [<test.c>...] | cxx [<test.cc>...] | names [<test.cc>...] | lib <dir> | app <lib> <out> <c>... | os <lib> [<test.c>...] | comdat <lib> | same <file.i>...}" >&2
    exit 2
    ;;
esac
