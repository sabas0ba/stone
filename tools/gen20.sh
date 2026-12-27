#!/bin/sh
# GCC 7.5.0 の生成器 (gen*) を ncc2 で組む (docs/stage020-cxx.md 6 章)。
#
#   gen20.sh config      GMP・libiberty・gcc/ を stone の libc (libc30) と C++ の
#                        header (cxxrt1) で configure し，生成物を揃える
#   gen20.sh units <c|cxx>   生成器に要る単位の一覧 (「obj source」)
#   gen20.sh objs <c|cxx>    その単位をホスト版の ncc2 と nas1 で .o にし，表を出す
#
#   gen20.sh link <build/genX>   生成器を stone の OS の実行形式に組む
#   gen20.sh run <genX>...   生成器を組んで stone の OS で走らせ，host の g++ で組んだ
#                        ものの出力とバイト単位で比べる
#   gen20.sh iberty      組んだ libiberty を呼ぶ試験を stone の OS で走らせ，ホストの
#                        gcc で組んだものと比べる
#
# 先に tools/fetch.sh gcc7 / gmp / mpfr / mpc，tools/gcc7.sh build / units (host の
# g++ で組んだ基準) と tools/ncc20.sh host が要る。作業の置き場は tmp/gen20。
#
# configure は host で走らせる。host の size_t は 64 bit なので，cxxrt1 の operator
# new の宣言を g++ に受けさせるために -fpermissive を付ける (configure だけ)。答を stone に合わせる方法は GCC 4.7.4 の時
# (tools/gcc17.sh の configure) と同じで，見出しは stone のものだけを見せ，
# 語長は cache 変数で，関数の有無は libc30 の記号表から与える。
set -eu

repo_root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
cd "$repo_root"
# 取得物が symlink の先にあっても，生成物に残る経路が host の基準と揃うように解く
ext=$(cd "$repo_root/docs/external" 2> /dev/null && pwd -P) || {
    echo "gen20.sh: docs/external が無い (sh tools/fetch.sh gcc7 など)" >&2
    exit 1
}
src="$ext/gcc7"
work="$repo_root/tmp/gen20"
ref="$repo_root/tmp/g7"
libc="$repo_root/stage020/libc30/include"
cxx="$repo_root/stage020/cxxrt1/include"
h="$repo_root/tmp/ncc2/host"
HOSTCC=${HOSTCC:-gcc}
jobs=${STONE_GEN20_JOBS:-$(nproc)}

die() { echo "gen20.sh: $*" >&2; exit 1; }

# <作業> の下で <configure> を stone の libc に合わせて走らせる
configure() {
    d=$1
    conf=$2
    shift 2
    rm -rf "${work:?}/$d"
    mkdir -p "$work/$d"
    # shellcheck disable=SC2046
    (cd "$work/$d" && env CPPFLAGS="-nostdinc -isystem $libc" \
        ac_cv_sizeof_short=2 ac_cv_sizeof_int=4 ac_cv_sizeof_long=4 \
        ac_cv_sizeof_long_long=8 ac_cv_sizeof_void_p=4 ac_cv_sizeof_dev_t=4 \
        ac_cv_sizeof_ino_t=4 ac_cv_c_bigendian=no ac_cv_c_stack_direction=-1 \
        liberty_cv_uint64='unsigned long long' GMPINC="-I$work/gmp" \
        $(sh "$repo_root/tools/gcc17.sh" func-cache "$work" "$conf") \
        sh "$conf" "$@" > configure.log 2>&1) \
        || die "configure が落ちた ($work/$d/configure.log)"
    echo "configured $d" >&2
}

