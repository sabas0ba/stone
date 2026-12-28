#!/bin/sh
# GCC 7.5.0 の生成器 (gen*) を ncc2 で組む (docs/stage020-cxx.md 6 章)。
#
#   gen20.sh config      GMP・libiberty・gcc/ を stone の libc (libc30) と C++ の
#                        header (cxxrt1) で configure し，生成物を揃える
#   gen20.sh units <c|cxx|cc1|cc1plus|cc1c>  単位の一覧 (「obj source」)。c と cxx は生成器に要るもの，
#                        cc1 は cc1 の C++ の単位，cc1plus は cc1plus だけが使う
#                        C++ の単位，cc1c は cc1 と cc1plus に結合する C の単位
#   gen20.sh objs <c|cxx|cc1|cc1plus|cc1c>   その単位をホスト版の ncc2 と nas2 で .o にし，表を出す
#
#   gen20.sh link <build/genX>   生成器を stone の OS の実行形式に組む
#   gen20.sh link-cc1 | link-cc1plus
#                        cc1 か cc1plus を stone の OS の実行形式に組む (tmp/gen20/bin/)
#   gen20.sh self        cc1 の単位すべてを stone の OS の上の ncc2 と nas2 で訳し，
#                        .o を host 版の道具のものと比べる。途中から続けられる
#   gen20.sh self-link   cc1 を stone の OS の上の nar1 と nld2 で結合し，host 版の道具の
#                        cc1 と比べる
#   gen20.sh cc1 | cc1plus "<選択肢>" [<file>...]
#                        cc1 か cc1plus を stone の OS で走らせ，.s と診断を host の cc1 と比べる
#   gen20.sh gcc-run "<選択肢>"
#                        GCC の出力を nas2 と nld2 で組み，stone の OS で走らせる
#   gen20.sh boot        cc1 と cc1plus を GCC 7.5.0 自身で訳した実行形式にする
#                        (tmp/gen20/bin/{cc1,cc1plus}.gcc)。cc1.gcc などの名前で上の cc1 と
#                        同じように走らせて比べられる
#   gen20.sh stage3      boot で作った cc1 と cc1plus を stone の OS の上で走らせ，自分自身の
#                        単位をすべて訳して .o を比べる。途中から続けられる
#   gen20.sh src [<gcc7 からの相対のソース>...]
#                        boot で作った cc1plus に，stone の OS の上で前処理から訳させる
#   gen20.sh link-driver xgcc・xg++・collect2 を stone の OS の実行形式に組む
#   gen20.sh driver      それらを stone の OS で走らせ，1 つの命令でソースから実行形式まで作る
#   gen20.sh libgcc      libgcc.a と crtbegin.o・crtend.o を作る
#   gen20.sh installed   GCC を /usr/local に据え付けた形の stone の OS で，gcc と g++ を走らせる
#   gen20.sh libgcc-self 据え付けた gcc に，stone の OS の上で libgcc を作らせて比べる
#   gen20.sh autoconf    据え付けた gcc と stone のシェルで，libiberty を configure と make で組む
#   gen20.sh gcc-conf    gcc/ の configure を stone の OS の上で走らせ，auto-host.h を比べる
#   gen20.sh parts-self <部品>...
#                        libcpp などを stone の OS の上の configure と make で組み，.o を
#                        boot のものと比べる
#   gen20.sh gcc-gen     gcc/ の生成器を stone の OS の上の make で組んで走らせ，出力を比べる
#   gen20.sh run all|<genX>...   生成器を組んで stone の OS で走らせ，host の g++ で組んだ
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
work=${STONE_GEN20_WORK:-$repo_root/tmp/gen20}      # 別の作業領域を使う時は絶対経路で渡す
ref="$repo_root/tmp/g7"
libc="$repo_root/stage020/libc30/include"
cxx="$repo_root/stage020/cxxrt1/include"
h="$repo_root/tmp/ncc2/host"
HOSTCC=${HOSTCC:-gcc}
HOSTCXX=${HOSTCXX:-g++}
jobs=${STONE_GEN20_JOBS:-$(nproc)}

