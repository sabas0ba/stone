# stage019 のビルド手順と，入力・生成物の宣言。
#
# stone の中で Linux を組むための道具 (docs/stage019-linux.md 7 章)。
#
#   npp1      前処理器 (S1。8 章)
#   ncc       gcc の命令行を受けるドライバ (S2。9 章)
#   mk21      make の新しい世代 (S3。10 章)
#   kernel30  spawn の引数の上限を広げたカーネル (S2。9 章)
#   libc27    環境変数を持つ libc (S3。10.5 節)
#   kernel31  子へ環境を渡すカーネル (S3。10.5 節)
#   libc28    spawnf と getpid を持つ libc (S4。11.5 節)
#   libc29    Linux の補助プログラムが使う関数と見出しを持つ libc (S5。12 章)
#   kernel32  標準入出力の位置を親子で共有し，spawn の追記と複製を受ける
#             カーネル (S4。11.5 節)
#   sh6       シェルの新しい世代 (S4。11 章)。stage017 の re2 を使う
#   bc1       bc の部分集合 (S4。11.8 節)
#   sed4      sed の新しい世代 (S5。12.8 節)。stage017 の re2 を使う
#   hcc       Kbuild の HOSTCC として呼ぶドライバ (S5。12.6 節)
#   cc15atcmd cc15at (stage015) を 'E' の前置部で組み直した OS のコマンド
#             (S5。12.6 節)
#
# libc27・libc28 と npp1・ncc・mk21・sh6・bc1 は cc15as で訳し，前処理は
# stage016 の pp (tmp/build/pp16.bin) で行う。npp1・ncc・mk21 は libc27 と，
# sh6・bc1・sed4 は libc28 と，hcc は libc29 とリンクする。kernel30〜kernel32 は kernel29 と同じ手順 (cc15p と
# ld16。前置部は 'K') で組む

# libc29 で足した下の階層の見出し (sys/mman.h・netinet/in.h)
libc_more_headers() {
    if [ "$1" -ge 29 ]; then
        echo "sys/mman.h=stage019/libc$1/include/sys/mman.h"
        echo "netinet/in.h=stage019/libc$1/include/netinet/in.h"
    fi
}

