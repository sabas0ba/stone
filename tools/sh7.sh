#!/bin/sh
# sh7 (stage020/sh7.c) と sed5 (stage020/sed5.c) の試験の駆動 (docs/stage020-cxx.md 5 章)。
#
#   sh7.sh host             ホスト版を tmp/sh7/bin に組む (SH_HOST)
#   sh7.sh want <作業>      tests/stage020/sh の台本をホストの dash と GNU の道具で走らせる
#   sh7.sh check-host <作業> 同じ台本をホスト版の sh7 と sed5 で走らせて比べる
#   sh7.sh stone <作業> <sh7> <sed5> <awk2>
#                           同じ台本を stone の OS の上で走らせて比べる
#   sh7.sh configure <作業> <部品>...
#                           GCC の部品 (libiberty・gcc・gmp など。top は最上位) の configure を
#                           dash とホスト版の sh7 で走らせ，作った見出しを比べる。sh7 の側の PATH には stone の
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
    "$HOSTCC" -w -O1 -Istage017 -o "$bin/awk" stage020/awk2.c stage017/re2.c stage017/awkfmt1.c
    for t in grep egrep fgrep ls true false; do ln -sf sh "$bin/$t"; done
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
    for t in sh grep egrep fgrep ls true false; do cp "$2" "$r/bin/$t"; done
    cp "$3" "$r/bin/sed"
    cp "$4" "$r/bin/awk"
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

# 部品 $2 の configure を dash と sh7 で走らせて比べる
configure() {
    n=$2 s=$repo_root/docs/external/gcc7/$2 x=
    g="$repo_root/tmp/g7/pre"
    lib="--with-gmp=$g --with-mpfr=$g --with-mpc=$g"
    tgt="--target=riscv32-unknown-elf --enable-languages=c,c++ --disable-nls --disable-bootstrap
         --disable-multilib --disable-shared --without-isl"
    case "$n" in
    gmp) s=$repo_root/docs/external/gmp x=--disable-assembly ;;
    mpfr | mpc) s=$repo_root/docs/external/$n x=$lib ;;
    top) s=$repo_root/docs/external/gcc7 x="$lib $tgt" ;;
    gcc) x="$lib $tgt" ;;
    libcpp | libdecnumber) x=$tgt ;;
    esac
    [ -f "$s/configure" ] || die "ソースが無い: $n (sh tools/fetch.sh)"
    w="$1/conf/$n"
    rm -rf "$w"
    mkdir -p "$w/dash" "$w/sh7" "$w/tools"
    for t in gcc g++ cc c++ as ld ar ranlib nm objdump strip perl make m4; do
        p=$(command -v $t) && ln -s "$p" "$w/tools/$t"
    done
    t=$(sh "$repo_root/docs/external/gcc7/config.guess")
    d=$(command -v "${DASH:-dash}")
    # shellcheck disable=SC2086
    (cd "$w/dash" && env -i PATH=/usr/bin:/bin CONFIG_SHELL="$d" "$d" "$s/configure" \
        --srcdir="$s" --build="$t" --host="$t" $x > log 2>&1) || die "dash の configure が落ちた: $n"
    rc=0
    # shellcheck disable=SC2086
    (cd "$w/sh7" && env -i PATH="$bin:$w/tools" CONFIG_SHELL="$bin/sh" "$bin/sh" "$s/configure" \
        --srcdir="$s" --build="$t" --host="$t" $x > log 2>&1) || { tail -3 "$w/sh7/log"; rc=1; }
    # 見出しはバイト単位で比べる。Makefile と画面の出力は道具の経路が違うので比べない
    h=0
    for f in $(cd "$w/dash" && find . -name '*.h' ! -name 'conftest*'); do
        h=$((h + 1))
        cmp "$w/dash/$f" "$w/sh7/$f" || rc=1
    done
    [ $rc = 0 ] && echo "ok    configure $n (検査 $(grep -c '^checking' "$w/sh7/log") 項目，見出し $h 個が一致)"
    return $rc
}

cmd=${1:-}
[ $# -lt 2 ] || case "$2" in /*) ;; *) w="$repo_root/$2"; shift 2; set -- "$cmd" "$w" "$@" ;; esac
case "$cmd" in
host) build_host ;;
want) want "$2" ;;
check-host) run_all "$2/host" "$bin:/usr/bin:/bin" "$bin/sh"; compare "$2" "$2/host" ;;
stone) stone "$2" "$3" "$4" "$5" ;;
configure)
    w=$2
    shift 2
    printf '%s\n' "$@" | xargs -P "$(nproc)" -n 1 sh tools/sh7.sh configure1 "$w" ;;
configure1) configure "$2" "$3" ;;
*) echo "usage: sh7.sh {host | want <作業> | check-host <作業> | stone <作業> <sh7> <sed5> <awk2> | configure <作業> <部品>...}" >&2; exit 2 ;;
esac