self_max=${STONE_GEN20_SELF_MAX:-8000000}   # self の 1 束の，前処理した大きさの合計
stage3_max=${STONE_GEN20_STAGE3_MAX:-4000000}   # 同じく stage3 の 1 束
# gimple-match は，stone の上の cc1plus -O2 で 850 秒ほどかかる。QEMU の既定の打切り
# (900 秒) では並べて走らせた時に足りない
export STONE_QEMU_TIMEOUT="${STONE_QEMU_TIMEOUT:-3600}"
run_jobs=${STONE_GEN20_RUN_JOBS:-2}     # 同時に動かす QEMU の数
all_gens='gengenrtl genchecksum genhooks gengtype gencheck genmodes genconstants
    genenums genmddeps gencfn-macros genmatch genattr genattr-common gencodes
    genconditions gencondmd genconfig genemit genextract genflags genopinit
    genoutput genpeep genpreds gentarget-def genattrtab genautomata genrecog'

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
    # shellcheck disable=SC2016
    printf 'print-%%:\n\t$(info $($*))@:\n' > "$work/print.mk"    # makevar が使う
    sh tools/ncc20.sh lib "$work/lib"
    # libc30 が定義する関数。ncc2 の .o は標準の ELF なので host の readelf で読める
    readelf -Ws "$work/lib"/*.o 2> /dev/null \
        | awk '$4 == "FUNC" && $5 == "GLOBAL" && $7 != "UND" { print $8 }' | sort -u > "$work/libc.funcs"
    triple=$(sh "$src/config.guess")
    # GMP は limb を 32 bit にし，機械語を使わない構成にする
    rm -rf "$work/gmp"
    mkdir -p "$work/gmp"
    # shellcheck disable=SC2046
    (cd "$work/gmp" && env CPPFLAGS="-nostdinc -isystem $libc" \
        ac_cv_sizeof_unsigned_long=4 ac_cv_sizeof_mp_limb_t=4 \
        ac_cv_sizeof_unsigned=4 ac_cv_sizeof_unsigned_short=2 ac_cv_sizeof_void_p=4 \
        $(sh "$repo_root/tools/gcc17.sh" func-cache "$work" "$ext/gmp/configure") \
        sh "$ext/gmp/configure" --host=none-unknown-elf --build="$triple" \
        --disable-assembly --disable-shared CC="$HOSTCC" CC_FOR_BUILD="$HOSTCC" \
        > configure.log 2>&1) || die "gmp の configure が落ちた ($work/gmp/configure.log)"
    grep -q 'define GMP_LIMB_BITS *32$' "$work/gmp/gmp.h" || die "gmp.h の limb が 32 bit でない"
    configure libiberty "$src/libiberty/configure" --srcdir="$src/libiberty"
    configure libcpp "$src/libcpp/configure" --srcdir="$src/libcpp" --disable-nls \
        CXX="g++ -std=gnu++98 -nostdinc++ -isystem $cxx" CXXFLAGS='-O0 -w -fpermissive'
    configure libdecnumber "$src/libdecnumber/configure" --srcdir="$src/libdecnumber" \
        --target=riscv32-unknown-elf
    # ncc2 は __sync_* と __atomic_* の組込みを持たない (スレッドは無い)
    libbacktrace_cv_sys_sync=no libbacktrace_cv_sys_atomic=no
    export libbacktrace_cv_sys_sync libbacktrace_cv_sys_atomic
    configure libbacktrace "$src/libbacktrace/configure" --srcdir="$src/libbacktrace" \
        --host="$triple" --disable-shared
    # 表の生成物。生成する側は host の cc で組む
    make -C "$work/gmp" fac_table.h sieve_table.h fib_table.h mpn/fib_table.c \
        mp_bases.h mpn/mp_bases.c trialdivtab.h mpn/jacobitab.h mpn/perfsqr.h \
        > "$work/gmp/gen.log" 2>&1 || die "gmp の表が作れない ($work/gmp/gen.log)"
    # MPFR と MPC の configure は GMP に結合できるかを試すので，その試験にだけ
    # host の基準が組んだ書庫 (tmp/g7/pre) を使う。訳す時の gmp.h は上のもの
    for d in mpfr mpc; do
        rm -rf "${work:?}/$d"
        mkdir -p "$work/$d"
        # shellcheck disable=SC2046
        (cd "$work/$d" && env LDFLAGS="-L$ref/pre/lib" ac_cv_sizeof_long=4 ac_cv_sizeof_int=4 \
            CPPFLAGS="-nostdinc -isystem $libc -I$work/gmp -I$ext/mpfr/src" \
            $(sh "$repo_root/tools/gcc17.sh" func-cache "$work" "$ext/$d/configure") \
            mpfr_cv_c_long_double_format=double \
            sh "$ext/$d/configure" --host=none-unknown-elf --build="$triple" --disable-shared \
            CC="$HOSTCC" > configure.log 2>&1) || die "$d の configure が落ちた ($work/$d/configure.log)"
        echo "configured $d" >&2
    done
    make -C "$work/mpfr/src" mparam.h > "$work/mpfr/gen.log" 2>&1 \
        || die "mpfr の生成物が作れない ($work/mpfr/gen.log)"
    # libc30 の mmap は malloc した領域を返し，ページ境界に揃わない。configure は
    # OS の名前だけで使えると決めるので，使えないと言う (ggc-page は malloc を使う)
    gcc_cv_func_mmap_file=no gcc_cv_func_mmap_anon=no gcc_cv_func_mmap_dev_zero=no
    export gcc_cv_func_mmap_file gcc_cv_func_mmap_anon gcc_cv_func_mmap_dev_zero
    configure gcc "$src/gcc/configure" --srcdir="$src/gcc" --build="$triple" --host="$triple" \
        --target=riscv32-unknown-elf --enable-languages=c,c++ --disable-plugin \
        --disable-nls --disable-shared CFLAGS='-O0 -w' CXXFLAGS='-O0 -w -fpermissive' \
        CXX="g++ -std=gnu++98 -nostdinc++ -isystem $cxx"
    # 生成器が読む生成物は，host の基準から写す。auto-host.h だけが stone の
    # libc に依る
    mv "$work/gcc/auto-host.h" "$work/auto-host.h"
    (cd "$ref/obj/gcc" && cp ./*.h ./*.c ./*.def gtyp-input.list "$work/gcc/" 2> /dev/null) || true
    mv "$work/auto-host.h" "$work/gcc/auto-host.h"
    mkdir -p "$work/gcc/build" "$work/gcc/common" "$work/gcc/c-family"
    cp "$ref/obj/gcc/params.list" "$work/gcc/"
    cp "$ref/obj/gcc/common/common-target-hooks-def.h" "$work/gcc/common/"
    cp "$ref/obj/gcc/c-family/c-target-hooks-def.h" "$work/gcc/c-family/"
    cp "$ref/obj/gcc/build/gencondmd.c" "$work/gcc/build/"
    # libcpp の Makefile が作る 1 行の見出し
    echo '#define LOCALEDIR "/usr/local/share/locale"' > "$work/libcpp/localedir.h"
    [ -s "$work/gcc/options.h" ] || die "host の生成物が写せていない"
    echo "config: 関数 $(wc -l < "$work/libc.funcs") 個の libc に合わせた" >&2
}

# 生成器に結合される単位。host の結合では glibc が持つ関数 (getopt・fnmatch) を
# glibc から取っているので，libiberty のものを足す
units() {
    case "$1" in c) k=cc ;; cxx) k=cxx ;; cc1) awk '$1 == "cc1" && $2 == "cxx" { print $3, $4 }' "$ref/units.txt" | sort -u; return ;;
    cc1plus) awk '$2 != "cxx" { next } $1 == "cc1" { in_cc1[$3] = 1 } $1 == "cc1plus" { u[$3] = $4 }
                  END { for (o in u) if (!(o in in_cc1)) print o, u[o] }' "$ref/units.txt" | sort; return ;;
    cc1c) cc1c_units; return ;;
    # ドライバ (xgcc・xg++・collect2) のうち cc1 と重ならない単位。C++ と C に分ける
    drv) awk '$2 != "cxx" { next } $1 == "cc1" { in_cc1[$3] = 1 }
              $1 ~ /^(xgcc|xg\+\+|Tcollect2)$/ { u[$3] = $4 }
              END { for (o in u) if (!(o in in_cc1)) print o, u[o] }' "$ref/units.txt" | sort; return ;;
    # 子の起動は，fork を使わない DJGPP の実装 (libc30 の process.h) にする
    drvc) for u in pex-djgpp pex-common make-temp-file mkstemps regex strverscmp unlink-if-ordinary; do
              echo "libiberty/$u.o libiberty/$u.c"; done; return ;;
    *) die "units c|cxx|cc1|cc1plus|cc1c|drv|drvc" ;; esac
    {
    awk -v k="$k" '$1 ~ /^build\// && $2 == k { print $3, $4 }' "$ref/units.txt"
    if [ "$k" = cc ]; then
        printf 'libiberty/%s.o libiberty/%s.c\n' \
            getopt getopt getopt1 getopt1 fnmatch fnmatch
    fi
    } | sort -u
}

# configure した Makefile $1 の変数 $2 の値
makevar() {
    make -s -C "$(dirname "$1")" -f "$(basename "$1")" -f "$work/print.mk" "print-$2"
}

# cc1 に結合する C の単位。libiberty・libbacktrace は configure が選んだ単位，
# libdecnumber・zlib は host の cc1 と同じ単位，GMP・MPFR・MPC は書庫のすべて
cc1c_units() {
    # shellcheck disable=SC2016
    {
    # libiberty は host の cc1 と同じ単位，生成器が使う単位と，libc30 に無い関数
    units c
    echo libiberty/strsignal.o libiberty/strsignal.c
    awk '$1 == "cc1" && $2 == "cc" && $3 ~ /^(libiberty|libdecnumber|zlib)/ { print $3, $4 }' \
        "$ref/units.txt"
    { echo dwarf.c fileline.c posix.c sort.c state.c
      for v in BACKTRACE_FILE FORMAT_FILE VIEW_FILE ALLOC_FILE; do
          makevar "$work/libbacktrace/Makefile" $v
      done
    } | tr ' ' '\n' | sed -n 's,^\(.*\)\.[a-z]*$,libbacktrace/\1.o libbacktrace/\1.c,p'
    { echo tal-reent.c
      for v in libgmp_la_SOURCES MPF_OBJECTS MPZ_OBJECTS MPQ_OBJECTS PRINTF_OBJECTS \
               SCANF_OBJECTS RANDOM_OBJECTS; do makevar "$work/gmp/Makefile" $v; done
      { makevar "$work/gmp/mpn/Makefile" OFILES
        makevar "$work/gmp/mpn/Makefile" nodist_libmpn_la_OBJECTS; } | tr ' ' '\n' | sed 's,^\(..*\)$,mpn/\1,'
    } | tr ' ' '\n' | sed -n 's,\$U,,; s,^\(.*\)\.\(c\|lo\)$,gmp/\1.o gmp/\1.c,p'
    makevar "$work/mpfr/src/Makefile" libmpfr_la_SOURCES | tr ' ' '\n' \
        | sed -n 's|^\(.*\)\.c$|mpfr/\1.o mpfr/src/\1.c|p'
    makevar "$work/mpc/src/Makefile" libmpc_la_SOURCES | tr ' ' '\n' \
        | sed -n 's|^\(.*\)\.c$|mpc/\1.o mpc/src/\1.c|p'
    } | sort -u
}

# 1 単位を .o にし，「obj 状態 大きさ」を出す
obj1() {
    k=$1; o=$2; s=$3
    case "$s" in
    libiberty/*) inc="-I$work/libiberty -I$src/include" ;;
    libdecnumber/*) inc="-I$work/libdecnumber -I$src/libdecnumber" ;;
    libbacktrace/*) inc="-I$work/libbacktrace -I$src/libbacktrace -I$src/include" ;;
    zlib/*) inc="-I$src/zlib" ;;
    gmp/*) inc="-I$work/gmp -I$work/gmp/mpn -I$ext/gmp -I$ext/gmp/mpn" ;;
    mpfr/*) inc="-I$work/mpfr/src -I$ext/mpfr/src -I$work/gmp" ;;
    mpc/*) inc="-I$work/mpc -I$ext/mpc/src -I$ext/mpfr/src -I$work/gmp" ;;
    libcpp/*) inc="-I$work/libcpp -I$src/libcpp -I$src/include -I$src/libcpp/include" ;;
    *) inc="-I$work/gcc -I$src/gcc -I$src/include -I$src/libcpp/include -I$work/gmp
        -I$ext/mpfr/src -I$ext/mpc/src -I$src/libdecnumber -I$src/libdecnumber/dpd
        -I$work/libdecnumber -I$src/libbacktrace -I$work/libbacktrace -I$src/zlib" ;;
    esac
    f="$src/$s"
    case "$s" in
    gmp/* | mpfr/* | mpc/*)             # 生成した単位を先に見る
        f="$work/$s"
        [ -f "$f" ] || f="$ext/$s" ;;
    esac
    [ -f "$f" ] || f="$work/gcc/$s"     # 生成した単位
    b="$work/obj/$(echo "${o%.o}" | tr / _)"
    lang="-x c -std=gnu89"; flag=
    case "$k" in cxx | cc1 | cc1plus | drv) lang="-x c++ -std=gnu++98 -isystem $cxx"; flag='-x c++' ;; esac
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
    case "$s" in
    gmp/mpn/*) set -- -DHAVE_CONFIG_H -D__GMP_WITHIN_GMP "-DOPERATION_$(basename "$s" .c)" ;;
    gmp/*) set -- -DHAVE_CONFIG_H -D__GMP_WITHIN_GMP ;;
    mpfr/*) eval "set -- $(makevar "$work/mpfr/src/Makefile" DEFS)" ;;  # config.h を持たない
    # DJGPP の <fcntl.h> が持つ名前。stone のファイルに文字と 2 進の別は無い
    libiberty/pex-djgpp.c) set -- -DHAVE_CONFIG_H -DO_BINARY=0 -DO_TEXT=0 ;;
    *) set -- -DHAVE_CONFIG_H "$@" ;;
    esac
    # long double の関数は cc1 からは呼ばれないが，要る関数と同じ単位に入っている。
    # ncc2 は binary128 を扱わないので，double と同じ型として訳す
    case "$s" in gmp/* | mpfr/* | mpc/*) flag=-mlong-double-64 ;; esac
    # shellcheck disable=SC2086
    if ! "$HOSTCC" -E $lang -undef -nostdinc -include "$repo_root/stage020/predef-ncc2.h" "$@" $inc -isystem "$libc" \
        -o "$b.i" "$f" 2> "$b.err"; then st=pp
    elif ! "$h/ncc2" $flag -o "$b.s" "$b.i" 2> "$b.err"; then st=ncc2
    elif ! "$h/nas2" -o "$b.o" "$b.s" 2> "$b.err"; then st=nas2
    else st=ok; fi
    if [ $st = ok ]; then
        printf '%s\tok\t%s\n' "$o" "$(wc -c < "$b.o")"
    else
        printf '%s\t%s\t%s\n' "$o" "$st" "$(head -n 1 "$b.err" | sed "s|$repo_root/||g")"
    fi
}

# 表 $1 のうち訳せた単位の .o の経路
oklist() {
    awk -F'\t' '$2 == "ok" { print $1 }' "$1" | sed "s|/|_|g; s|^|$work/obj/|"
}

objs() {
    [ -s "$work/gcc/auto-host.h" ] || die "configure していない (gen20.sh config)"
    mkdir -p "$work/obj"
    units "$1" > "$work/units-$1.txt"
    sed "s|^|$1 |" "$work/units-$1.txt" | xargs -P "$jobs" -n 3 sh tools/gen20.sh obj1 \
        | LC_ALL=C sort > "$work/objs-$1.txt"
    cat "$work/objs-$1.txt"
    if [ "$1" = cc1c ]; then
        rm -f "$work/cc1lib.a"
        # shellcheck disable=SC2046
        "$h/nar1" rcs "$work/cc1lib.a" $(oklist "$work/objs-cc1c.txt")
    fi
    if [ "$1" = c ]; then
        # C の部品は libiberty だけである。host の build と同じく書庫にする
        rm -f "$work/libiberty.a"
        # shellcheck disable=SC2046
        "$h/nar1" rcs "$work/libiberty.a" $(oklist "$work/objs-c.txt")
    fi
    ! awk -F'\t' '$2 != "ok" { bad = 1 } END { exit !bad }' "$work/objs-$1.txt"
}

# 実行形式 $1 (cc1・cc1plus・xgcc など) に結合する C++ の単位の .o
prog_objs() {
    cat "$work"/objs-cc1.txt "$work"/objs-cc1plus.txt "$work"/objs-drv.txt 2> /dev/null > "$work/objs-all.txt" || true
    awk -v p="$1" 'FNR == NR { if ($1 == p && $2 == "cxx") u[$3] = 1; next } $1 in u' \
        "$ref/units.txt" "$work/objs-all.txt" > "$work/objs-of-$1.txt"
    oklist "$work/objs-of-$1.txt"
}

# cc1 か cc1plus ($1) を結合する。先に objs cc1・cc1c (cc1plus なら cc1plus も) が要る
link_cc1() {
    mkdir -p "$work/bin"
    # shellcheck disable=SC2046
    "$h/nld2" -T stage020/app30.lds -o "$work/bin/$1" "$work/lib/libc30_posix_crt0_s.o" \
        $(prog_objs "$1") "$work/cc1lib.a" "$work/lib/libc30.a" \
        || die "結合できない: $1"
    echo "$1: $(wc -c < "$work/bin/$1") バイト"
}

# xgcc・xg++・collect2 を結合する。先に objs cc1・cc1c・drv・drvc が要る
link_driver() {
    mkdir -p "$work/bin"
    for p in xgcc xg++ Tcollect2; do
        # shellcheck disable=SC2046
        "$h/nld2" -T stage020/app30.lds -o "$work/bin/${p#T}" "$work/lib/libc30_posix_crt0_s.o" \
            $(prog_objs "$p") $(oklist "$work/objs-drvc.txt") "$work/cc1lib.a" "$work/lib/libc30.a" \
            || die "結合できない: $p"
        echo "${p#T}: $(wc -c < "$work/bin/${p#T}") バイト"
    done
}

# GCC のドライバを stone の OS で走らせる。C と C++ の試験を 1 つずつの命令で訳し，
# 組み，結合して走らせ，.expect・host の g++ の出力と比べる。誤ったソースの診断と
# 終了コードは host の xgcc と比べる。as と ld は nas2 と nld2 である
driver() {
    d="$work/driver"
    rm -rf "$d"
    mkdir -p "$d/root/tmp" "$d/root/inc" "$d/host"
    cp "$work/bin/xgcc" "$work/bin/xg++" "$work/bin/collect2" "$d/root/"
    cp "$work/bin/cc1.gcc" "$d/root/cc1"
    cp "$work/bin/cc1plus.gcc" "$d/root/cc1plus"
    sh tools/ncc20.sh app "$work/lib" "$d/as" stage020/nas2.c
    sh tools/ncc20.sh app "$work/lib" "$d/ld" stage020/nld2.c
    cp "$d/as" "$d/ld" "$work/lib/libc30.a" stage020/app30.lds tests/stage018/c/abi.s "$d/root/"
    cp "$work/lib/libc30_posix_crt0_s.o" "$d/root/crt0.o"
    cp -r "$libc" "$d/root/inc/c"
    cp -r "$cxx" "$d/root/inc/cxx"
    find "$d/root/inc" -name '*.license' -exec rm -f {} +
    # 前置部と書庫を自分で渡す。既定の -lgcc -lc と crt0.o の探索は使わない
    f='-B/ -march=rv32ima -mabi=ilp32 -O2 -w -nostdinc'
    l='-nostdlib -T app30.lds crt0.o'
    {
        echo 'xgcc -dumpversion'
        for t in tests/stage018/c/*.c tests/stage020/c/*.c; do
            b=$(basename "$t" .c) x=
            cp "$t" "$d/root/"
            [ "$b" = abi ] && x=' abi.s'
            echo "xgcc $f $l -o $b $b.c$x libc30.a"
            echo "$b > $b.out"
            echo "echo \"rc \$?\" >> $b.out"
        done
        # C++ は前処理もさせる。-c と結合を分ける
        for t in tests/stage020/libc/class.cc tests/stage020/libc/tmpl.cc; do
            b=$(basename "$t" .cc)
            cp "$t" "$d/root/"
            "$HOSTCXX" -std=gnu++98 -w -funsigned-char -fno-exceptions -fno-rtti -o "$d/$b" "$t" \
                || die "ホストで組めない: $t"
            (cd "$d" && "./$b" > "$b.want")
            echo "xg++ $f -std=gnu++98 -fno-exceptions -fno-rtti -isystem inc/cxx -isystem inc/c -c $b.cc"
            echo "xg++ $f $l -o $b $b.o libc30.a"
            echo "$b > $b.out"
        done
    } > "$d/root/go.sh"
    # 誤りの診断。host と同じ命令を走らせる
    printf 'int f (void) { return x; }\n' > "$d/root/bad.c"
    printf '#include "none.h"\n' > "$d/root/bad2.c"
    printf 'struct s { int a; };\nint f (s *p) { return p->b; }\n' > "$d/root/bad3.cc"
    cat > "$d/bad.sh" <<'EOF'
xgcc -B@ -c bad.c
echo "rc $?"
xgcc -B@ -c bad2.c
echo "rc $?"
xg++ -B@ -c bad3.cc
echo "rc $?"
xgcc -B@ -c nothere.c
echo "rc $?"
xgcc -B@ -fno-such-option -c bad.c
echo "rc $?"
EOF
    cp "$d/root"/bad*.c* "$d/host/"
    (cd "$d/host" && sed "s|-B@|-B$ref/obj/gcc/|" ../bad.sh > bad.sh \
        && PATH="$ref/obj/gcc:$PATH" sh bad.sh > ../host.console 2>&1)
    sed 's|-B@|-B/|' "$d/bad.sh" >> "$d/root/go.sh"
    OS18_KERNEL=${OS18_KERNEL:-kernel33.bin} OS18_IMGSIZE=134217728 \
        sh tools/os18.sh run "$d/root" "$d/out"
    rc=0 n=0
    { echo 7.5.0; cat "$d/host.console"; } | diff -u - "$d/out.console" | head -20 > "$d/diff"
    [ ! -s "$d/diff" ] || { echo "FAIL  driver: 診断か終了コードが違う"; cat "$d/diff"; rc=1; }
    for t in tests/stage018/c/*.expect tests/stage020/c/*.expect "$d"/class.want "$d"/tmpl.want; do
        b=$(basename "${t%.*}")
        if cmp -s "$t" "$d/out/$b.out"; then n=$((n + 1)); else echo "FAIL  driver $b"; rc=1; fi
    done
    echo "driver: $n 個のプログラムを xgcc・xg++ で組んで走らせた"
    return $rc
}

# libgcc の部品。「名前 ソース 選択肢」を出す。並びは GCC 7.5.0 の libgcc/Makefile.in の
# lib2funcs・LIB2_DIVMOD_FUNCS・swfloatfuncs と，config/riscv の t-elf・t-softfp32 から
# 取った。ほかに前置部 (crtbegin・crtend)。例外の表を読む部品 (unwind-*) と gcov は
# 作らない
libgcc_parts() {
    v=${src#"$repo_root"/}/libgcc
    for x in _negdi2 _lshrdi3 _ashldi3 _ashrdi3 _cmpdi2 _ucmpdi2 _clear_cache _trampoline __main \
        _absvsi2 _absvdi2 _addvsi3 _addvdi3 _subvsi3 _subvdi3 _mulvsi3 _mulvdi3 _negvsi2 _negvdi2 \
        _ctors _ffssi2 _ffsdi2 _clz _clzsi2 _clzdi2 _ctzsi2 _ctzdi2 _popcount_tab _popcountsi2 \
        _popcountdi2 _paritysi2 _paritydi2 _powisf2 _powidf2 _powixf2 _powitf2 _mulhc3 _mulsc3 \
        _muldc3 _mulxc3 _multc3 _divhc3 _divsc3 _divdc3 _divxc3 _divtc3 _bswapsi2 _bswapdi2 \
        _clrsbsi2 _clrsbdi2 _fixunssfsi _fixunsdfsi _divdi3 _moddi3 _divmoddi4 _udivdi3 _umoddi3 \
        _udivmoddi4 _udiv_w_sdiv; do
        echo "$x $v/libgcc2.c -DL$x"
    done
    for x in $(cd "$src/libgcc/soft-fp" && ls ./*[sdt]f[23].c ./fix*si.c ./fix*di.c ./float*f.c); do
        x=$(basename "$x" .c)
        # 半精度・x87・128 bit の整数は RV32 に無い
        case $x in *hf* | *xf* | *ti*) ;; *) echo "$x $v/soft-fp/$x.c" ;; esac
    done
    for x in save-restore muldi3 multi3 div; do echo "$x $v/config/riscv/$x.S"; done
    echo "atomic $v/config/riscv/atomic.c"
    f='-g0 -finhibit-size-directive -fno-inline -fno-exceptions -fno-zero-initialized-in-bss
       -fno-toplevel-reorder -fno-tree-vectorize'
    # shellcheck disable=SC2086
    echo crtbegin "$v/crtstuff.c" -DCRT_BEGIN $f
    # shellcheck disable=SC2086
    echo crtend "$v/crtstuff.c" -DCRT_END $f
}

# libgcc の部品を訳す時の選択肢
libgcc_flags() {
    w=${work#"$repo_root"/} v=${src#"$repo_root"/} l=${libc#"$repo_root"/}
    echo "-O2 -nostdinc -DIN_GCC -DCROSS_DIRECTORY_STRUCTURE -DIN_LIBGCC2 -fbuilding-libgcc" \
        "-fno-stack-protector -Dinhibit_libc -I$w/libgcc/inc -I$w/gcc -I$v/libgcc" \
        "-I$v/libgcc/soft-fp -I$v/libgcc/config/riscv -I$v/gcc -I$v/include -isystem $l"
}

# libgcc.a と crtbegin.o・crtend.o を，host の cc1 と nas2 で作る (tmp/gen20/libgcc)
libgcc() {
    d="$work/libgcc"
    rm -rf "$d"
    mkdir -p "$d/inc" "$d/o"
    # libgcc の configure が作るもの。機種の sfp-machine.h への繋ぎと，空の見出し
    cp "$src/libgcc/config/riscv/sfp-machine.h" "$d/inc/"
    : > "$d/inc/auto-target.h"
    : > "$d/inc/libgcc_tm.h"
    libgcc_parts > "$d/parts"
    while read -r n f x; do
        case "$f" in *.S) e='-E -lang-asm' ;; *) e= ;; esac
        # xgcc を通すと，その階層の include/ が先に読まれる。cc1 を直に呼ぶ
        # shellcheck disable=SC2046,SC2086
        "$ref/obj/gcc/cc1" -quiet $e -march=rv32imac $(libgcc_flags) $x -MD "$d/o/$n.d" -MT x \
            "$f" -o "$d/o/$n.s" || die "host の cc1 が訳せない: $n"
        "$h/nas2" -o "$d/o/$n.o" "$d/o/$n.s" || die "nas2 で組めない: $n"
    done < "$d/parts"
    mv "$d/o/crtbegin.o" "$d/o/crtend.o" "$d/"
    "$h/nar1" rcs "$d/libgcc.a" "$d"/o/*.o
    cat "$d"/o/*.d | sed 's/^x://; s/\\$//' | tr ' ' '\n' | grep . | sort -u > "$d/deps"
    echo "libgcc: $(grep -c . "$d/parts") 個 (読んだファイル $(grep -c . "$d/deps") 個)"
}

# GCC を /usr/local に据え付けた形の根を $1 に作る。階層は GCC の既定 (make install) と
# 同じにし，C の見出しは libc30，C++ の見出しは cxxrt1 のものを置く
sysroot() {
    t=riscv32-unknown-elf p="$1/usr/local"
    g="$p/lib/gcc/$t/7.5.0" x="$p/libexec/gcc/$t/7.5.0"
    mkdir -p "$p/bin" "$g" "$x" "$p/$t/bin" "$p/$t/lib" "$p/$t/include/c++" "$1/tmp"
    cp "$work/bin/xgcc" "$p/bin/gcc"
    cp "$work/bin/xg++" "$p/bin/g++"
    cp "$work/bin/cc1.gcc" "$x/cc1"
    cp "$work/bin/cc1plus.gcc" "$x/cc1plus"
    cp "$work/bin/collect2" "$x/"
    for q in nas2:as nld2:ld nar2:ar; do
        f=stage020/${q%:*}.c
        [ -f "$f" ] || f=stage018/${q%:*}.c
        sh tools/ncc20.sh app "$work/lib" "$work/libgcc/${q%:*}" "$f"
        cp "$work/libgcc/${q%:*}" "$p/$t/bin/${q#*:}"
    done
    cp "$p/$t/bin/ar" "$p/bin/ar"
    cp "$work/libgcc/libgcc.a" "$work/libgcc/crtbegin.o" "$work/libgcc/crtend.o" "$g/"
    cp "$work/lib/libc30_posix_crt0_s.o" "$p/$t/lib/crt0.o"
    # libgcc と同じ関数を持つ部品は libc.a に入れない
    rm -f "$p/$t/lib/libc.a"
    find "$work/lib" -name 'libc30_*.o' ! -name '*crt0_s.o' ! -name '*_gccrt.o' ! -name '*_int64.o' \
        | LC_ALL=C sort | xargs "$h/nar1" rcs "$p/$t/lib/libc.a"
    "$h/nar1" rcs "$p/$t/lib/libm.a" "$work/lib/libc30_src_misc15.o"
    "$h/nar1" rcs "$p/$t/lib/libstdc++.a" "$work"/lib/cxxrt1_*.o
    cp -r "$libc"/* "$p/$t/include/"
    cp -r "$cxx" "$p/$t/include/c++/7.5.0"
    cp stage020/app30.lds "$p/$t/lib/stone.lds"
    find "$1" -name '*.license' -exec rm -f {} +
    # 既定のリンカ台本と書庫。ほかは GCC の既定のまま (gcc -dumpspecs)
    cat > "$g/specs" <<'EOF'
*link:
-melf32lriscv %{shared} %{!T*:-T stone.lds%s}

*lib:
--start-group -lc --end-group

EOF
}

# 据え付けた gcc と g++ を stone の OS で走らせる。選択肢は打つ時のままの短いものにする。
# C++ の例外は扱わない (巻戻しの実行時を作らない。docs/stage017-gcc7.md 2 章)
installed() {
    d="$work/installed"
    rm -rf "$d"
    mkdir -p "$d/root"
    sysroot "$d/root"
    cp tests/stage018/c/abi.s "$d/root/"
    {
        for t in tests/stage018/c/*.c tests/stage020/c/*.c; do
            b=$(basename "$t" .c) x=
            cp "$t" "$d/root/"
            [ "$b" = abi ] && x=' abi.s'
            echo "/usr/local/bin/gcc -O2 -w -o $b $b.c$x"
            echo "$b > $b.out"
            echo "echo \"rc \$?\" >> $b.out"
        done
        for t in tests/stage020/libc/*.c tests/stage020/libc/*.cc; do
            b=$(basename "${t%.*}")
            cp "$t" "$d/root/"
            mkdir -p "$d/h_$b"
            c="$HOSTCC" m=-lm k=/usr/local/bin/gcc     # sh2 は PATH を見ない
            case "$t" in *.cc) c="$HOSTCXX -std=gnu++98" k='/usr/local/bin/g++ -std=gnu++98 -fno-exceptions -fno-rtti' ;; esac
            $c -w -funsigned-char -o "$d/$b.host" "$t" $m || die "ホストで組めない: $t"
            (cd "$d/h_$b" && "../$b.host" arg > "../$b.want") || true
            echo "$k -O2 -w -o $b ${t##*/}"
            echo "mkdir r_$b"
            echo "cd r_$b"
            echo "../$b arg > ../$b.out"
            echo 'cd ..'
        done
        # 既定の C++14 で訳す
        cp tests/stage020/gcc/cxx14.cc "$d/root/"
        "$HOSTCXX" -std=gnu++14 -o "$d/cxx14.host" tests/stage020/gcc/cxx14.cc || die "ホストで組めない: cxx14.cc"
        "$d/cxx14.host" > "$d/cxx14.want"
        echo '/usr/local/bin/g++ -O2 -fno-exceptions -fno-rtti -o cxx14 cxx14.cc'
        echo 'cxx14 > cxx14.out'
    } > "$d/root/go.sh"
    OS18_KERNEL=${OS18_KERNEL:-kernel33.bin} OS18_IMGSIZE=134217728 \
        sh tools/os18.sh run "$d/root" "$d/out"
    rc=0 n=0
    for t in tests/stage018/c/*.expect tests/stage020/c/*.expect "$d"/*.want; do
        b=$(basename "${t%.*}")
        if cmp -s "$t" "$d/out/$b.out"; then n=$((n + 1)); else echo "FAIL  installed $b"; rc=1; fi
    done
    [ ! -s "$d/out.console" ] || { head -10 "$d/out.console"; rc=1; }
    echo "installed: $n 個のプログラムを，据え付けた gcc と g++ で組んで走らせた"
    return $rc
}

# 据え付けた gcc に，stone の OS の上で libgcc を元のソースから作らせ，.o を
# host 版の道具のものと比べる
libgcc_self() {
    d="$work/libgccself"
    rm -rf "$d"
    mkdir -p "$d/root/o"
    sysroot "$d/root"
    while read -r f; do
        case "$f" in /*) f=${f#"$repo_root"/} ;; esac
        mkdir -p "$d/root/$(dirname "$f")"
        cp "$f" "$d/root/$f"
    done < "$work/libgcc/deps"
    while read -r n f x; do
        echo "/usr/local/bin/gcc $(libgcc_flags) $x -c $f -o o/$n.o"
        echo "echo \"$n \$?\""
    done < "$work/libgcc/parts" > "$d/root/go.sh"
    OS18_KERNEL=${OS18_KERNEL:-kernel33.bin} OS18_IMGSIZE=134217728 OS18_MAXENT=4096 \
        sh tools/os18.sh run "$d/root" "$d/out"
    rc=0 n=0
    while read -r b f x; do
        o="$work/libgcc/o/$b.o"
        [ -f "$o" ] || o="$work/libgcc/$b.o"
        if cmp -s "$o" "$d/out/o/$b.o"; then n=$((n + 1)); else echo "FAIL  libgcc $b"; rc=1; fi
    done < "$work/libgcc/parts"
    echo "libgcc: $n / $(grep -c . "$work/libgcc/parts") 個の .o が一致"
    return $rc
}

# $1/root/bin に，stone のシェルと道具を置く
stone_tools() {
    d=$1
    mkdir -p "$d/root/bin"
    x="$d/root/bin"
    sh tools/ncc20.sh app "$work/lib" "$d/sh" stage020/sh7.c stage017/re2.c
    sh tools/ncc20.sh app "$work/lib" "$x/sed" stage020/sed5.c stage017/re2.c
    sh tools/ncc20.sh app "$work/lib" "$x/awk" stage020/awk2.c stage017/re2.c stage017/awkfmt1.c
    sh tools/ncc20.sh app "$work/lib" "$x/make" stage020/mk22.c
    rm -f "$x"/*.[iso]
    # configure が実行ファイルとして探すものと，install-sh が経路で呼ぶもの
    for t in sh grep egrep fgrep ls cat rm cp mv mkdir expr true false; do cp "$d/sh" "$x/$t"; done
}

# 据え付けた gcc と stone のシェル・道具で，libiberty を configure と make で組む。
# configure は機種の名前だけで fork を使う pex-unix を選ぶので，その 1 行だけを
# pex-djgpp に書き換える (link-driver と同じ理由)。できた書庫と結合した試験 (tests/stage020/gcc/iberty.c) の出力を host と比べる
autoconf() {
    d="$work/autoconf"
    rm -rf "$d"
    mkdir -p "$d/root/bin" "$d/root/w/b" "$d/root/w/s/config" "$d/root/w/s/libiberty/testsuite"
    sysroot "$d/root"
    stone_tools "$d"
    cp -r "$src/include" "$d/root/w/s/"
    cp "$src/config.sub" "$src/config.guess" "$src/install-sh" "$src/missing" \
        "$src/mkinstalldirs" "$d/root/w/s/"
    find "$src/libiberty" -maxdepth 1 -type f -exec cp '{}' "$d/root/w/s/libiberty/" ';'
    cp "$src/libiberty/testsuite/Makefile.in" "$d/root/w/s/libiberty/testsuite/"
    cp tests/stage020/gcc/iberty.c "$d/root/w/"
    cat > "$d/root/all.sh" <<'EOF'
PATH=/usr/local/bin:/bin CONFIG_SHELL=/bin/sh
export PATH CONFIG_SHELL
cd /w/b
t=riscv32-unknown-elf
sed 's/pexecute=pex-unix/pexecute=pex-djgpp/' ../s/libiberty/configure > c.new
mv c.new ../s/libiberty/configure
/bin/sh ../s/libiberty/configure --srcdir=../s/libiberty --build=$t --host=$t \
    CFLAGS='-O2 -DO_BINARY=0 -DO_TEXT=0' > conf.log 2>&1
echo "configure $?"
make > make.log 2>&1
echo "make $?"
gcc -w -DHAVE_CONFIG_H -I. -I../s/include -o t ../iberty.c libiberty.a
echo "link $?"
./t > t.out
echo "run $?"
EOF
    echo '/bin/sh /all.sh' > "$d/root/boot"
    hb=$(echo "$ref"/obj/build-*/libiberty)
    "$HOSTCC" -w -DHAVE_CONFIG_H -I"$hb" -I"$src/include" -funsigned-char -o "$d/host" \
        tests/stage020/gcc/iberty.c "$hb/libiberty.a" || die "ホストで組めない: iberty.c"
    "$d/host" > "$d/want"
    OS18_KERNEL=${OS18_KERNEL:-kernel33.bin} OS18_IMGSIZE=268435456 OS18_MAXENT=4096 \
        sh tools/os18.sh run "$d/root" "$d/out"
    if [ "$(tr '\n' ' ' < "$d/out.console")" = 'configure 0 make 0 link 0 run 0 ' ] \
        && cmp -s "$d/want" "$d/out/w/b/t.out"; then
        echo "autoconf: configure の検査 $(grep -c '^checking' "$d/out/w/b/conf.log") 項目と make が通り，libiberty.a が host と同じ結果を出す"
        return 0
    fi
    head -20 "$d/out.console"
    tail -5 "$d/out/w/b/conf.log" "$d/out/w/b/make.log" 2> /dev/null
    echo "FAIL  autoconf"
    return 1
}

