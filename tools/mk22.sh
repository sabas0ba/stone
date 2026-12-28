#!/bin/sh
# mk22 (stage020/mk22.c) の確かめの駆動 (docs/stage020-cxx.md 6 章の H14)。
#
#   mk22.sh host            ホスト版を tmp/mk22/mk22 に組む (MK_HOST)
#   mk22.sh expect          tests/stage020/mk の期待をホストの GNU make 4.4.1 で作り直す
#   mk22.sh check-host <作業>
#                           tests/stage019/mk と tests/stage020/mk の記述をホスト版で走らせ，
#                           期待と比べる
#   mk22.sh stone <作業> <mk22> <sh7>
#                           tests/stage020/mk の記述を stone の OS の上で走らせ，期待と比べる
#   mk22.sh parts <作業>    GCC の部品と GMP・MPFR・MPC の Makefile を GNU make と mk22 の
#                           -n で読ませ，出力を比べる (<作業> は sh7.sh configure の作業の conf)
#   mk22.sh gcc <作業>      gcc/ の all を GNU make と mk22 で最後まで回し，命令の記録・画面の
#                           出力・作られた木を比べる。生成器だけを本物の gcc で訳し，ほかの
#                           訳しと結合は出力を置くだけの代役にする
#
# 比べる相手は GNU make 4.4.1 である。GNU make の名前は mk にそろえて走らせる。
set -eu

repo_root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
cd "$repo_root"
HOSTCC=${HOSTCC:-gcc}
GMAKE=${GMAKE:-$(command -v make)}
mk="$repo_root/tmp/mk22/mk22"
t=tests/stage020/mk

die() { echo "mk22.sh: $*" >&2; exit 1; }

host() {
    mkdir -p tmp/mk22/gnu tmp/mk22/our
    "$HOSTCC" -std=c89 -pedantic -Wno-long-long -Wall -Wextra -Werror -O1 \
        -D_XOPEN_SOURCE=700 -DMK_HOST -o "$mk" stage020/mk22.c
    # 知らせに出る名前をそろえる
    ln -sf "$GMAKE" tmp/mk22/gnu/mk
    ln -sf "$mk" tmp/mk22/our/mk
}

need_gmake() {
    case "$("$GMAKE" --version 2> /dev/null | head -1)" in
    'GNU Make 4.4.1') ;;
    *) die "GNU make 4.4.1 が要る: $GMAKE" ;;
    esac
}