# libc<世代> の見出しを前処理器へ渡す形で並べる。最後の引数が翻訳単位で，
# その前に足した見出しは #include "..." で参照できる
libc_headers() {
    g=$1
    shift
    sh tools/bundle.sh "stage019/libc$g"/include/*.h \
        "sys/time.h=stage019/libc$g/include/sys/time.h" \
        "sys/times.h=stage019/libc$g/include/sys/times.h" \
        "sys/stat.h=stage019/libc$g/include/sys/stat.h" \
        "sys/types.h=stage019/libc$g/include/sys/types.h" \
        $(libc_more_headers "$g") \
        "$@"
}

# libc<世代> の部品 stage019/libc<世代>/<部品>.c を tmp/build/l<世代>_<名前>.o
# に訳す
libc_run() {
    libc_headers "$1" "stage019/libc$1/$2.c" \
        | sh tools/env.sh qemu tmp/build/pp16.bin > "tmp/build/l$1_$3.i"
    sh tools/env.sh qemu tmp/build/cc15as.bin < "tmp/build/l$1_$3.i" \
        > "tmp/build/l$1_$3.o"
    nonempty "tmp/build/l$1_$3.o"
}

# <ソース> を libc<世代> の見出しで cc15as にかけ，tmp/build/<名前>.o に訳す。
# 残りの引数は足す見出し
obj_run() {
    g=$1
    name=$2
    src=$3
    shift 3
    libc_headers "$g" "$@" "$src" \
        | sh tools/env.sh qemu tmp/build/pp16.bin > "tmp/build/$name.i"
    sh tools/env.sh qemu tmp/build/cc15as.bin < "tmp/build/$name.i" \
        > "tmp/build/$name.o"
    nonempty "tmp/build/$name.o"
}

# stage019/<名前>.c を libc<世代> とリンクして OS の実行形式
# tmp/build/<名前> に組む。残りの引数のうち .h は足す見出し，.o は一緒に
# リンクする部品
prog_run() {
    g=$1
    name=$2
    shift 2
    hdrs=
    objs=
    for a in "$@"; do
        case $a in
        *.h) hdrs="$hdrs $a" ;;
        *.o) objs="$objs $a" ;;
        esac
    done
    # shellcheck disable=SC2086
    obj_run "$g" "$name" "stage019/$name.c" $hdrs || return 1
    # shellcheck disable=SC2086
    sh tools/ld18.sh -o "tmp/build/$name" -L "tmp/build/l${g}_"*.o \
        tmp/build/rt64.o tmp/build/rtfp.o -N "tmp/build/$name.o" $objs
}

# libc27 で組む道具のための短い名前
prog19_run() { prog_run 27 "$@"; }

# libc27 の部品 (libc26 の部品に posix/env を足したもの)。libc28 も同じ部品
# から成る
LIBC27_PARTS="src/string src/ctype src/stdlib src/morecore src/misc15 \
    src/misc26 posix/sys posix/morecore posix/stdio posix/assert posix/dir \
    posix/signal posix/sys26 posix/env"

# カーネルを 1 つ作る (前置部は 'K')。stage017.sh の kern17 と同じ方法だが，
# この階層のことはこの階層で書く
kern19() {
    sh tools/bundle.sh "$2" \
        | sh tools/env.sh qemu tmp/build/pp16.bin > "tmp/build/${1}.i"
    sh tools/env.sh qemu tmp/build/cc15p.bin < "tmp/build/${1}.i" \
        > "tmp/build/${1}.o"
    { printf 'K'; cat "tmp/build/${1}.o"; printf '\0'; } \
        | sh tools/env.sh qemu tmp/build/ld16.bin > "tmp/build/${1}.bin"
    echo "built tmp/build/${1}.bin" >&2
}

# tmp/build/<元>.o を 'E' の前置部で組み直して tmp/build/<名前> にする
cmd19_run() {
    { printf 'E'; cat "tmp/build/${2}.o"; printf '\0'; } \
        | sh tools/env.sh qemu tmp/build/ld16.bin > "tmp/build/$1"
    echo "built tmp/build/$1" >&2
}

# libc29 の部品 (libc28 の部品に src/misc29 と posix/sys29 を足したもの)
LIBC29_PARTS="$LIBC27_PARTS src/misc29 posix/sys29"

# libc<世代> の部品を並べる
libc_parts() {
    if [ "$1" -ge 29 ]; then echo "$LIBC29_PARTS"; else echo "$LIBC27_PARTS"; fi
}

# libc<世代> の生成物の名前 (tmp/build からの相対) を並べる
libc_outs() {
    for f in $(libc_parts "$1"); do
        echo "l$1_$(echo "$f" | tr / _).o"
    done
}

build_stage019() {
    for g in 27 28 29; do
        for f in $(libc_parts "$g"); do
            n=$(echo "$f" | tr / _)
            step "l${g}_$n" "l${g}_$n.o" \
                -- "stage019/libc$g/$f.c" "stage019/libc$g"/include/*.h \
                   "stage019/libc$g"/include/sys/*.h \
                   tmp/build/pp16.bin tmp/build/cc15as.bin \
                -- libc_run "$g" "$f" "$n" || return 1
        done
    done
    for p in npp1 ncc mk21; do
        step "$p" "$p" \
            -- "stage019/$p.c" stage019/libc27/include/*.h \
               stage019/libc27/include/sys/*.h \
               tmp/build/pp16.bin tmp/build/cc15as.bin tmp/build/ld18.bin \
               tmp/build/l27_*.o tmp/build/rt64.o tmp/build/rtfp.o \
               tools/ld18.sh \
            -- prog19_run "$p" || return 1
    done
    # 正規表現機構 re2 (stage017) を sh6 と同じ libc28 の見出しで訳し直す。
    # stage017 の re2.o は libc23 の見出しで訳したものなので使わない
    step re2_19 re2_19.o \
        -- stage017/re2.c stage017/re2.h stage019/libc28/include/*.h \
           tmp/build/pp16.bin tmp/build/cc15as.bin \
        -- obj_run 28 re2_19 stage017/re2.c stage017/re2.h || return 1
    step sh6 sh6 \
        -- stage019/sh6.c stage017/re2.h stage019/libc28/include/*.h \
           stage019/libc28/include/sys/*.h tmp/build/re2_19.o \
           tmp/build/pp16.bin tmp/build/cc15as.bin tmp/build/ld18.bin \
           tmp/build/l28_*.o tmp/build/rt64.o tmp/build/rtfp.o \
           tools/ld18.sh \
        -- prog_run 28 sh6 stage017/re2.h tmp/build/re2_19.o || return 1
    step bc1 bc1 \
        -- stage019/bc1.c stage019/libc28/include/*.h \
           stage019/libc28/include/sys/*.h \
           tmp/build/pp16.bin tmp/build/cc15as.bin tmp/build/ld18.bin \
           tmp/build/l28_*.o tmp/build/rt64.o tmp/build/rtfp.o \
           tools/ld18.sh \
        -- prog_run 28 bc1 || return 1
    step sed4 sed4 \
        -- stage019/sed4.c stage017/re2.h stage019/libc28/include/*.h \
           stage019/libc28/include/sys/*.h tmp/build/re2_19.o \
           tmp/build/pp16.bin tmp/build/cc15as.bin tmp/build/ld18.bin \
           tmp/build/l28_*.o tmp/build/rt64.o tmp/build/rtfp.o \
           tools/ld18.sh \
        -- prog_run 28 sed4 stage017/re2.h tmp/build/re2_19.o || return 1
    step hcc hcc \
        -- stage019/hcc.c stage019/libc29/include/*.h \
           stage019/libc29/include/sys/*.h \
           tmp/build/pp16.bin tmp/build/cc15as.bin tmp/build/ld18.bin \
           tmp/build/l29_*.o tmp/build/rt64.o tmp/build/rtfp.o \
           tools/ld18.sh \
        -- prog_run 29 hcc || return 1
    # cc15at を stone の OS のコマンドにする (stage017 の cmdlink と同じ方法)
    step cc15atcmd cc15atcmd \
        -- tmp/build/cc15at.o tmp/build/ld16.bin \
        -- cmd19_run cc15atcmd cc15at || return 1
    for k in kernel30 kernel31 kernel32; do
        step "$k" "$k.bin" \
            -- "stage019/$k.c" tmp/build/cc15p.bin tmp/build/pp16.bin \
               tmp/build/ld16.bin \
            -- kern19 "$k" "stage019/$k.c" || return 1
    done
}

do_stage019() {
    # shellcheck disable=SC2046
    run_stage stage019 $(libc_outs 27) $(libc_outs 28) $(libc_outs 29) \
        npp1 ncc mk21 re2_19.o sh6 bc1 sed4 hcc cc15atcmd kernel30.bin kernel31.bin kernel32.bin \
        -- stage019/npp1.c stage019/ncc.c stage019/mk21.c stage019/kernel30.c \
           stage019/kernel31.c stage019/kernel32.c stage019/sh6.c \
           stage019/bc1.c stage019/sed4.c stage019/hcc.c \
           stage017/re2.c stage017/re2.h \
           stage019/libc27/include/*.h stage019/libc27/include/sys/*.h \
           stage019/libc27/src/*.c stage019/libc27/posix/*.c \
           stage019/libc28/include/*.h stage019/libc28/include/sys/*.h \
           stage019/libc28/src/*.c stage019/libc28/posix/*.c \
           stage019/libc29/include/*.h stage019/libc29/include/sys/*.h \
           stage019/libc29/include/netinet/*.h \
           stage019/libc29/src/*.c stage019/libc29/posix/*.c \
           tmp/build/stage018.stamp tmp/build/cc15at.o \
           tools/build/stage019.sh tools/bundle.sh \
           tools/ld18.sh
}