# gcc/ の configure を stone の OS の上で走らせ，auto-host.h を，host で stone の libc に
# 合わせて作ったもの (config) と比べる。GMPINC は最上位の Makefile が渡すもので，
# 無いと system.h を読む検査がすべて「無い」になる
gcc_conf() {
    d="$work/gccconf"
    rm -rf "$d"
    mkdir -p "$d/root/w/b" "$d/root/w/s" "$d/root/g"
    sysroot "$d/root"
    stone_tools "$d"
    # 訳すものではなく configure と config.status が読むものなので，ほかの機種は要らない
    (cd "$src" && find gcc -type f \( -name '*.[ch]' -o -name '*.in' -o -name '*.opt' -o -name '*.def' \
        -o -name '*.awk' -o -name '*.md' -o -name 't-*' -o -name '*.sh' -o -name configure \
        -o -name 'config.*' -o -name '*.pd' -o -name '*.l' -o -name BASE-VER -o -name DEV-PHASE -o -name DATESTAMP -o -name genmultilib \) \
        ! -path '*/testsuite/*' ! -path '*/po/*' \
        \( ! -path '*/ada/*' -o -path '*/ada/gcc-interface/*' -o -path '*/ada/*.in' \) \
        \( ! -path 'gcc/config/*/*' -o -path 'gcc/config/riscv/*' \) -print) > "$d/files"
    while read -r f; do
        mkdir -p "$d/root/w/s/$(dirname "$f")"
        cp -p "$src/$f" "$d/root/w/s/$f"
    done < "$d/files"
    for f in config.sub config.guess depcomp install-sh missing mkinstalldirs move-if-change include; do
        cp -a "$src/$f" "$d/root/w/s/"
    done
    cp "$work/gmp/gmp.h" "$ext/mpfr/src/mpfr.h" "$ext/mpc/src/mpc.h" "$d/root/g/"
    cat > "$d/root/all.sh" <<'EOF'
PATH=/usr/local/bin:/bin CONFIG_SHELL=/bin/sh GMPINC=-I/g
gcc_cv_func_mmap_file=no gcc_cv_func_mmap_anon=no gcc_cv_func_mmap_dev_zero=no
export PATH CONFIG_SHELL GMPINC gcc_cv_func_mmap_file gcc_cv_func_mmap_anon gcc_cv_func_mmap_dev_zero
cd /w/b
t=riscv32-unknown-elf
/bin/sh ../s/gcc/configure --srcdir=../s/gcc --build=$t --host=$t --target=$t --enable-languages=c,c++,lto \
    --disable-multilib --with-arch=rv32imac --with-abi=ilp32 \
    --disable-plugin --disable-nls --disable-shared CFLAGS='-O0 -w' \
    CXXFLAGS='-O0 -w -fpermissive -fno-exceptions -fno-rtti' > conf.log 2>&1
echo "configure $?"
EOF
    echo '/bin/sh /all.sh' > "$d/root/boot"
    OS18_KERNEL=${OS18_KERNEL:-kernel33.bin} OS18_IMGSIZE=402653184 OS18_MAXENT=8192 \
        sh tools/os18.sh run "$d/root" "$d/out"
    # 生成器の基準 (tools/gcc7.sh の build) に合わせて lto を足したので，config のものに無い
    # ENABLE_LTO が増える
    { grep '^#define' "$work/gcc/auto-host.h"; echo '#define ENABLE_LTO 1'; } | LC_ALL=C sort > "$d/want"
    grep '^#define' "$d/out/w/b/auto-host.h" 2> /dev/null | LC_ALL=C sort > "$d/got"
    if [ "$(cat "$d/out.console")" = 'configure 0' ] && [ -s "$d/want" ] && cmp -s "$d/want" "$d/got"; then
        echo "gcc-conf: 検査 $(grep -c '^checking' "$d/out/w/b/conf.log") 項目が通り，auto-host.h の定義 $(grep -c . "$d/got") 行が基準と一致する"
        return 0
    fi
    diff "$d/want" "$d/got" | head -20
    tail -3 "$d/out/w/b/conf.log"
    echo "FAIL  gcc-conf"
    return 1
}

