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
#   sh6       シェルの新しい世代 (S4。11 章)。stage017 の re2 を使う
#
# libc27 と npp1・ncc・mk21 は cc15as で訳し，前処理は stage016 の pp
# (tmp/build/pp16.bin) で行う。npp1・ncc・mk21 は libc27 とリンクする。
# kernel30・kernel31 は kernel29 と同じ手順 (cc15p と ld16。前置部は 'K')
# で組む

# libc27 の見出しを前処理器へ渡す形で並べる。最後の引数が翻訳単位で，
# その前に足した見出しは #include "..." で参照できる
libc27_headers() {
    sh tools/bundle.sh stage019/libc27/include/*.h \
        "sys/time.h=stage019/libc27/include/sys/time.h" \
        "sys/times.h=stage019/libc27/include/sys/times.h" \
        "sys/stat.h=stage019/libc27/include/sys/stat.h" \
        "sys/types.h=stage019/libc27/include/sys/types.h" \
        "$@"
}

# libc27 の部品 stage019/libc27/<部品>.c を tmp/build/l27_<名前>.o に訳す
libc27_run() {
    libc27_headers "stage019/libc27/$1.c" \
        | sh tools/env.sh qemu tmp/build/pp16.bin > "tmp/build/l27_$2.i"
    sh tools/env.sh qemu tmp/build/cc15as.bin < "tmp/build/l27_$2.i" \
        > "tmp/build/l27_$2.o"
    nonempty "tmp/build/l27_$2.o"
}

# <ソース> を cc15as で tmp/build/<名前>.o に訳す。残りの引数は足す見出し
obj19_run() {
    name=$1
    src=$2
    shift 2
    libc27_headers "$@" "$src" \
        | sh tools/env.sh qemu tmp/build/pp16.bin > "tmp/build/$name.i"
    sh tools/env.sh qemu tmp/build/cc15as.bin < "tmp/build/$name.i" \
        > "tmp/build/$name.o"
    nonempty "tmp/build/$name.o"
}

# stage019/<名前>.c を OS の実行形式 tmp/build/<名前> に組む。
# 残りの引数のうち .h は足す見出し，.o は一緒にリンクする部品
prog19_run() {
    name=$1
    shift
    hdrs=
    objs=
    for a in "$@"; do
        case $a in
        *.h) hdrs="$hdrs $a" ;;
        *.o) objs="$objs $a" ;;
        esac
    done
    # shellcheck disable=SC2086
    obj19_run "$name" "stage019/$name.c" $hdrs || return 1
    # shellcheck disable=SC2086
    sh tools/ld18.sh -o "tmp/build/$name" -L tmp/build/l27_*.o \
        tmp/build/rt64.o tmp/build/rtfp.o -N "tmp/build/$name.o" $objs
}

# libc27 の部品 (libc26 の部品に posix/env を足したもの)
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

# libc27 の生成物の名前 (tmp/build からの相対) を並べる
libc27_outs() {
    for f in $LIBC27_PARTS; do
        echo "l27_$(echo "$f" | tr / _).o"
    done
}

build_stage019() {
    for f in $LIBC27_PARTS; do
        n=$(echo "$f" | tr / _)
        step "l27_$n" "l27_$n.o" \
            -- "stage019/libc27/$f.c" stage019/libc27/include/*.h \
               stage019/libc27/include/sys/*.h \
               tmp/build/pp16.bin tmp/build/cc15as.bin \
            -- libc27_run "$f" "$n" || return 1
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
    # 正規表現機構 re2 (stage017) を libc27 の見出しで訳し直す。
    # stage017 の re2.o は libc23 の見出しで訳したものなので使わない
    step re2_19 re2_19.o \
        -- stage017/re2.c stage017/re2.h stage019/libc27/include/*.h \
           tmp/build/pp16.bin tmp/build/cc15as.bin \
        -- obj19_run re2_19 stage017/re2.c stage017/re2.h || return 1
    step sh6 sh6 \
        -- stage019/sh6.c stage017/re2.h stage019/libc27/include/*.h \
           stage019/libc27/include/sys/*.h tmp/build/re2_19.o \
           tmp/build/pp16.bin tmp/build/cc15as.bin tmp/build/ld18.bin \
           tmp/build/l27_*.o tmp/build/rt64.o tmp/build/rtfp.o \
           tools/ld18.sh \
        -- prog19_run sh6 stage017/re2.h tmp/build/re2_19.o || return 1
    for k in kernel30 kernel31; do
        step "$k" "$k.bin" \
            -- "stage019/$k.c" tmp/build/cc15p.bin tmp/build/pp16.bin \
               tmp/build/ld16.bin \
            -- kern19 "$k" "stage019/$k.c" || return 1
    done
}

do_stage019() {
    # shellcheck disable=SC2046
    run_stage stage019 $(libc27_outs) \
        npp1 ncc mk21 re2_19.o sh6 kernel30.bin kernel31.bin \
        -- stage019/npp1.c stage019/ncc.c stage019/mk21.c stage019/kernel30.c \
           stage019/kernel31.c stage019/sh6.c stage017/re2.c stage017/re2.h \
           stage019/libc27/include/*.h stage019/libc27/include/sys/*.h \
           stage019/libc27/src/*.c stage019/libc27/posix/*.c \
           tmp/build/stage018.stamp tools/build/stage019.sh tools/bundle.sh \
           tools/ld18.sh
}
