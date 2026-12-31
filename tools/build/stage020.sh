# stage020 のビルド手順と，入力・生成物の宣言。
#
# GCC 7 を訳す C++ の処理系 (docs/stage020-cxx.md)。
#
#   ncc2s     ncc2 の種。cc15at で組んだもの
#   ncc2      ncc1 (stage018) を引き継いだ C / C++ コンパイラ
#   nas2      nas1 に，節の COMDAT group の出力を足したアセンブラ
#   sh7       sh6 に，autoconf の configure が使う形を足したシェルと道具
#   awk2      awk1 に，8 進の逃がしを足した awk
#   sed5      sed4 に，同じく t・h・G などの命令を足した sed
#   mk22      mk21 に，接尾辞規則・vpath・中間のファイルを足した make
#   kernel33  kernel32 に，fd の複製 (dup・dup3) を足したカーネル
#   nld2      nld1 に，同じ名前の group を 1 つだけ残す処理を足したリンカ
#
# 2 段で組む。まず libc29 (stage019) と最前線の cc15at (stage015) で種 (ncc2s)
# を組み，次に stone の OS の上で，種に libc30 と ncc2 自身を訳させる。
# テンプレートの置換えの失敗から longjmp で戻るが，libc29 の longjmp は戻らずに
# 止まるためである。種は C を訳すだけなので，その経路を通らない

# stage020/<$2>.c を OS の実行形式 tmp/build/<$1> に組む。残りの引数は
# #include "..." で取り込む見出し
prog20_run() {
    name=$1
    src=$2
    shift 2
    libc_headers 29 "$@" "stage020/$src.c" \
        | sh tools/env.sh qemu tmp/build/pp16.bin > "tmp/build/$name.i"
    sh tools/env.sh qemu tmp/build/cc15at.bin < "tmp/build/$name.i" \
        > "tmp/build/$name.o"
    nonempty "tmp/build/$name.o" || return 1
    sh tools/ld18.sh -o "tmp/build/$name" -L tmp/build/l29_*.o tmp/build/rt64.o \
        tmp/build/rtfp.o -N "tmp/build/$name.o"
}