# gcc-conf で設定した階層で，生成器とその出力を stone の OS の上の make で作り，host の基準の
# ものと比べる。libiberty と libcpp の書庫は，autoconf と parts-self が stone の上で組んだもの
gcc_gen() {
    c="$work/gccconf" d="$work/gccgen" t=riscv32-unknown-elf
    [ -s "$c/out/w/b/auto-host.h" ] || die "先に gcc-conf を走らせる"
    [ -s "$work/autoconf/out/w/b/libiberty.a" ] || die "先に autoconf を走らせる"
    [ -s "$work/parts/libcpp/out/w/b/libcpp.a" ] || die "先に parts-self libcpp を走らせる"
    rm -rf "$d"
    mkdir -p "$d"
    cp -a "$c/root" "$d/root"
    sysroot "$d/root"           # gcc-conf の後に変えた書庫も使う
    rm -rf "$d/root/w/b"
    cp -a "$c/out/w/b" "$d/root/w/b"
    mkdir -p "$d/root/w/libcpp" "$d/root/w/libiberty" "$d/root/w/build-$t/libiberty" "$d/root/w/build-$t/libcpp" "$d/root/w/s/libcpp"
    cp "$work/parts/libcpp/out/w/b/libcpp.a" "$d/root/w/libcpp/"
    cp "$work/parts/libcpp/out/w/b/libcpp.a" "$d/root/w/build-$t/libcpp/"
    cp "$work/autoconf/out/w/b/libiberty.a" "$d/root/w/libiberty/"
    cp "$work/autoconf/out/w/b/libiberty.a" "$d/root/w/build-$t/libiberty/"
    cp -a "$src/libcpp/include" "$d/root/w/s/libcpp/"
    cp -a "$src/libdecnumber" "$d/root/w/s/"
    cat > "$d/root/w/b/gen.mk" <<'EOF'
include Makefile
gen_c = insn-attrtab.c insn-automata.c insn-dfatab.c insn-emit.c insn-enums.c insn-extract.c \
	insn-latencytab.c insn-modes.c min-insn-modes.c insn-opinit.c insn-output.c insn-peep.c \
	insn-preds.c insn-recog.c gimple-match.c generic-match.c options.c options-save.c
stone-gen: $(generated_files) $(gen_c)
	@for f in $(generated_files) $(gen_c); do echo $$f; done > gen.list
EOF
    cat > "$d/root/all.sh" <<'EOF'
PATH=/usr/local/bin:/bin
export PATH
cd /w/b
make -f gen.mk stone-gen > make.log 2>&1
echo "make $?"
EOF
    OS18_KERNEL=${OS18_KERNEL:-kernel33.bin} OS18_IMGSIZE=536870912 OS18_MAXENT=8192 \
        sh tools/os18.sh run "$d/root" "$d/out"
    b="$d/out/w/b"
    if [ "$(cat "$d/out.console")" != 'make 0' ]; then
        head -5 "$d/out.console"
        tail -5 "$b/make.log"
        echo "FAIL  gcc-gen"
        return 1
    fi
    gcc_gen_check "$b"
}