config() {
    [ -s "$ref/units.txt" ] || die "host で組んだ基準が無い (sh tools/gcc7.sh build; sh tools/gcc7.sh units)"
    mkdir -p "$work"
    sh tools/ncc20.sh lib "$work/lib"
    # libc30 が定義する関数。ncc2 の .o は標準の ELF なので host の readelf で読める
    readelf -Ws "$work/lib"/*.o 2> /dev/null \
        | awk '$4 == "FUNC" && $5 == "GLOBAL" && $7 != "UND" { print $8 }' | sort -u > "$work/libc.funcs"
    triple=$(sh "$src/config.guess")
    # gmp.h は limb を 32 bit にする。中身は使わない (GCC の system.h が読むだけ)
    rm -rf "$work/gmp"
    mkdir -p "$work/gmp"
    (cd "$work/gmp" && env ac_cv_sizeof_unsigned_long=4 ac_cv_sizeof_mp_limb_t=4 \
        ac_cv_sizeof_unsigned=4 ac_cv_sizeof_unsigned_short=2 ac_cv_sizeof_void_p=4 \
        sh "$ext/gmp/configure" --host=none-unknown-elf --build="$triple" \
        --disable-assembly --disable-shared CC="$HOSTCC" CC_FOR_BUILD="$HOSTCC" \
        > configure.log 2>&1) || die "gmp の configure が落ちた ($work/gmp/configure.log)"
    grep -q 'define GMP_LIMB_BITS *32$' "$work/gmp/gmp.h" || die "gmp.h の limb が 32 bit でない"
    configure libiberty "$src/libiberty/configure" --srcdir="$src/libiberty"
    configure libcpp "$src/libcpp/configure" --srcdir="$src/libcpp" --disable-nls \
        CXX="g++ -std=gnu++98 -nostdinc++ -isystem $cxx" CXXFLAGS='-O0 -w -fpermissive'
    configure gcc "$src/gcc/configure" --srcdir="$src/gcc" --build="$triple" --host="$triple" \
        --target=riscv32-unknown-elf --enable-languages=c,c++ --disable-plugin \
        --disable-nls --disable-shared CFLAGS='-O0 -w' CXXFLAGS='-O0 -w -fpermissive' \
        CXX="g++ -std=gnu++98 -nostdinc++ -isystem $cxx"
    # 生成器が読む生成物は，host の基準から写す。auto-host.h だけが stone の
    # libc に依る
    mv "$work/gcc/auto-host.h" "$work/auto-host.h"
    (cd "$ref/obj/gcc" && cp ./*.h ./*.c ./*.def gtyp-input.list "$work/gcc/" 2> /dev/null) || true
    mv "$work/auto-host.h" "$work/gcc/auto-host.h"
    mkdir -p "$work/gcc/build"
    cp "$ref/obj/gcc/build/gencondmd.c" "$work/gcc/build/"
    # libcpp の Makefile が作る 1 行の見出し
    echo '#define LOCALEDIR "/usr/local/share/locale"' > "$work/libcpp/localedir.h"
    [ -s "$work/gcc/options.h" ] || die "host の生成物が写せていない"
    echo "config: 関数 $(wc -l < "$work/libc.funcs") 個の libc に合わせた" >&2
}

# 生成器に結合される単位。host の結合では glibc が持つ関数 (getopt・fnmatch) を
# glibc から取っているので，libiberty のものを足す
units() {
    case "$1" in c) k=cc ;; cxx) k=cxx ;; *) die "units c|cxx" ;; esac
    {
    awk -v k="$k" '$1 ~ /^build\// && $2 == k { print $3, $4 }' "$ref/units.txt"
    if [ "$k" = cc ]; then
        printf 'libiberty/%s.o libiberty/%s.c\n' \
            getopt getopt getopt1 getopt1 fnmatch fnmatch
    fi
    } | sort -u
}

# 1 単位を .o にし，「obj 状態 大きさ」を出す
obj1() {
    k=$1; o=$2; s=$3
    case "$s" in
    libiberty/*) inc="-I$work/libiberty -I$src/include" ;;
    libcpp/*) inc="-I$work/libcpp -I$src/libcpp -I$src/include -I$src/libcpp/include" ;;
    *) inc="-I$work/gcc -I$src/gcc -I$src/include -I$src/libcpp/include -I$work/gmp" ;;
    esac
    f="$src/$s"
    [ -f "$f" ] || f="$work/gcc/$s"     # 生成した単位
    b="$work/obj/$(echo "${o%.o}" | tr / _)"
    lang="-x c -std=gnu89"; flag=
    if [ "$k" = cxx ]; then lang="-x c++ -std=gnu++98 -isystem $cxx"; flag='-x c++'; fi
    # 単位ごとの -D は，host で組んだ時の命令行から取る
    nr=$(awk -v o="$o" '$2 == o { print $4; exit }' "$ref/compiles.txt")
    set --
    if [ -n "$nr" ]; then
        defs=$(sed -n "${nr}p" "$ref/cmds.txt" | cut -f3)
        eval "set -- $defs"
        for a in "$@"; do
            shift
            case "$a" in -D*) set -- "$@" "$a" ;; esac
        done
    fi
    # shellcheck disable=SC2086
    if ! "$HOSTCC" -E $lang -undef -nostdinc -include "$repo_root/stage020/predef-ncc2.h" -DHAVE_CONFIG_H "$@" $inc -isystem "$libc" \
        -o "$b.i" "$f" 2> "$b.err"; then st=pp
    elif ! "$h/ncc2" $flag -o "$b.s" "$b.i" 2> "$b.err"; then st=ncc2
    elif ! "$h/nas1" -o "$b.o" "$b.s" 2> "$b.err"; then st=nas1
    else st=ok; fi
    if [ $st = ok ]; then
        printf '%s\tok\t%s\n' "$o" "$(wc -c < "$b.o")"
    else
        printf '%s\t%s\t%s\n' "$o" "$st" "$(head -n 1 "$b.err" | sed "s|$repo_root/||g")"
    fi
}

objs() {
    [ -s "$work/gcc/auto-host.h" ] || die "configure していない (gen20.sh config)"
    mkdir -p "$work/obj"
    units "$1" > "$work/units-$1.txt"
    sed "s|^|$1 |" "$work/units-$1.txt" | xargs -P "$jobs" -n 3 sh tools/gen20.sh obj1 \
        | LC_ALL=C sort > "$work/objs-$1.txt"
    cat "$work/objs-$1.txt"
    if [ "$1" = c ]; then
        # C の部品は libiberty だけである。host の build と同じく書庫にする
        rm -f "$work/libiberty.a"
        # shellcheck disable=SC2046
        "$h/nar1" rcs "$work/libiberty.a" $(awk -F'\t' '$2 == "ok" { print $1 }' "$work/objs-c.txt" \
            | sed "s|/|_|g; s|^|$work/obj/|")
    fi
    ! awk -F'\t' '$2 != "ok" { bad = 1 } END { exit !bad }' "$work/objs-$1.txt"
}

# 生成器 $1 (build/genX) を結合する。先に objs c と objs cxx が要る
link() {
    mkdir -p "$work/bin"
    # shellcheck disable=SC2046
    "$h/nld1" -T stage020/app30.lds -o "$work/bin/${1#build/}" "$work/lib/libc30_posix_crt0_s.o" \
        $(awk -v p="$1" '$1 == p && $2 == "cxx" { print $3 }' "$ref/units.txt" \
            | sed "s|/|_|g; s|^|$work/obj/|") \
        "$work/libiberty.a" "$work/lib/libc30.a" || die "結合できない: $1"
}

# 生成器ごとの走らせ方 (GCC の Makefile と同じ引数)。1 行が 1 回の走行で，
# 「出力の名前 引数...」。出力の名前が - なら，生成器が自分でファイルを作る。
# 入力のファイルは inputs が根に写す
md='s/gcc/common.md s/gcc/config/riscv/riscv.md'   # Makefile の md_file

runs() {
    case "$1" in
    gengenrtl) echo 'genrtl.h' ;;
    gencheck) echo 'tree-check.h' ;;
    genhooks)
        echo 'target-hooks-def.h "Target Hook"'
        echo 'c-target-hooks-def.h "C Target Hook"'
        echo 'common-target-hooks-def.h "Common Target Hook"'
        echo 'tm.texi -d tm.texi.in' ;;
    genchecksum) echo 'cc1-checksum.c genhooks.c tm.texi.in' ;;
    gengtype)
        echo '- -S s/gcc -I gtyp-input.list -w gtype.state'
        echo '- -r gtype.state' ;;
    genmodes)
        echo 'insn-modes.c'
        echo 'insn-modes.h -h'
        echo 'min-insn-modes.c -m' ;;
    genmddeps) echo "mddeps.mk $md" ;;
    genconstants) echo "insn-constants.h $md" ;;
    genenums) echo "insn-enums.c $md" ;;
    *) die "走らせ方を決めていない生成器: $1" ;;
    esac
}

inputs() {
    case "$1" in
    genhooks) cp "$src/gcc/doc/tm.texi.in" "$2/" ;;
    genchecksum) cp "$src/gcc/doc/tm.texi.in" "$src/gcc/genhooks.c" "$2/" ;;
    gengtype)
        # 並びにあるファイルを，元の木と同じ配置で s/ に写す
        sed "s|^$src/|s/|" "$work/gcc/gtyp-input.list" > "$2/gtyp-input.list"
        mkdir -p "$2/s/gcc"
        sed -n 's|^s/||p' "$2/gtyp-input.list" | sort -u | while read -r f; do
            n=$(echo "$f" | sed 's|^gcc/\.\./||')
            mkdir -p "$2/s/$(dirname "$n")"
            cp "$src/$n" "$2/s/$n"
        done
        grep '^[^s[][^/]*$' "$2/gtyp-input.list" | sort -u | while read -r f; do
            cp "$work/gcc/$f" "$2/"
        done ;;
    genmddeps | genconstants | genenums)
        # 機械の記述 (*.md) を，元の木と同じ配置で s/ に写す
        mkdir -p "$2/s/gcc/config/riscv"
        cp "$src/gcc/common.md" "$2/s/gcc/"
        cp "$src"/gcc/config/riscv/*.md "$2/s/gcc/config/riscv/" ;;
    esac
}

# 生成器を stone の OS の上で走らせ，host の g++ で組んだものの出力と比べる
run() {
    g=$1
    d="$work/run/$g"
    rm -rf "$d"
    mkdir -p "$d/root" "$d/host"
    link "build/$g"
    cp "$work/bin/$g" "$d/root/"
    inputs "$g" "$d/root"
    inputs "$g" "$d/host"
    runs "$g" | while read -r o args; do
        if [ "$o" = - ]; then echo "$g $args"; else echo "$g $args > $o"; fi
        echo "echo \"rc $o \$?\""
    done > "$d/root/go.sh"
    (cd "$d/host" && sed "s|^$g |$ref/obj/gcc/build/$g |" ../root/go.sh | sh > ../host.console)
    OS18_KERNEL=${OS18_KERNEL:-kernel32.bin} sh tools/os18.sh run "$d/root" "$d/out"
    rc=0
    cmp -s "$d/host.console" "$d/out.console" || { echo "FAIL  $g: 終了コードか端末の出力が違う"; rc=1; }
    if runs "$g" | grep -q '^- '; then
        # 生成器の作ったファイルすべて (入力も同じ名前で両方にある)
        n=0
        for f in $(cd "$d/host" && find . -type f); do
            [ -f "$d/root/$f" ] || n=$((n + 1))
            cmp -s "$d/host/$f" "$d/out/$f" || { echo "FAIL  $g: ${f#./}"; rc=1; }
        done
        [ "$rc" = 0 ] && echo "ok    $g ($n 個のファイル)"
        return $rc
    fi
    runs "$g" | { while read -r o args; do
        if cmp -s "$d/host/$o" "$d/out/$o"; then
            echo "ok    $g $args > $o ($(wc -c < "$d/host/$o") バイト)"
        else
            echo "FAIL  $g $args > $o"
            rc=1
        fi
    done; exit $rc; }
}

iberty() {
    d="$work/iberty"
    rm -rf "$d"
    mkdir -p "$d/root"
    t=tests/stage020/gcc/iberty.c
    hb=$(echo "$ref"/obj/build-*/libiberty)
    "$HOSTCC" -w -DHAVE_CONFIG_H -I"$hb" -I"$src/include" -funsigned-char -o "$d/host" "$t" \
        "$hb/libiberty.a" || die "ホストで組めない: $t"
    "$d/host" > "$d/host.out"
    "$HOSTCC" -E -std=gnu89 -undef -nostdinc -include stage020/predef-ncc2.h -DHAVE_CONFIG_H \
        -I"$work/libiberty" -I"$src/include" -isystem "$libc" -o "$d/t.i" "$t"
    "$h/ncc2" -o "$d/t.s" "$d/t.i"
    "$h/nas1" -o "$d/t.o" "$d/t.s"
    "$h/nld1" -T stage020/app30.lds -o "$d/root/t" "$work/lib/libc30_posix_crt0_s.o" "$d/t.o" \
        "$work/libiberty.a" "$work/lib/libc30.a"
    echo t > "$d/root/boot"
    OS18_KERNEL=${OS18_KERNEL:-kernel32.bin} sh tools/os18.sh run "$d/root" "$d/out"
    diff -u "$d/host.out" "$d/out.console" && echo "ok    iberty"
}

cmd=${1:-}
[ $# -gt 0 ] && shift
case "$cmd" in
config) config ;;
units) units "$1" ;;
obj1) obj1 "$@" ;;
objs) objs "$1" ;;
iberty) iberty ;;
link) link "$1" ;;
run)
    rc=0
    for g in "$@"; do run "$g" || rc=1; done
    exit $rc
    ;;
*) echo "usage: gen20.sh {config | units <c|cxx> | objs <c|cxx> | link <build/genX> | run <genX>... | iberty}" >&2; exit 2 ;;
esac