# 階層 $1 に記述の要るものを置く
files() {
    mkdir -p "$1/d1" "$1/d2"
    cp "$t"/*.mk "$1/"
    for f in s1.q s1.x s2.x a.q b.q p.q p.x n.q d1/v1.x d2/v1.x d2/v2.x; do echo "$f" > "$1/$f"; done
}

# 記述を make $1 で階層 $2 の中で走らせる。rm の行は GNU make の内部の順なので語を並べ直す
run_suffix() {
    files "$2"
    (
        cd "$2"
        for a in "" "" "-n -B"; do
            echo "== $a"
            # shellcheck disable=SC2086
            "$1" --no-print-directory -f suffix.mk $a 2>&1 || echo "rc $?"
        done
        ls
    ) | sorted_rm
}

sorted_rm() {
    while IFS= read -r l; do
        case "$l" in
        'rm '*) echo "$l" | tr ' ' '\n' | LC_ALL=C sort | tr '\n' ' '; echo ;;
        *) printf '%s\n' "$l" ;;
        esac
    done
}

expect() {
    need_gmake
    host
    d=$(mktemp -d "$repo_root/tmp/mk22/e.XXXXXX")
    run_suffix "$repo_root/tmp/mk22/gnu/mk" "$d" | sed "s|$repo_root/tmp/mk22/gnu/mk|MAKE|g" > "$t/suffix.expect"
}

check_host() {
    host
    mkdir -p "$1"
    d=$(mktemp -d "$1/h.XXXXXX")
    rc=0
    run_suffix "$repo_root/tmp/mk22/our/mk" "$d/new" | sed "s|$repo_root/tmp/mk22/our/mk|MAKE|g" > "$d/suffix.out"
    cmp "$t/suffix.expect" "$d/suffix.out" || rc=1
    # mk21 の試験 (tests/stage019/mk) も同じ結果になる
    mkdir -p "$d/old/out"
    cp -r tests/stage019/mk/. "$d/old/"
    for n in vars rules uptodate dryrun env; do
        f=-s
        [ "$n" != dryrun ] || f=-n
        (cd "$d/old" && "$repo_root/tmp/mk22/our/mk" "$f" -f "$n.mk") > "$d/$n.out" 2>&1 || rc=1
        cmp "tests/stage019/mk/$n.expect" "$d/$n.out" || rc=1
    done
    return $rc
}

stone() {
    r=$1/root
    rm -rf "$1"
    mkdir -p "$r/bin"
    files "$r/t"
    cp "$2" "$r/bin/make"
    cp "$3" "$r/bin/sh"
    cat > "$r/all.sh" <<'END'
PATH=/bin
export PATH
cd /t
for a in "" "" "-n -B"; do
    echo "== $a"
    make --no-print-directory -f suffix.mk $a 2>&1 || echo "rc $?"
done
ls
END
    echo '/bin/sh /all.sh' > "$r/boot"
    OS18_KERNEL=${OS18_KERNEL:-kernel33.bin} sh tools/os18.sh run "$r" "$1/out"
    # stone の mk22 は cat などの道具を sh7 の組込みで走らせる
    sed 's/^make -f/MAKE -f/' "$1/out.console" | sorted_rm > "$1/suffix.out"
    cmp "$t/suffix.expect" "$1/suffix.out" || { diff "$t/suffix.expect" "$1/suffix.out" | head -20; return 1; }
}

# 部品 $2 (設定だけ済んだ階層) を -n で読ませる
part() {
    n=$(basename "$(dirname "$1")")
    o="$2/$n"
    for k in gnu our; do
        (cd "$1" && "$repo_root/tmp/mk22/$k/mk" -n all MAKEINFO=true CXX=g++ MAKE_HOST=host) > "$o.$k" 2> "$o.$k.err" || {
            echo "FAIL  $n ($k): $(tail -1 "$o.$k.err")"
            return 1
        }
        sed "s|$repo_root/tmp/mk22/$k/mk|MAKE|g" "$o.$k" > "$o.$k.n"
    done
    cmp "$o.gnu.n" "$o.our.n" && echo "ok    $n ($(grep -c . "$o.our.n") 行)"
}

parts() {
    need_gmake
    host
    mkdir -p "$1/parts"
    pids=
    for p in libcpp libdecnumber libbacktrace zlib gmp mpfr mpc; do
        [ -f "$1/$p/dash/Makefile" ] || die "設定した部品が無い: $1/$p (sh tools/sh7.sh configure <作業> $p)"
        part "$1/$p/dash" "$1/parts" &
        pids="$pids $!"
    done
    rc=0
    for p in $pids; do wait "$p" || rc=1; done
    return $rc
}

# gcc/ を回す側 $2 (gnu か our)。設定の結果と，先に組む書庫は tools/gcc7.sh の build のもの
gcc_one() {
    w="$1/$2"
    o="$repo_root/tmp/g7/obj"
    mkdir -p "$w/gcc"
    # 設定で作られるものだけを写す
    for f in Makefile Make-hooks as auto-host.h collect-ld config.log config.status configargs.h \
        configure.lineno cstamp-h gcc-driver-name.h nm option-includes.mk plugin-version.h; do
        [ ! -f "$o/gcc/$f" ] || cp -p "$o/gcc/$f" "$w/gcc/"
    done
    (cd "$o/gcc" && find . -type d) | while read -r f; do mkdir -p "$w/gcc/$f"; done
    b=$(basename "$(echo "$o"/build-*)")
    cp -r "$o/$b" "$w/"
    for f in libiberty libcpp libdecnumber libbacktrace libbacktrace/.libs zlib; do
        mkdir -p "$w/$f"
        for g in "$o/$f"/*.a "$o/$f"/*.la "$o/$f"/*.h; do [ ! -f "$g" ] || cp -p "$g" "$w/$f/"; done
    done
    FAKELOG="$w.log"
    export FAKELOG
    : > "$FAKELOG"
    c="$repo_root/tmp/mk22/fake"
    (cd "$w/gcc" && "$repo_root/tmp/mk22/$2/mk" all MAKEINFO=true CC="$c/gcc" CXX="$c/g++" \
        CC_FOR_BUILD="$c/gcc" CXX_FOR_BUILD="$c/g++") > "$w.out" 2> "$w.err"
}

gcc_all() {
    need_gmake
    [ -f tmp/g7/obj/gcc/Makefile ] || die "GCC の基準が無い (sh tools/gcc7.sh build)"
    host
    mkdir -p tmp/mk22/fake
    cat > tmp/mk22/fake/gcc <<'END'
#!/bin/sh
real=${0##*/}
echo "$real $*" >> "$FAKELOG"
PATH=${PATH#*/fake:}
out='' mf='' prev=''
for a in "$@"; do
    case "$prev" in -o) out=$a ;; -MF) mf=$a ;; esac
    prev=$a
done
case "$out" in
build/*) exec "$real" -O0 -w "$@" ;;
'') exec "$real" "$@" ;;
esac
printf '#!/bin/sh\nexit 0\n' > "$out"
chmod +x "$out"
[ -z "$mf" ] || echo "$out:" > "$mf"
END
    chmod +x tmp/mk22/fake/gcc
    cp tmp/mk22/fake/gcc tmp/mk22/fake/g++
    d="$1"
    [ ! -e "$d" ] || die "作業の置き場が既にある: $d"
    mkdir -p "$d"
    d=$(cd "$d" && pwd)
    gcc_one "$d" gnu & g=$!
    gcc_one "$d" our & m=$!
    rc=0
    wait "$g" || { echo "FAIL  GNU make: $(tail -1 "$d/gnu.err")"; rc=1; }
    wait "$m" || { echo "FAIL  mk22: $(tail -1 "$d/our.err")"; rc=1; }
    for x in log out err; do
        for k in gnu our; do
            sed "s|$repo_root/tmp/mk22/$k/mk|MAKE|g; s|$d/$k/|W/|g" "$d/$k.$x" | sorted_rm > "$d/$k.$x.n"
        done
        cmp "$d/gnu.$x.n" "$d/our.$x.n" || rc=1
    done
    diff -rq "$d/gnu" "$d/our" > "$d/tree" || { rc=1; head -5 "$d/tree"; }
    [ "$rc" = 0 ] || return 1
    echo "gcc: 訳しと結合 $(grep -c . "$d/our.log") 回，画面の出力 $(grep -c . "$d/our.out") 行，木 $(find "$d/our" -type f | grep -c .) ファイルが GNU make と一致する"
}

cmd=${1:-}
[ $# -eq 0 ] || shift
case "$cmd" in
host) host ;;
expect) expect ;;
check-host) check_host "$1" ;;
stone) stone "$1" "$2" "$3" ;;
parts) parts "$1" ;;
gcc) gcc_all "$1" ;;
*)
    sed -n '3,18p' "$0" >&2
    exit 2
    ;;
esac