# $1 の gen.list にあるものを host の基準と比べる。違ってよいのは次の 2 つだけである。
#   - ソースの経路
#   - insn-recog.c の HOST_WIDE_INT の定数の接尾辞。host では long (L)，32 bit の stone では
#     long long (LL) になる
# 中身の無い gt-*.h は gengtype が作らない。両方に無いことを確かめて別に数える
gcc_gen_check() {
    n=0 none=0 bad=0
    LC_ALL=C sort -u "$1/gen.list" > "$1/gen.names"
    while read -r f; do
        case "$f" in */s/gcc/*) continue ;; esac
        if [ ! -e "$1/$f" ] && [ ! -e "$ref/obj/gcc/$f" ]; then
            case "$f" in gt-*.h) none=$((none + 1)); continue ;; esac
            [ ! -e "$src/gcc/$f" ] || continue      # 生成物でなく，VPATH で見つかるソース
        fi
        n=$((n + 1))
        x=
        [ "$f" != insn-recog.c ] || x='s/^\( *case -*[0-9][0-9]*\)L:/\1LL:/; s/\(XWINT (x[0-9]*, 0) [!=]= -*[0-9][0-9]*\)L)/\1LL)/'
        { sed "s|$src|../s|g; $x" "$ref/obj/gcc/$f" | cmp -s - "$1/$f"; } 2> /dev/null \
            || { echo "FAIL  $f"; bad=1; }
    done < "$1/gen.names"
    [ "$bad" = 0 ] && [ "$n" -gt 0 ] || return 1
    echo "gcc-gen: 生成器 $(find "$1/build" -name 'gen*' ! -name '*.*' -type f | grep -c .) 個を組んで走らせ，$n 個のファイルが基準と一致する (両方で作られない gt-*.h が $none 個)"
}

# make の記録 $1 から訳しの命令を取り出し，host の cc1・cc1plus と nas2 で走らせる。ソースは
# $2，設定した階層は $3 (見出しと，生成された .c だけを使う)。副階層の make は，その知らせに
# 従って移る。同じ相対の経路になるよう $4/s と $4/b に置く
replay() {
    rm -rf "$4"
    mkdir -p "$4/b"
    ln -s "$2" "$4/s"
    (cd "$3" && find . -type d) | while read -r f; do mkdir -p "$4/b/$f"; done
    (cd "$3" && find . -name '*.[ch]' -type f) | while read -r f; do
        cp "$3/$f" "$4/b/$f"
    done
    {
        cat <<'END'
# ドライバが cc1 に渡さないものと，依存の記録の旗を除いて訳す
one() {
    p=$1 out=
    shift
    n=$#
    while [ "$n" -gt 0 ]; do
        a=$1
        shift
        n=$((n - 1))
        case "$a" in
        *.c) src=${a##*/} ;;
        esac
        case "$a" in
        -c | -MD | -MMD | -MP) continue ;;
        -o) out=$1; shift; n=$((n - 1)); continue ;;
        -MT | -MF) shift; n=$((n - 1)); continue ;;
        esac
        set -- "$@" "$a"
    done
    out=${out:-${src%.c}.o}
    "$REF/$p" -quiet -march=rv32imac "$@" -o "$out.s" && "$NAS" -o "$out" "$out.s"
}
gcc() { one cc1 -nostdinc -isystem "$CINC" "$@"; }
g++() { one cc1plus -D_GNU_SOURCE -nostdinc -nostdinc++ -isystem "$CXXINC" -isystem "$CINC" "$@"; }
set -e
END
        awk '
            BEGIN { dir[0] = "/w/b" }
            /^== resumed$/ { n = 0; go(); next }
            /: Entering directory / { split($0, q, "\047"); dir[++n] = q[2]; go(); next }
            /: Leaving directory / { n--; go(); next }
            { sub(/^libtool: compile:  /, "") }
            /^(source=.* libtool=no .*)?g(cc|\+\+) .* -c / { print }
            function go(  t) { t = dir[n]; sub(/^\/w\/b/, "", t); print "cd \"$TOP" t "\"" }' "$1" \
            | sed "s|-I/w/|-I$(dirname "$2")/|g"    # MPFR と MPC に渡した見出しの置き場
    } > "$4/replay.sh"
    (cd "$4/b" && TOP="$PWD" REF="$ref/obj/gcc" NAS="$h/nas2" CINC="$libc" CXXINC="$cxx" bash "$4/replay.sh" > ../log 2>&1) \
        || { tail -3 "$4/log"; echo "FAIL  命令を host で走らせられない ($4/log)"; return 1; }
}

# 先に stone の上で組んだ部品 $1 の書庫 ($2 は .libs のある階層) と，設定した階層の見出し
# $3... を，いま組む部品の根の /w/$1 に置く
part_lib() {
    o="$work/parts/$1/out/w/b" l=$1 e=$2
    [ -s "$o/$e/.libs/lib$l.a" ] || die "先に $l を組む (gen20.sh part-self $l)"
    mkdir -p "$d/root/w/$l"
    cp "$o/$e/.libs/lib$l.a" "$d/root/w/$l/"
    shift 2
    for f in "$@"; do cp "$o/$f" "$d/root/w/$l/"; done
}

# $1 の走りが configure の後，make の途中で打ち切られ，根が取り出せているか
part_unfinished() {
    [ -d "$1/out/w/b" ] && [ -s "$1/make.cmd" ] && grep -q '^configure 0$' "$1/out.console" \
        && ! grep -q '^make ' "$1/out.console"
}

# 部品 $2 の根 $1/root を走らせる。GMP は 1 時間を超えるので，40 分で区切って取り出し，
# その根から make を続ける (済んだものは make が飛ばす)。$3 が cont なら続きから始める。
# 途中で止まっても，STONE_GEN20_RESUME=1 で最後に取り出した所から続けられる
part_run() {
    k=0
    # 続きの走りの途中で落ちた時は out が無く，根がその続きの始まりになっている
    if [ "${3:-}" != cont ] || [ ! -d "$1/out" ]; then part_os "$1"; fi
    while part_unfinished "$1" && [ "$k" -lt 8 ]; do
        k=$((k + 1))
        echo "$2: make の続きを走らせる ($k)" >&2
        rm -rf "$1/root"
        mv "$1/out" "$1/root"
        {
            echo 'PATH=/usr/local/bin:/bin; export PATH; cd /w/b; echo "configure 0"'
            echo 'echo "== resumed" >> make.log'
            cat "$1/make.cmd"
            echo 'echo "make $?"'
        } > "$1/root/all.sh"
        : > "$1/cont"
        part_os "$1"
    done
}

part_os() {
    STONE_QEMU_TIMEOUT=${STONE_GEN20_SLICE:-2400} OS18_KERNEL=${OS18_KERNEL:-kernel33.bin} \
        OS18_IMGSIZE=536870912 OS18_MAXENT=8192 sh tools/os18.sh run "$1/root" "$1/out"
}

# 部品 $2 の結果 $1/out を確かめる
part_check() {
    b="$1/out/w/b"
    if [ "$(tr '\n' ' ' < "$1/out.console")" != 'configure 0 make 0 ' ]; then
        head -5 "$1/out.console"
        tail -5 "$b/conf.log" "$b/make.log" 2> /dev/null || true
        echo "FAIL  $2"
        return 1
    fi
    replay "$b/make.log" "$1/root/w/s" "$b" "$1/ref" || return 1
    n=0 bad=0
    (cd "$b" && find . -name '*.o') > "$1/list"
    while read -r f; do
        n=$((n + 1))
        cmp -s "$b/$f" "$1/ref/b/$f" || { echo "FAIL  $2/$f"; bad=1; }
    done < "$1/list"
    [ "$bad" = 0 ] && [ "$n" -gt 0 ] || return 1
    echo "ok    $2: configure の検査 $(grep -c '^checking' "$b/conf.log") 項目と make が通り，.o $n 個が一致する"
}

# 部品 $1 (libcpp・libdecnumber・libbacktrace・zlib・gmp・mpfr・mpc) を，stone の OS の上の configure と
# make で組む。訳すのは据え付けた gcc である。できた .o を，make の出した命令を host の
# cc1・cc1plus と nas2 で走らせたもの (replay) と比べる
part_self() {
    d="$work/parts/$1"
    if [ "${STONE_GEN20_RESUME:-}" = 1 ] \
        && { part_unfinished "$d" || grep -qs '^make 0$' "$d/out.console" || [ -e "$d/cont" ]; }; then
        part_run "$d" "$1" cont
        part_check "$d" "$1"
        return
    fi
    rm -rf "$d"
    mkdir -p "$d"
    cp -r "$work/parts/base/root" "$d/root"
    mkdir -p "$d/root/w/b" "$d/root/w/s"
    t=riscv32-unknown-elf x='' mk=''
    host="--host=$t --target=$t"
    # 更新時刻も写す。配布物の生成済みのファイルを make が作り直さないようにする
    case "$1" in
    gmp | mpfr | mpc)
        # GCC の最上位の Makefile が渡すものと同じ
        cp -a "$repo_root/docs/external/$1/." "$d/root/w/s/$1"
        host="--host=none-unknown-elf --target=none-unknown-elf"
        [ "$1" != gmp ] || mk="AM_CFLAGS=-DNO_ASM"
        ;;
    *)
        cp -a "$src/include" "$src/$1" "$d/root/w/s/"
        find "$src" -maxdepth 1 -type f ! -name 'ChangeLog*' ! -name 'configure*' ! -name 'Makefile*' \
            ! -name '*.tar*' -size -400k -exec cp -p '{}' "$d/root/w/s/" ';'
        rm -rf "$d/root/w/s/$1"/po "$d/root/w/s/$1"/ChangeLog* "$d/root/w/s/$1"/testsuite \
            "$d/root/w/s/$1"/contrib "$d/root/w/s/$1"/examples
        ;;
    esac
    case "$1" in
    libcpp) x=--disable-nls ;;
    mpfr | mpc)
        part_lib gmp . gmp.h
        x="--with-gmp-include=/w/gmp --with-gmp-lib=/w/gmp"
        if [ "$1" = mpc ]; then
            part_lib mpfr src
            cp "$repo_root"/docs/external/mpfr/src/mpfr.h "$repo_root"/docs/external/mpfr/src/mpf2mpfr.h "$d/root/w/mpfr/"
            x="$x --with-mpfr-include=/w/mpfr --with-mpfr-lib=/w/mpfr"
        fi
        ;;
    esac
    cat > "$d/root/all.sh" <<END