# stone の OS の上で，種の ncc2 (ncc2s) に libc30 と ncc2 を訳させる。
# 前処理した ncc2 (ncc2.i) と訳したもの (ncc2.s) も残し，試験がホスト版の ncc2 の
# 出力と比べる
self20_run() {
    d=tmp/self20
    rm -rf "$d"
    mkdir -p "$d/root/s/libc30" "$d/root/s/cxxrt1" "$d/root/o"
    cp tmp/build/npp1 tmp/build/nas2 tmp/build/nld2 tmp/build/nar1 "$d/root/"
    cp tmp/build/ncc2s "$d/root/ncc2"
    cp -r stage020/libc30/include stage020/libc30/src stage020/libc30/posix "$d/root/s/libc30/"
    cp stage020/cxxrt1/rt.c "$d/root/s/cxxrt1/"
    cp stage020/*.c stage020/*.h stage020/app30.lds stage017/re2.c stage017/re2.h \
        stage017/awkfmt1.c stage017/awkfmt1.h "$d/root/s/"
    find "$d/root/s" -name '*.license' -exec rm -f {} +
    objs=
    {
        for f in $(cd "$d/root" && ls s/libsf1.c s/cxxrt1/rt.c s/libc30/src/*.c \
            s/libc30/posix/*.c s/libc30/src/*.s s/libc30/posix/*.s s/ncc2.c s/sh7.c s/sed5.c s/awk2.c s/mk22.c \
            s/re2.c s/awkfmt1.c | grep -v src/morecore); do
            o=o/$(echo "${f#s/}" | tr / _)
            case $f in
            *.s) o=${o%.s}_s.o
                 echo "nas2 -o $o $f" ;;
            *)   o=${o%.c}.o
                 echo "npp1 -E -undef -nostdinc -x c -include /s/predef-ncc2.h -I/s -I/s/libc30/include -o ${o%.o}.i $f"
                 echo "ncc2 -o ${o%.o}.s ${o%.o}.i"
                 echo "nas2 -o $o ${o%.o}.s" ;;
            esac
            echo "echo \"rc $o \$?\""
            case $f in
            s/ncc2.c | s/sh7.c | s/sed5.c | s/awk2.c | s/mk22.c | s/re2.c | s/awkfmt1.c) ;;
            *) objs="$objs $o" ;;
            esac
        done
        echo "nar1 rcs o/libc30.a$objs"
        echo 'echo "rc o/libc30.a $?"'
        echo 'nld2 -T s/app30.lds -o o/ncc2 o/libc30_posix_crt0_s.o o/ncc2.o o/libc30.a'
        echo 'echo "rc o/ncc2 $?"'
        for p in sh7 sed5 awk2 mk22; do
            case $p in
            awk2) x=' o/re2.o o/awkfmt1.o' ;;
            mk22) x= ;;
            *) x=' o/re2.o' ;;
            esac
            echo "nld2 -T s/app30.lds -o o/$p o/libc30_posix_crt0_s.o o/$p.o$x o/libc30.a"
            echo "echo \"rc o/$p \$?\""
        done
    } > "$d/root/go.sh"
    OS18_KERNEL=kernel32.bin sh tools/os18.sh run "$d/root" "$d/out" || return 1
    if ! grep -q '^rc o/ncc2 0$' "$d/out.console" || grep '^rc ' "$d/out.console" | grep -qv ' 0$'; then
        echo "ncc2 を ncc2 で組めない:" >&2
        head -20 "$d/out.console" >&2
        return 1
    fi
    cp "$d/out/o/ncc2" "$d/out/o/ncc2.i" "$d/out/o/ncc2.s" "$d/out/o/sh7" "$d/out/o/sed5" \
        "$d/out/o/awk2" "$d/out/o/mk22" tmp/build/
}

build_stage020() {
    step ncc2s ncc2s \
        -- stage020/ncc2.c stage020/sf1.h stage020/sfdec1.h stage020/cxx*.h \
           stage019/libc29/include/*.h stage019/libc29/include/sys/*.h \
           tmp/build/pp16.bin tmp/build/cc15at.bin tmp/build/ld18.bin \
           tmp/build/l29_*.o tmp/build/rt64.o tmp/build/rtfp.o \
           tools/ld18.sh \
        -- prog20_run ncc2s ncc2 stage020/sf1.h stage020/sfdec1.h stage020/cxx*.h || return 1
    for p in nas2 nld2; do
        step $p $p \
            -- stage020/$p.c \
               stage019/libc29/include/*.h stage019/libc29/include/sys/*.h \
               tmp/build/pp16.bin tmp/build/cc15at.bin tmp/build/ld18.bin \
               tmp/build/l29_*.o tmp/build/rt64.o tmp/build/rtfp.o \
               tools/ld18.sh \
            -- prog20_run $p $p || return 1
    done
    step ncc2 ncc2 ncc2.i ncc2.s sh7 sed5 awk2 mk22 \
        -- stage017/re2.c stage017/re2.h stage017/awkfmt1.c stage017/awkfmt1.h stage020/*.c stage020/*.h stage020/app30.lds stage020/cxxrt1/rt.c \
           stage020/libc30/include/*.h stage020/libc30/include/sys/*.h \
           stage020/libc30/src/*.[cs] stage020/libc30/posix/*.[cs] \
           tmp/build/ncc2s tmp/build/npp1 tmp/build/nas2 tmp/build/nld2 tmp/build/nar1 \
           tmp/build/sh2.bin tmp/build/kernel32.bin tools/os18.sh tools/sfs4.sh \
        -- self20_run || return 1
    step kernel33 kernel33.bin \
        -- stage020/kernel33.c tmp/build/cc15p.bin tmp/build/pp16.bin tmp/build/ld16.bin \
        -- kern19 kernel33 stage020/kernel33.c || return 1
}

do_stage020() {
    # shellcheck disable=SC2046
    run_stage stage020 ncc2s nas2 nld2 ncc2 sh7 sed5 awk2 mk22 kernel33.bin \
        -- $(find stage020 -type f ! -name '*.license' | LC_ALL=C sort) \
           tmp/build/stage019.stamp tools/build/stage020.sh tools/bundle.sh \
           tools/ld18.sh
}
