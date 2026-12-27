# stage020 のビルド手順と，入力・生成物の宣言。
#
# GCC 7 を訳す C++ の処理系 (docs/stage020-cxx.md)。
#
#   ncc2      ncc1 (stage018) を引き継いだ C / C++ コンパイラ
#
# C89 で書いてあり，libc29 (stage019) の見出しと最前線の cc15at (stage015) で
# 組む。前処理は stage016 の pp (tmp/build/pp16.bin) で行う。libsf1.c は
# ncc2 自身が訳すもので，ここでは組まない (tests/stage020 が stone の OS の
# 上で組む)

# stage020/<名前>.c を OS の実行形式 tmp/build/<名前> に組む。残りの引数は
# #include "..." で取り込む見出し
prog20_run() {
    name=$1
    shift
    libc_headers 29 "$@" "stage020/$name.c" \
        | sh tools/env.sh qemu tmp/build/pp16.bin > "tmp/build/$name.i"
    sh tools/env.sh qemu tmp/build/cc15at.bin < "tmp/build/$name.i" \
        > "tmp/build/$name.o"
    nonempty "tmp/build/$name.o" || return 1
    sh tools/ld18.sh -o "tmp/build/$name" -L tmp/build/l29_*.o tmp/build/rt64.o \
        tmp/build/rtfp.o -N "tmp/build/$name.o"
}

build_stage020() {
    step ncc2 ncc2 \
        -- stage020/ncc2.c stage020/sf1.h stage020/sfdec1.h stage020/cxx*.h \
           stage019/libc29/include/*.h stage019/libc29/include/sys/*.h \
           tmp/build/pp16.bin tmp/build/cc15at.bin tmp/build/ld18.bin \
           tmp/build/l29_*.o tmp/build/rt64.o tmp/build/rtfp.o \
           tools/ld18.sh \
        -- prog20_run ncc2 stage020/sf1.h stage020/sfdec1.h stage020/cxx*.h || return 1
}

do_stage020() {
    run_stage stage020 ncc2 \
        -- stage020/ncc2.c stage020/sf1.h stage020/sfdec1.h stage020/cxx*.h \
           tmp/build/stage019.stamp tools/build/stage020.sh tools/bundle.sh \
           tools/ld18.sh
}