PATH=/usr/local/bin:/bin CONFIG_SHELL=/bin/sh
libbacktrace_cv_sys_sync=no libbacktrace_cv_sys_atomic=no
export PATH CONFIG_SHELL libbacktrace_cv_sys_sync libbacktrace_cv_sys_atomic
cd /w/b
/bin/sh ../s/$1/configure --srcdir=../s/$1 --build=$t $host --disable-shared $x \\
    CFLAGS='-O2 -w -fno-common -std=gnu99 -fgnu89-inline' \\
    CXXFLAGS='-O2 -w -fno-common -std=gnu++98 -fno-exceptions -fno-rtti -fno-asynchronous-unwind-tables -fpermissive' \\
    > conf.log 2>&1
echo "configure \$?"
make $mk > make.log 2>&1
echo "make \$?"
END
    echo '/bin/sh /all.sh' > "$d/root/boot"
    echo "make $mk >> make.log 2>&1" > "$d/make.cmd"
    part_run "$d" "$1"
    part_check "$d" "$1"
}

# 部品を並べて組む。土台 (据え付けた GCC と stone のシェル・道具) は 1 度だけ作る
parts_self() {
    [ -s "$work/gccobj/cc1lib.a" ] || die "boot の .o が無い (gen20.sh boot)"
    rm -rf "$work/parts/base"
    mkdir -p "$work/parts/base/root"
    sysroot "$work/parts/base/root"
    stone_tools "$work/parts/base"
    # gmp・mpfr・mpc は前のものを使うので，この順に組む
    seq='' par=''
    for p in "$@"; do
        case "$p" in gmp | mpfr | mpc) seq="$seq $p" ;; *) par="$par $p" ;; esac
    done
    # shellcheck disable=SC2086
    [ -z "$par" ] || printf '%s\n' $par | xargs -P "$jobs" -n 1 sh "$0" part-self || return 1
    for p in $seq; do part_self "$p" || return 1; done
}

# 単位の表 $1 (cc1・cc1c) を，前処理した大きさの合計が self_max を超えないように
# 束に分ける。束の名前と単位の部品の名前を並べて出す
self_batches() {
    awk -F'\t' '$2 == "ok" { print $1 }' "$work/objs-$1.txt" | tr / _ | sed 's|\.o$||' \
        | while read -r b; do echo "$b $(wc -c < "$work/obj/$b.i")"; done \
        | awk -v k="$1" -v max="$self_max" '
            n == 0 || sum + $2 > max { n++; sum = 0 }
            { sum += $2; printf "%s-%03d %s\n", k, n, $1 }'
}

# 束 $1 の単位を，stone の OS の上の ncc2 と nas2 で訳す。host 版の道具の .o と
# 同じなら，その束の印を置く (止まっても，印のある束は飛ばして続きから始められる)
self_batch() {
    d="$work/self/$1"
    rm -rf "$d"
    mkdir -p "$d/root"
    cp "$work/self/bin/ncc2" "$work/self/bin/nas2" "$d/root/"
    flag=
    case "$1" in cc1-*) flag='-x c++ ' ;; esac
    awk -v b="$1" '$1 == b { print $2 }' "$work/self/batches.txt" > "$d/list"
    while read -r b; do
        f=$flag
        case "$b" in gmp_* | mpfr_* | mpc_*) f=-mlong-double-64\  ;; esac
        cp "$work/obj/$b.i" "$d/root/"
        echo "ncc2 $f-o t.s $b.i"
        echo "echo \"ncc2 $b \$?\""
        echo "nas2 -o $b.o t.s"
        echo "echo \"nas2 $b \$?\""
    done < "$d/list" > "$d/root/go.sh"
    OS18_KERNEL=${OS18_KERNEL:-kernel33.bin} OS18_IMGSIZE=268435456 \
        sh tools/os18.sh run "$d/root" "$d/out" || return 1
    bad=0
    while read -r b; do
        cmp -s "$d/out/$b.o" "$work/obj/$b.o" || { echo "FAIL  $b"; bad=1; }
    done < "$d/list"
    [ "$bad" = 0 ] || return 1
    rm -rf "$d/root" "$d/out"
    : > "$work/self/$1.ok"
    echo "ok    $1 ($(grep -c . "$d/list") 単位)"
}

# cc1 の単位すべてを stone の OS の上で訳し，host 版の道具の .o と比べる
self() {
    mkdir -p "$work/self/bin"
    for p in ncc2 nas2 nld2 nar1; do
        s=stage020/$p.c
        [ -f "$s" ] || s=stage018/$p.c
        sh tools/ncc20.sh app "$work/lib" "$work/self/bin/$p.new" "$s"
        if ! cmp -s "$work/self/bin/$p.new" "$work/self/bin/$p"; then
            mv "$work/self/bin/$p.new" "$work/self/bin/$p"
            rm -f "$work"/self/*.ok     # 道具が変われば，前の結果は使えない
        fi
    done
    { self_batches cc1; self_batches cc1c; } > "$work/self/batches.new"
    # 入力が変わっても前の結果は使えない
    awk '{ print $2 }' "$work/self/batches.new" | while read -r b; do
        cksum < "$work/obj/$b.i"; done > "$work/self/sum.new"
    if ! cmp -s "$work/self/batches.new" "$work/self/batches.txt" \
        || ! cmp -s "$work/self/sum.new" "$work/self/sum.txt"; then
        rm -f "$work"/self/*.ok
        mv "$work/self/batches.new" "$work/self/batches.txt"
        mv "$work/self/sum.new" "$work/self/sum.txt"
    fi
    awk '{ print $1 }' "$work/self/batches.txt" | sort -u | while read -r b; do
        [ -e "$work/self/$b.ok" ] || echo "$b"
    done | xargs -P "$run_jobs" -n 1 sh tools/gen20.sh self-batch || true
    n=$(awk '{ print $1 }' "$work/self/batches.txt" | sort -u | grep -c .)
    ok=$(find "$work/self" -maxdepth 1 -name '*.ok' | grep -c .) || true
    echo "self: $(grep -c . "$work/self/batches.txt") 単位を $n 束に分け，$ok 束が一致"
    [ "$n" -gt 0 ] && [ "$ok" = "$n" ]
}

# cc1 を stone の OS の上の nar1 と nld2 で結合し，host 版の道具の cc1 と比べる
self_link() {
    d="$work/self/link"
    rm -rf "$d"
    mkdir -p "$d/root/o" "$d/root/l"
    cp "$work/self/bin/nld2" "$work/self/bin/nar1" "$work/lib/libc30.a" stage020/app30.lds "$d/root/"
    cp "$work/lib/libc30_posix_crt0_s.o" "$d/root/crt0.o"
    # sh2 の引数の数には限りがあるので，C++ の単位も書庫に入れ，丸ごと結合する。
    # 書庫へは何度かに分けて足す。単位の順は host 版と同じにする
    n=0
    for f in $(oklist "$work/objs-cc1.txt"); do
        n=$((n + 1))
        cp "$f" "$d/root/o/$n"
    done
    for f in $(oklist "$work/objs-cc1c.txt"); do cp "$f" "$d/root/l/"; done
    {
        (cd "$d/root" && for f in $(oklist "$work/objs-cc1c.txt"); do echo "l/${f##*/}"; done) \
            | xargs -n 50 echo nar1 rcs cc1lib.a
        (i=0; while [ $i -lt $n ]; do i=$((i + 1)); echo "o/$i"; done) \
            | xargs -n 50 echo nar1 rcs cc1obj.a
        echo "echo \"nar1 \$?\""
        echo 'nld2 -T app30.lds -o cc1 crt0.o --whole-archive cc1obj.a --no-whole-archive cc1lib.a libc30.a'
        echo "echo \"nld2 \$?\""
    } > "$d/root/go.sh"
    OS18_KERNEL=${OS18_KERNEL:-kernel33.bin} OS18_IMGSIZE=402653184 OS18_MAXENT=4096 \
        sh tools/os18.sh run "$d/root" "$d/out"
    cmp -s "$d/out/cc1" "$work/bin/cc1" || { head -5 "$d/out.console"; echo "FAIL  self-link: cc1"; return 1; }
    rm -rf "$d/root" "$d/out/o" "$d/out/l"
    echo "ok    self-link: cc1 ($(wc -c < "$work/bin/cc1") バイト)"
}

# .word の値を 32 bit の符号なしに揃える。GCC は浮動小数点の定数を host の long の
# 配列で持ち，同じ 32 bit の値を，long が 64 bit なら正，32 bit なら負で書く
norm_word() {
    awk '$1 == ".word" && $2 ~ /^-[0-9]+$/ { printf "\t.word\t%.0f\n", $2 + 4294967296; next }
         { print }' "$1"
}

# $1 (cc1 か cc1plus) を stone の OS で走らせ，出した .s を host の g++ で組んだ同じ
# 版のものと比べる。$2 は選択肢 (空白で区切る)，残りはソース (既定は C か C++ の
# 試験すべて)。端末に出る診断も比べる。C++ の入力は host の cpp で前処理しておく
cc1_same() {
    p=$1 opt=$2
    shift 2
    if [ $# -eq 0 ]; then
        case "$p" in
        cc1 | cc1.gcc) set -- tests/stage018/c/*.c tests/stage020/c/*.c ;;
        *) set -- tests/stage020/cxx/*.cc tests/stage020/libc/*.cc ;;
        esac
    fi
    d="$work/cc1run/$p$(printf '%s' "$opt" | tr -c 'A-Za-z0-9' _)"
    rm -rf "$d"
    mkdir -p "$d/root" "$d/host"
    cp "$work/bin/$p" "$d/root/${p%.gcc}"
    for t in "$@"; do
        n=$(basename "$t") f=
        case "$n" in
        *.cc)
            n=${n%.cc}.ii f='-fpreprocessed -std=gnu++98 '
            "$HOSTCC" -E -x c++ -std=gnu++98 -undef -nostdinc -include stage020/predef-ncc2.h \
                -isystem "$cxx" -isystem "$libc" -o "$d/root/$n" "$t" || die "前処理できない: $t" ;;
        *.ii) f='-fpreprocessed -std=gnu++98 '; cp "$t" "$d/root/$n" ;;
        *) cp "$t" "$d/root/$n" ;;
        esac
        cp "$d/root/$n" "$d/host/$n"
        echo "${p%.gcc} -quiet $opt $f$n -o ${n%.*}.s"
        echo "echo \"rc $n \$?\""
    done > "$d/root/go.sh"
    (cd "$d/host" && PATH="$ref/obj/gcc:$PATH" sh ../root/go.sh > ../host.console 2>&1)
    OS18_KERNEL=${OS18_KERNEL:-kernel33.bin} sh tools/os18.sh run "$d/root" "$d/out"
    rc=0
    cmp -s "$d/host.console" "$d/out.console" || { echo "FAIL  $p $opt: 終了コードか診断が違う"; rc=1; }
    n=0
    for f in "$d"/host/*.s; do
        norm_word "$d/out/${f##*/}" > "$d/norm.s" 2> /dev/null || true
        if norm_word "$f" | cmp -s - "$d/norm.s"; then n=$((n + 1)); else echo "FAIL  $p $opt ${f##*/}"; rc=1; fi
    done
    [ "$n" -gt 0 ] || rc=1
    echo "$p $opt: $n / $# 個の .s が一致"
    return $rc
}

lib_flags=-fno-tree-loop-distribute-patterns

