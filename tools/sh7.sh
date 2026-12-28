#!/bin/sh
# sh7 (stage020/sh7.c) と sed5 (stage020/sed5.c) の試験の駆動 (docs/stage020-cxx.md 5 章)。
#
#   sh7.sh host             ホスト版を tmp/sh7/bin に組む (SH_HOST)
#   sh7.sh want <作業>      tests/stage020/sh の台本をホストの dash と GNU の道具で走らせる
#   sh7.sh check-host <作業> 同じ台本をホスト版の sh7 と sed5 で走らせて比べる
#   sh7.sh stone <作業> <sh7> <sed5>
#                           同じ台本を stone の OS の上で走らせて比べる
#   sh7.sh configure <作業> GCC の libiberty の configure を dash とホスト版の sh7 で走らせ，
#                           出力と作ったファイルを比べる。sh7 の側の PATH には stone の
#                           道具と gcc・ar・ranlib・perl・make だけを置く
#
# 台本は 1 つずつ空の作業の置き場で走らせる。
set -eu

repo_root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
cd "$repo_root"
HOSTCC=${HOSTCC:-gcc}
bin="$repo_root/tmp/sh7/bin"
names=$(find tests/stage020/sh -name '*.sh' | sed 's,.*/,,; s/\.sh$//' | LC_ALL=C sort)

die() { echo "sh7.sh: $*" >&2; exit 1; }

# sh6 から引き継いだ部分の警告は tools/sh6.sh と同じく止める
build_host() {
    mkdir -p "$bin"
    "$HOSTCC" -std=c89 -pedantic -Wno-long-long -Wall -Wextra -Werror \
        -Wno-unused-result -Wno-unused-function -Wno-unused-variable \
        -Wno-unused-but-set-variable -O1 -D_XOPEN_SOURCE=700 -DSH_HOST \
        -Istage017 -o "$bin/sh" stage020/sh7.c stage017/re2.c
    "$HOSTCC" -std=c89 -pedantic -Wall -Wextra -Werror -Wno-unused-but-set-variable -O1 \
        -Istage017 -o "$bin/sed" stage020/sed5.c stage017/re2.c
    "$HOSTCC" -w -O1 -Istage017 -o "$bin/awk" stage017/awk1.c stage017/re2.c stage017/awkfmt1.c
    for t in grep egrep fgrep ls; do ln -sf sh "$bin/$t"; done
}

# 台本すべてを $3 (シェル) と $2 (PATH) で走らせ，$1/<名前>.out に置く
run_all() {
    mkdir -p "$1"
    for n in $names; do
        w="$1/w"
        rm -rf "$w"
        mkdir -p "$w"
        (cd "$w" && env -i PATH="$2" "$3" "$repo_root/tests/stage020/sh/$n.sh" < /dev/null \
            > "$1/$n.out" 2>&1) || true
    done
}

compare() {
    rc=0
    for n in $names; do
        if cmp -s "$1/want/$n.out" "$2/$n.out"; then echo "ok    $n"; else
            echo "FAIL  $n"
            diff "$1/want/$n.out" "$2/$n.out" | head -10
            rc=1
        fi
    done
    return $rc
}

want() { run_all "$1/want" /usr/bin:/bin "${DASH:-dash}"; }

stone() {
    r="$1/root"
    rm -rf "$r"
    mkdir -p "$r/bin" "$r/tmp" "$r/t"
    for t in sh grep egrep fgrep ls; do cp "$2" "$r/bin/$t"; done
    cp "$3" "$r/bin/sed"
    for n in $names; do cp "tests/stage020/sh/$n.sh" "$r/t/"; done
    {
        echo 'PATH=/bin; export PATH'
        for n in $names; do
            echo "mkdir /w_$n; cd /w_$n; /bin/sh /t/$n.sh < /dev/null > /$n.out 2>&1"
        done
    } > "$r/all.sh"
    echo '/bin/sh /all.sh' > "$r/boot"
    OS18_KERNEL=${OS18_KERNEL:-kernel33.bin} sh tools/os18.sh run "$r" "$1/stone"
    compare "$1" "$1/stone"
}

configure() {
    s=$repo_root/docs/external/gcc7/libiberty
    [ -f "$s/configure" ] || die "GCC のソースが無い (sh tools/fetch.sh gcc7)"
    rm -rf "$1/dash" "$1/sh7" "$1/tools"
    mkdir -p "$1/dash" "$1/sh7" "$1/tools"
    for t in gcc as ld ar ranlib perl make; do
        p=$(command -v $t) && ln -s "$p" "$1/tools/$t"
    done
    t=$(sh "$repo_root/docs/external/gcc7/config.guess")
    d=$(command -v "${DASH:-dash}")
    (cd "$1/dash" && env -i PATH=/usr/bin:/bin CONFIG_SHELL="$d" "$d" "$s/configure" \
        --srcdir="$s" --build="$t" --host="$t" > log 2>&1) || die "dash の configure が落ちた"
    rc=0
    (cd "$1/sh7" && env -i PATH="$bin:$1/tools" CONFIG_SHELL="$bin/sh" "$bin/sh" "$s/configure" \
        --srcdir="$s" --build="$t" --host="$t" > log 2>&1) || { tail -3 "$1/sh7/log"; rc=1; }
    cmp "$1/dash/config.h" "$1/sh7/config.h" || rc=1
    # シェルと道具の経路だけは違ってよい
    for f in Makefile testsuite/Makefile log; do
        for k in dash sh7; do
            sed "s|$bin/sh|SHELL|; s|$d|SHELL|; s|^\\(checking for [ef]*grep.*\\.\\.\\.\\) .*|\\1 GREP|
                 s|^\\([EF]*GREP = \\).*|\\1|; s|^\\(INSTALL = \\).*|\\1|
                 s|\\(BSD-compatible install\\.\\.\\.\\) .*|\\1|" "$1/$k/$f" > "$1/$k.norm"
        done
        diff "$1/dash.norm" "$1/sh7.norm" | head -10
        cmp -s "$1/dash.norm" "$1/sh7.norm" || rc=1
    done
    [ $rc = 0 ] && echo "ok    configure (検査 $(grep -c '^checking' "$1/sh7/log") 項目)"
    return $rc
}

cmd=${1:-}
[ $# -lt 2 ] || case "$2" in /*) ;; *) w="$repo_root/$2"; shift 2; set -- "$cmd" "$w" "$@" ;; esac
case "$cmd" in
host) build_host ;;
want) want "$2" ;;
check-host) run_all "$2/host" "$bin:/usr/bin:/bin" "$bin/sh"; compare "$2" "$2/host" ;;
stone) stone "$2" "$3" "$4" ;;
configure) configure "$2" ;;
*) echo "usage: sh7.sh {host | want <作業> | check-host <作業> | stone <作業> <sh7> <sed5> | configure <作業>}" >&2; exit 2 ;;
esac