# host の cc1 で $1 を訳し，nas2 で $2 (.o) にする。残りは cc1 の選択肢。cc1 が
# stone の OS の上でも同じ .s を出すことは，C の試験について gen20.sh cc1 で見る。繰返しを memset などの呼出しに直させない (libc 自身を訳すため)
gcc_obj() {
    "$HOSTCC" -E -std=gnu89 -undef -nostdinc -include stage020/predef-ncc2.h -Istage020 \
        -isystem "$libc" -o "${2%.o}.i" "$1" || return 1
    in=$1 o=$2
    shift 2
    # shellcheck disable=SC2086
    "$ref/obj/gcc/cc1" -quiet -march=rv32ima -w $lib_flags "$@" \
        -fpreprocessed "${o%.o}.i" -o "${o%.o}.s" || die "GCC で訳せない: $in"
    "$h/nas2" -o "$o" "${o%.o}.s" || die "nas2 で組めない: $in"
}

# GCC の出力を組み立てて stone の OS で走らせる。$1 は cc1 の選択肢。libc30・C の
# 試験・ncc2 を訳し，試験は .expect と，ncc2 はその出す .s を元の ncc2 と比べる
gcc_run() {
    opt=$1
    d="$work/gccrun/$(printf '%s' "$opt" | tr -c 'A-Za-z0-9' _)"
    rm -rf "$d"
    mkdir -p "$d/lib" "$d/root"
    for f in stage020/libsf1.c stage020/cxxrt1/rt.c stage020/libc30/src/*.c stage020/libc30/posix/*.c; do
        case "$f" in */src/morecore.c) continue ;; esac     # posix/morecore.c を使う
        # shellcheck disable=SC2086
        gcc_obj "$f" "$d/lib/$(echo "${f#stage020/}" | tr / _ | sed 's/\.c$/.o/')" $opt -ffreestanding
    done
    for f in stage020/libc30/src/*.s stage020/libc30/posix/*.s; do
        "$h/nas2" -o "$d/lib/$(basename "$f" .s)_s.o" "$f"
    done
    "$h/nar1" rcs "$d/libc.a" "$d"/lib/*.o
    "$h/nas2" -o "$d/abi_s.o" tests/stage018/c/abi.s
    for f in tests/stage018/c/*.c tests/stage020/c/*.c stage020/ncc2.c; do
        b=$(basename "$f" .c)
        [ "$opt" = -O0 ] && [ "$b" = dce ] && continue
        # shellcheck disable=SC2086
        gcc_obj "$f" "$d/$b.o" $opt
        x=
        [ "$b" = abi ] && x="$d/abi_s.o"
        # shellcheck disable=SC2086
        "$h/nld2" -T stage020/app30.lds -o "$d/root/$b" "$d/lib/crt0_s.o" "$d/$b.o" $x "$d/libc.a" \
            || die "結合できない: $b"
        [ "$b" = ncc2 ] || printf '%s > %s.out\necho "rc $?" >> %s.out\n' "$b" "$b" "$b"
    done > "$d/root/go.sh"
    # C と C++ の単位を 1 つずつ
    cp "$d/ncc2.i" "$d/root/c.i"
    cp "$work/obj/gcc_recog.i" "$d/root/cc.i"
    printf 'ncc2 -o c.s c.i\nncc2 -x c++ -o cc.s cc.i\n' >> "$d/root/go.sh"
    "$h/ncc2" -o "$d/c.s" "$d/root/c.i"
    "$h/ncc2" -x c++ -o "$d/cc.s" "$d/root/cc.i"
    OS18_KERNEL=${OS18_KERNEL:-kernel33.bin} sh tools/os18.sh run "$d/root" "$d/out"
    rc=0 n=0
    for f in tests/stage018/c/*.expect tests/stage020/c/*.expect; do
        b=$(basename "$f" .expect)
        # dce は最適化で消える参照を試すので -O0 では組めない
        [ "$opt" = -O0 ] && [ "$b" = dce ] && continue
        # 64 bit の値を 65 桁ずらす行は，C の決めない動作なので比べない
        grep -v '^shift 65 ' "$f" > "$d/want"
        grep -v '^shift 65 ' "$d/out/$b.out" > "$d/got"
        if cmp -s "$d/want" "$d/got"; then n=$((n + 1)); else echo "FAIL  gcc $opt $b"; rc=1; fi
    done
    for f in c cc; do
        cmp -s "$d/$f.s" "$d/out/$f.s" || { echo "FAIL  gcc $opt ncc2 ($f)"; rc=1; }
    done
    echo "gcc $opt: 試験 $n 個，ncc2 は $(wc -c < "$d/root/ncc2") バイト"
    return $rc
}

# GCC の単位 (cxx と cc) と libc30 (lib) を GCC 自身で訳す時の選択肢
gcc_flags() {
    case "$1" in
    cxx) f='-std=gnu++98 -fno-exceptions -fno-rtti -fno-asynchronous-unwind-tables -fpermissive' ;;
    cc) f='-std=gnu99 -fgnu89-inline' ;;
    lib) echo "-quiet -march=rv32ima -w $lib_flags -O2 -ffreestanding -fpreprocessed"; return ;;
    esac
    echo "-quiet -march=rv32ima -O2 -w -fno-common $f -fpreprocessed"
}

# 前処理済みの単位 $2 ($1 は cxx か cc) を host の cc1plus か cc1 の -O2 で訳し，
# nas2 で .o にする。「単位 状態」を出す
gccobj1() {
    b="$work/gccobj/$2" i="$work/obj/$2.i" st=ok p=cc1
    [ "$1" = cc ] || p=cc1plus
    # 入力と道具より新しい .o があれば使う (止まっても続きから始められる)
    if [ "$b.o" -nt "$i" ] && [ "$b.o" -nt "$h/nas2" ] && [ "$b.o" -nt "$ref/obj/gcc/$p" ]; then
        echo "$2 ok"
        return
    fi
    # GCC 7 の RISC-V には -mlong-double-64 が無い。libc30 は long double を double と
    # 同じ型とするので，GMP・MPFR・MPC の単位は型の名前を書き換えて訳す
    case "$2" in
    gmp_* | mpfr_* | mpc_*)
        sed 's/long  *double/double/g' "$i" > "$b.i"
        i="$b.i" ;;
    esac
    # shellcheck disable=SC2046
    "$ref/obj/gcc/$p" $(gcc_flags "$1") "$i" -o "$b.s" 2> "$b.err" || st=$p
    [ "$st" != ok ] || { "$h/nas2" -o "$b.new" "$b.s" 2> "$b.err" && mv "$b.new" "$b.o"; } || st=nas2
    echo "$2 $st"
}

# cc1 と cc1plus を GCC 7.5.0 自身の -O2 で訳し，stone の OS の実行形式にする
# (tmp/gen20/bin/cc1.gcc，cc1plus.gcc)。先に objs cc1・cc1plus・cc1c が要る
boot() {
    mkdir -p "$work/gccobj"
    {
        cat "$work/objs-cc1.txt" "$work/objs-cc1plus.txt" | awk -F'\t' '{ print "cxx", $1 }'
        awk -F'\t' '{ print "cc", $1 }' "$work/objs-cc1c.txt"
    } | sed 's|\.o$||; s|/|_|g' | xargs -P "$jobs" -n 2 sh tools/gen20.sh gccobj1 \
        | LC_ALL=C sort > "$work/objs-gcc.txt"
    if grep -v ' ok$' "$work/objs-gcc.txt"; then die "GCC で組めない単位がある"; fi
    boot_link
}

# boot の後半: libc30 を訳し，結合する
boot_link() {
    mkdir -p "$work/gccobj/lib"
    for f in stage020/libsf1.c stage020/cxxrt1/rt.c stage020/libc30/src/*.c stage020/libc30/posix/*.c; do
        case "$f" in */src/morecore.c) continue ;; esac
        gcc_obj "$f" "$work/gccobj/lib/$(echo "${f#stage020/}" | tr / _ | sed 's/\.c$/.o/')" -O2 -ffreestanding
    done
    for f in stage020/libc30/src/*.s stage020/libc30/posix/*.s; do
        "$h/nas2" -o "$work/gccobj/lib/$(basename "$f" .s)_s.o" "$f"
    done
    rm -f "$work/gccobj/libc.a" "$work/gccobj/cc1lib.a"
    "$h/nar1" rcs "$work/gccobj/libc.a" "$work"/gccobj/lib/*.o
    # shellcheck disable=SC2046
    "$h/nar1" rcs "$work/gccobj/cc1lib.a" $(oklist "$work/objs-cc1c.txt" | sed "s|$work/obj/|$work/gccobj/|")
    for p in cc1 cc1plus; do
        # shellcheck disable=SC2046
        "$h/nld2" -T stage020/app30.lds -o "$work/bin/$p.gcc" "$work/gccobj/lib/crt0_s.o" \
            $(prog_objs $p | sed "s|$work/obj/|$work/gccobj/|") "$work/gccobj/cc1lib.a" \
            "$work/gccobj/libc.a" || die "結合できない: $p.gcc"
        echo "$p.gcc: $(wc -c < "$work/bin/$p.gcc") バイト"
    done
}

# 束 $1 の単位を，stone の OS の上の cc1plus.gcc か cc1.gcc と nas2 で訳し，boot が
# 作った .o と比べる。同じなら印を置く
stage3_batch() {
    d="$work/stage3/$1" k=${1%-*} p=cc1
    [ "$k" != cxx ] || p=cc1plus
    rm -rf "$d"
    mkdir -p "$d/root"
    cp "$work/stage3/bin/$p" "$work/stage3/bin/nas2" "$d/root/"
    awk -v b="$1" '$1 == b { print $2, $3 }' "$work/stage3/batches.txt" > "$d/list"
    while read -r b i; do
        cp "$i" "$d/root/${b##*/}.i"
        echo "$p $(gcc_flags "$k") ${b##*/}.i -o t.s"
        echo "echo \"$p $b \$?\""
        echo "nas2 -o ${b##*/}.o t.s"
        echo "echo \"nas2 $b \$?\""
    done < "$d/list" > "$d/root/go.sh"
    OS18_KERNEL=${OS18_KERNEL:-kernel33.bin} OS18_IMGSIZE=268435456 \
        sh tools/os18.sh run "$d/root" "$d/out" || return 1
    bad=0
    while read -r b i; do
        cmp -s "$d/out/${b##*/}.o" "$work/gccobj/$b.o" || { echo "FAIL  $b"; bad=1; }
    done < "$d/list"
    [ "$bad" = 0 ] || return 1
    rm -rf "$d/root" "$d/out"
    : > "$work/stage3/$1.ok"
    echo "ok    $1 ($(grep -c . "$d/list") 単位)"
}

# GCC の自己訳。boot が作った cc1 と cc1plus を stone の OS の上で走らせて，自分自身の
# 単位と libc30 をすべて訳す。.o がすべて同じなら，結合した結果も同じになる
stage3() {
    s="$work/stage3"
    mkdir -p "$s/bin"
    sh tools/ncc20.sh app "$work/lib" "$s/bin/nas2.new" stage020/nas2.c
    cp "$work/bin/cc1.gcc" "$s/bin/cc1.new"
    cp "$work/bin/cc1plus.gcc" "$s/bin/cc1plus.new"
    for p in cc1 cc1plus nas2; do
        if ! cmp -s "$s/bin/$p.new" "$s/bin/$p"; then
            mv "$s/bin/$p.new" "$s/bin/$p"
            rm -f "$s"/*.ok             # 道具が変われば，前の結果は使えない
        fi
    done
    {
        cat "$work/objs-cc1.txt" "$work/objs-cc1plus.txt" | awk -F'\t' '{ print "cxx", $1 }'
        awk -F'\t' '{ print "cc", $1 }' "$work/objs-cc1c.txt"
        (cd "$work/gccobj" && for f in lib/*.i; do echo "lib ${f%.i}.o"; done)
    } | while read -r k o; do
        case "$k" in
        lib) b=${o%.o} i="$work/gccobj/$b.i" ;;
        *) b=$(echo "${o%.o}" | tr / _) i="$work/obj/$b.i"
           case "$b" in gmp_* | mpfr_* | mpc_*) i="$work/gccobj/$b.i" ;; esac ;;
        esac
        echo "$k $b $i $(wc -c < "$i")"
    done | awk -v max="$stage3_max" '
        $1 != k || sum + $4 > max || cnt >= 40 { if ($1 != k) n = 0; k = $1; n++; sum = cnt = 0 }
        { sum += $4; cnt++; printf "%s-%03d %s %s\n", k, n, $2, $3 }' > "$s/batches.new"
    awk '{ print $3 }' "$s/batches.new" | while read -r i; do cksum < "$i"; done > "$s/sum.new"
    if ! cmp -s "$s/batches.new" "$s/batches.txt" || ! cmp -s "$s/sum.new" "$s/sum.txt"; then
        rm -f "$s"/*.ok
        mv "$s/batches.new" "$s/batches.txt"
        mv "$s/sum.new" "$s/sum.txt"
    fi
    awk '{ print $1 }' "$s/batches.txt" | sort -u | while read -r b; do
        [ -e "$s/$b.ok" ] || echo "$b"
    done | xargs -P "$run_jobs" -n 1 sh tools/gen20.sh stage3-batch || true
    n=$(awk '{ print $1 }' "$s/batches.txt" | sort -u | grep -c .)
    ok=$(find "$s" -maxdepth 1 -name '*.ok' | grep -c .) || true
    echo "stage3: $(grep -c . "$s/batches.txt") 単位を $n 束に分け，$ok 束が一致"
    [ "$n" -gt 0 ] && [ "$ok" = "$n" ]
}

# C++ の単位 $1 (ソースの経路) を前処理から訳す cc1plus の命令行 (出力は除く)。経路は
# リポジトリからの相対にする。host と stone の OS で同じ階層に置き，__FILE__ を
# 使う診断の文字列も同じにするためである
src_cmd() {
    w=${work#"$repo_root"/} x=${ext#"$repo_root"/} v=${src#"$repo_root"/}
    c=${cxx#"$repo_root"/} l=${libc#"$repo_root"/}
    case "$1" in
    */libcpp/*) inc="-I$w/libcpp -I$v/libcpp -I$v/include -I$v/libcpp/include" ;;
    *) inc="-DIN_GCC -DCROSS_DIRECTORY_STRUCTURE -I$w/gcc -I$v/gcc -I$v/include
        -I$v/libcpp/include -I$w/gmp -I$x/mpfr/src -I$x/mpc/src
        -I$v/libdecnumber -I$v/libdecnumber/dpd -I$w/libdecnumber
        -I$v/libbacktrace -I$w/libbacktrace -I$v/zlib" ;;
    esac
    # shellcheck disable=SC2086
    echo "cc1plus -quiet -march=rv32ima -O2 -w -fno-common -std=gnu++98 -fno-exceptions -fno-rtti" \
        "-fno-asynchronous-unwind-tables -fpermissive -nostdinc -DHAVE_CONFIG_H" \
        $inc "-isystem $c -isystem $l $1"
}

# GCC で訳した cc1plus ($work/bin/cc1plus.gcc) に，stone の OS の上で前処理もさせる。
# 引数は GCC のソース (docs/external/gcc7 からの相対)。読む見出しは host の cc1plus の
# -MD で調べて同じ階層に置く。.s を host の cc1plus のものとバイト単位で比べる
src_same() {
    [ $# -gt 0 ] || set -- gcc/vec.c gcc/cfg.c gcc/recog.c gcc/cp/lex.c libcpp/lex.c libcpp/macro.c
    d="$work/srcrun"
    rm -rf "$d"
    mkdir -p "$d/root" "$d/host"
    cp "$work/bin/cc1plus.gcc" "$d/root/cc1plus"
    : > "$d/deps"
    for u in "$@"; do
        b=$(echo "${u%.c}" | tr / _)
        f="${src#"$repo_root"/}/$u"
        # shellcheck disable=SC2046
        PATH="$ref/obj/gcc:$PATH" $(src_cmd "$f") -MD "$d/$b.d" -o "$d/host/$b.s" \
            || die "host の cc1plus が訳せない: $u"
        sed 's/^[^ ]*://; s/\\$//' "$d/$b.d" | tr ' ' '\n' | grep . >> "$d/deps"
        echo "$(src_cmd "$f") -o $b.s"
        echo "echo \"rc $b \$?\""
    done > "$d/root/go.sh"
    sort -u "$d/deps" | while read -r f; do
        mkdir -p "$d/root/$(dirname "$f")"
        cp "$f" "$d/root/$f"
    done
    OS18_KERNEL=${OS18_KERNEL:-kernel33.bin} OS18_MAXENT=4096 sh tools/os18.sh run "$d/root" "$d/out"
    rc=0 n=0
    for f in "$d"/host/*.s; do
        if cmp -s "$f" "$d/out/${f##*/}"; then n=$((n + 1)); else echo "FAIL  src ${f##*/}"; rc=1; fi
    done
    [ $rc = 0 ] || tail -5 "$d/out.console"
    echo "src: $n / $# 個の .s が一致 (読んだファイル $(sort -u "$d/deps" | grep -c .) 個)"
    return $rc
}

# 生成器 $1 (build/genX) を結合する。先に objs c と objs cxx が要る
link() {
    mkdir -p "$work/bin"
    # shellcheck disable=SC2046
    "$h/nld2" -T stage020/app30.lds -o "$work/bin/${1#build/}" "$work/lib/libc30_posix_crt0_s.o" \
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
    genconditions) echo "gencondmd.c $md" ;;
    gencondmd) echo 'insn-conditions.md' ;;
    genattr | genattr-common | gencodes | genconfig | genflags | gentarget-def)
        echo "insn-${1#gen}.h $md insn-conditions.md" ;;
    genemit | genextract | genoutput | genpeep | genautomata | genrecog)
        echo "insn-${1#gen}.c $md insn-conditions.md" ;;
    genpreds)
        echo "insn-preds.c $md"
        echo "tm-preds.h -h $md"
        echo "tm-constrs.h -c $md" ;;
    genopinit) echo "- $md insn-conditions.md -hinsn-opinit.h -cinsn-opinit.c" ;;
    genattrtab)
        echo "- $md insn-conditions.md -Ainsn-attrtab.c -Dinsn-dfatab.c -Linsn-latencytab.c" ;;
    gencfn-macros)
        echo 'case-cfn-macros.h -c'
        echo 'cfn-operators.pd -o' ;;
    genmatch)
        echo 'gimple-match.c --gimple s/gcc/match.pd'
        echo 'generic-match.c --generic s/gcc/match.pd' ;;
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
    genmatch)
        mkdir -p "$2/s/gcc"
        cp "$src/gcc/match.pd" "$2/s/gcc/"
        cp "$ref/obj/gcc/cfn-operators.pd" "$2/" ;;
    gengenrtl | gencheck | genmodes | gencondmd | gencfn-macros) ;;
    gen*)
        # 機械の記述 (*.md) を，元の木と同じ配置で s/ に写す
        cp "$ref/obj/gcc/insn-conditions.md" "$2/"
        mkdir -p "$2/s/gcc/config/riscv"
        cp "$src/gcc/common.md" "$2/s/gcc/"
        cp "$src"/gcc/config/riscv/*.md "$2/s/gcc/config/riscv/" ;;
    esac
}

# host の基準の置き場。HOST_WIDE_INT の定数を C の字面で書き出す生成器は，接尾
# (L か LL) が host の long の幅に依る。その生成器だけは，int64_t を long としない
# stone と同じ設定 (INT64_T_IS_LONG 無し) で，C++ の単位を host の g++ で組み直す
host_bin() {
    g=$1
    case "$g" in
    genrecog) ;;
    *) echo "$ref/obj/gcc/build"; return ;;
    esac
    r="$work/refll/$g"
    rm -rf "$r"
    mkdir -p "$r/obj"
    printf '#include "bconfig.h"\n#undef INT64_T_IS_LONG\n' > "$r/ll.h"
    awk -v p="build/$g" '$1 == p && $2 == "cxx" { print $3 }' "$ref/units.txt" > "$r/units"
    while read -r o; do
        nr=$(awk -v o="$o" '$2 == o { print $4; exit }' "$ref/compiles.txt")
        [ -n "$nr" ] || die "host の命令行が無い: $o"
        # 記録した命令行の出力先だけを替え，見出しを足す
        eval "set -- $(sed -n "${nr}p" "$ref/cmds.txt" | cut -f3)"
        prev=
        for a in "$@"; do
            shift
            if [ "$prev" = -o ]; then a="$r/obj/$(echo "$o" | tr / _)"; fi
            prev=$a
            set -- "$@" "$a"
        done
        (cd "$ref/obj/gcc" && g++ -std=gnu++98 -include "$r/ll.h" "$@") \
            || die "host で組めない: $o"
    done < "$r/units"
    g++ -no-pie -o "$r/$g" "$r"/obj/*.o "$(echo "$ref"/obj/build-*/libiberty/libiberty.a)" \
        || die "host で結合できない: $g"
    echo "$r"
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
    # 名前だけで呼ぶ (argv[0] を出力に書く生成器がある)
    hb=$(host_bin "$g")
    (cd "$d/host" && PATH="$hb:$PATH" sh ../root/go.sh > ../host.console 2>&1)
    OS18_KERNEL=${OS18_KERNEL:-kernel33.bin} sh tools/os18.sh run "$d/root" "$d/out"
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
    "$h/nas2" -o "$d/t.o" "$d/t.s"
    "$h/nld2" -T stage020/app30.lds -o "$d/root/t" "$work/lib/libc30_posix_crt0_s.o" "$d/t.o" \
        "$work/libiberty.a" "$work/lib/libc30.a"
    echo t > "$d/root/boot"
    OS18_KERNEL=${OS18_KERNEL:-kernel33.bin} sh tools/os18.sh run "$d/root" "$d/out"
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
link-cc1) link_cc1 cc1 ;;
link-cc1plus) link_cc1 cc1plus ;;
link-driver) link_driver ;;
driver) driver ;;
libgcc) libgcc ;;
libgcc-self) libgcc_self ;;
installed) installed ;;
autoconf) autoconf ;;
gcc-conf) gcc_conf ;;
gcc-gen) gcc_gen ;;
gcc-gen-check) gcc_gen_check "$work/gccgen/out/w/b" ;;
part-self) part_self "$1" ;;
parts-self) parts_self "$@" ;;
self) self ;;
self-batch) self_batch "$1" ;;
self-link) self_link ;;
cc1 | cc1plus | cc1.gcc | cc1plus.gcc) cc1_same "$cmd" "$@" ;;
gcc-run) gcc_run "$1" ;;
gccobj1) gccobj1 "$@" ;;
boot) boot ;;
boot-link) boot_link ;;
stage3) stage3 ;;
src) src_same "$@" ;;
stage3-batch) stage3_batch "$1" ;;
run)
    # all は 28 個すべて。生成器ごとに作業の directory が別なので並べて走らせる
    # shellcheck disable=SC2086
    [ "$*" = all ] && set -- $all_gens
    mkdir -p "$work/run"
    # 前の結果を残さない (途中で止まった時に，古い合格を数えないため)
    for g in "$@"; do rm -f "$work/run/$g.ok" "$work/run/$g.log"; done
    printf '%s\n' "$@" | xargs -P "$run_jobs" -n 1 sh tools/gen20.sh run1 || true
    rc=0
    for g in "$@"; do
        cat "$work/run/$g.log" || true
        [ -e "$work/run/$g.ok" ] && echo "PASS  $g" || rc=1
    done
    exit $rc
    ;;
run1)
    rm -f "$work/run/$1.ok"
    if run "$1" > "$work/run/$1.log" 2>&1; then : > "$work/run/$1.ok"; else exit 1; fi
    ;;
*) echo "usage: gen20.sh {config | units <c|cxx|cc1|cc1plus|cc1c> | objs <c|cxx|cc1|cc1plus|cc1c> | link <build/genX> | link-cc1 | link-cc1plus | link-driver | driver | libgcc | libgcc-self | installed | autoconf | gcc-conf | gcc-gen | parts-self <部品>... | self | self-link | cc1 <opt> [<file.c>...] | cc1plus <opt> [<file.cc>...] | gcc-run <opt> | boot | stage3 | src [<file.c>...] | run all|<genX>... | iberty}" >&2; exit 2 ;;
esac
