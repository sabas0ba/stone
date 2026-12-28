#!/bin/bash
# Stage 20 の検査。設計は docs/stage020-cxx.md。
#
# G0 の 1: ncc2 (ncc1 の新しい世代) の C と浮動小数点を見る。
#
#   1. sf1.h と sfdec1.h がホストの FPU・strtod とビット単位で一致すること
#   2. stone で組んだ ncc2 (cc15at で組んだ種に ncc2 自身を訳させたもの) が
#      stone の OS (kernel33) の上で走り，libsf1 と試験の C を訳せること
#   3. 組んだものが QEMU の上でホストの gcc と同じ出力を出すこと
#      (tests/stage020/c と，C を壊していないことの確かめに tests/stage018/c)
#   4. 扱わない形 (long double など) を止めること
#   5. ホストの cc で組んだ ncc2 と同じ .s を出すこと (試験の C と C++，ncc2 自身)
#   6. Linux 5.4 の C の単位で，.s が ncc1 と変わらないこと
#   7. psABI の libc (libc30) を stone の OS の上で組み，それと結合した試験が
#      同じ OS の上で走って，ホストの libc と同じ出力とファイルを作ること
#   8. C++ の header (cxxrt1) が，ホストの g++ の下で libstdc++ と同じ結果を
#      出すこと
#   9. GCC 7.5.0 の生成器が使う C の単位を訳し，組んだ libiberty が stone の
#      OS の上でホストと同じ結果を出すこと
#  10. ncc2 が訳した C++ の出力と記号の名前がホストの g++ と一致し，
#      生成器が stone の OS の上でホストと同じものを作ること
#
# 6 は Linux の単位 (tools/linux19.sh pre)，9 は GCC 7.5.0 の基準 (tools/gcc7.sh)
# が要るので，無ければ飛ばし，飛ばしたことを出す。
set -u

repo_root=$(CDPATH='' cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$repo_root"
. tests/lib.sh
out=tmp/s20t
rm -rf "$out"
mkdir -p "$out"

ensure_build stage020

hostcc=
command -v "${HOSTCC:-gcc}" > /dev/null 2>&1 && hostcc=1

section "浮動小数点の算法 (docs/stage020-cxx.md 2 章)"

if [ -n "$hostcc" ]; then
    sh tools/ncc20.sh sf 200000 > "$out/sf.log" 2>&1
    r=$?
    sed 's/^/   /' "$out/sf.log"
    report $r "sf: 四則・比較・変換・数の読みがホストの FPU と strtod に一致する"
else
    echo "skip ホストの cc が無い (HOSTCC)。**この節は検査していない**"
fi

section "ncc2: stone の OS の上で C を訳して組む"

[ "$(od -An -c -N 4 tmp/build/ncc2 | tr -d ' ')" = '177ELF' ]
report $? "build: ncc2 が OS の実行形式 (ELF) として組まれている"

cc="$out/cc"
mkdir -p "$cc/root"
cp tmp/build/npp1 tmp/build/ncc2 tmp/build/nas2 tmp/build/nld2 "$cc/root/"
cp tests/stage018/rt/start.s tests/stage018/rt/libc.c "$cc/root/"
cp stage020/libsf1.c stage020/sf1.h "$cc/root/"
ctests=""
for f in tests/stage020/c/*.c tests/stage018/c/*.c; do
    ctests="$ctests $(basename "$f" .c)"
    cp "$f" "$cc/root/"
done
cp tests/stage018/c/abi.s "$cc/root/abi_asm.s"
cp tests/stage020/nas2/far.s "$cc/root/"
# C++ の試験の前処理はホストの cpp にさせる (stone の npp1 は C のもの)
xtests=""
if [ -n "$hostcc" ]; then
    for f in tests/stage020/cxx/func.cc tests/stage020/cxx/names.cc tests/stage020/libc/*.cc; do
        b=$(basename "$f" .cc)
        "${HOSTCC:-gcc}" -E -x c++ -std=gnu++98 -undef -nostdinc -include stage020/predef-ncc2.h \
            -isystem stage020/cxxrt1/include -isystem stage020/libc30/include \
            -o "$cc/root/$b.i" "$f" && xtests="$xtests $b"
    done
fi
# 止めるべき入力
printf 'long double x = 1.0L;\n' > "$cc/root/bad_ld.c"
printf 'long double f(long double a) { return a; }\n' > "$cc/root/bad_ldarg.c"
printf 'int f(double a) { return a %% 2; }\n' > "$cc/root/bad_mod.c"
printf 'char *f(double a) { return (char *)a; }\n' > "$cc/root/bad_ptr.c"
printf 'double x = 1.5q;\n' > "$cc/root/bad_suffix.c"
bads="bad_ld bad_ldarg bad_mod bad_ptr bad_suffix"
{
    echo 'nas2 -o start.o start.s'
    echo 'ncc2 -o libc.s libc.c'
    echo 'nas2 -o libc.o libc.s'
    echo 'npp1 -E -undef -nostdinc -x c -o libsf1.i libsf1.c'
    echo 'ncc2 -o libsf1.s libsf1.i'
    echo 'echo "rc libsf1 $?"'
    echo 'nas2 -o libsf1.o libsf1.s'
    echo 'nas2 -o abi_asm.o abi_asm.s'
    echo 'nas2 -o far.o far.s'
    for b in $ctests; do
        extra=""
        [ "$b" = abi ] && extra=" abi_asm.o"
        echo "ncc2 -o $b.s $b.c"
        echo "echo \"rc $b.ncc \$?\""
        echo "nas2 -o $b.o $b.s"
        echo "nld2 -o $b.elf start.o libc.o libsf1.o $b.o$extra"
        echo "echo \"rc $b.link \$?\""
    done
    for b in $xtests; do
        echo "ncc2 -x c++ -o $b.s $b.i"
        echo "echo \"rc $b.ncc \$?\""
    done
    for b in $bads; do
        echo "ncc2 -o $b.s $b.c"
        echo "echo \"rc $b \$?\""
    done
} > "$cc/root/go.sh"
OS18_KERNEL=kernel33.bin sh tools/os18.sh run "$cc/root" "$cc/out"
grep -q '^rc libsf1 0$' "$cc/out.console"
report $? "ncc2: 浮動小数点の実行時 libsf1.c を訳す"
for b in $ctests; do
    grep -q "^rc $b.ncc 0\$" "$cc/out.console" && grep -q "^rc $b.link 0\$" "$cc/out.console"
    report $? "compile: $b.c を訳して組む"
done

section "ncc2: 素の実行環境で走り，ホストの gcc と同じ出力を出す"

for b in $ctests; do
    want=tests/stage020/c/$b.expect
    [ -f "$want" ] || want=tests/stage018/c/$b.expect
    rc=0
    sh tools/env.sh qemu "$cc/out/$b.elf" < /dev/null > "$out/c-$b.out" 2>&1 || rc=$?
    echo "rc $rc" >> "$out/c-$b.out"
    diff -u "$want" "$out/c-$b.out" > "$out/c-$b.diff"
    r=$?
    [ $r -eq 0 ] || head -20 "$out/c-$b.diff"
    report $r "run: $b"
done

section "ncc2: 扱わない形を止める"

for b in $bads; do
    grep -q "^rc $b [1-9]" "$cc/out.console"
    report $? "bad: $b.c を誤りとして止める"
done

section "ncc2: ホストの cc で組んだものと同じ .s を出す"

if [ -n "$hostcc" ]; then
    sh tools/ncc20.sh host > "$out/host.log" 2>&1
    report $? "host: ホストの cc で -Werror のまま組める"
    for b in libc libsf1 $ctests; do
        src="$cc/root/$b.c"
        [ "$b" = libsf1 ] && src="$cc/out/libsf1.i"
        tmp/ncc2/host/ncc2 -o "$out/host-$b.s" "$src" 2> /dev/null \
            && cmp -s "$out/host-$b.s" "$cc/out/$b.s"
        report $? "same: $b.s"
    done
    for b in $xtests; do
        grep -q "^rc $b.ncc 0\$" "$cc/out.console" \
            && tmp/ncc2/host/ncc2 -x c++ -o "$out/host-$b.s" "$cc/root/$b.i" 2> /dev/null \
            && cmp -s "$out/host-$b.s" "$cc/out/$b.s"
        report $? "same: $b.s (C++)"
    done
    tmp/ncc2/host/ncc2 -o "$out/host-ncc2.s" tmp/build/ncc2.i 2> /dev/null \
        && cmp -s "$out/host-ncc2.s" tmp/build/ncc2.s
    report $? "same: ncc2.s (種が訳した ncc2 自身)"
else
    echo "skip ホストの cc が無い (HOSTCC)。**この節は検査していない**"
fi

section "nas2: 届かない条件分岐を，逆の条件と j の組にする"

sh verify/nas2far.sh "$cc/out/far.o" > "$out/far.txt" 2>&1
diff -u tests/stage020/nas2/far.expect "$out/far.txt" | head -10
cmp -s tests/stage020/nas2/far.expect "$out/far.txt"
report $? "far: 分岐の形と行き先が期待と一致する"

section "libc30 の整数の補助関数 (gccrt.c)"

if [ -n "$hostcc" ]; then
    "${HOSTCC:-gcc}" -O1 -w -fno-builtin -o "$out/gccrt" tests/stage020/gccrt.c && "$out/gccrt"
    report $? "gccrt: シフト・乗算・比較・桁を数える関数がホストの演算と一致する"
else
    echo "skip ホストの cc が無い (HOSTCC)。**この節は検査していない**"
fi

section "libc30: stone の OS の上で組み，その上で走らせる"

lc="$out/lc"
mkdir -p "$lc/root/s/libc30"
cp tmp/build/npp1 tmp/build/ncc2 tmp/build/nas2 tmp/build/nld2 tmp/build/nar1 "$lc/root/"
cp -r stage020/libc30/include stage020/libc30/src stage020/libc30/posix "$lc/root/s/libc30/"
cp stage020/libsf1.c stage020/sf1.h stage020/sfdec1.h stage020/app30.lds stage020/predef-ncc2.h "$lc/root/s/"
mkdir -p "$lc/root/s/cxxrt1"
cp stage020/cxxrt1/rt.c "$lc/root/s/cxxrt1/"
find "$lc/root/s" -name '*.license' -exec rm -f {} +
objs=""
ltests=""
{
    echo 'mkdir o'
    for f in $(cd "$lc/root" && ls s/libsf1.c s/cxxrt1/rt.c s/libc30/src/*.c s/libc30/posix/*.c \
        s/libc30/src/*.s s/libc30/posix/*.s | grep -v src/morecore); do
        o=$(echo "${f#s/}" | tr / _)
        case $f in
        *.s) o=o/${o%.s}_s.o; echo "nas2 -o $o $f" ;;
        *)  o=o/${o%.c}.o
            echo "npp1 -E -undef -nostdinc -x c -include /s/predef-ncc2.h -I/s -I/s/libc30/include -o ${o%.o}.i $f"
            echo "ncc2 -o ${o%.o}.s ${o%.o}.i"
            echo "nas2 -o $o ${o%.o}.s" ;;
        esac
        echo "echo \"rc $o \$?\""
        objs="$objs $o"
    done
    echo "nar1 rcs o/libc30.a$objs"
    echo 'echo "rc o/libc30.a $?"'
    for f in tests/stage020/libc/*.c; do
        b=$(basename "$f" .c)
        ltests="$ltests $b"
        cp "$f" "$lc/root/s/$b.c"
        echo "npp1 -E -undef -nostdinc -x c -include /s/predef-ncc2.h -I/s/libc30/include -o o/$b.i s/$b.c"
        echo "ncc2 -o o/$b.s o/$b.i"
        echo "nas2 -o o/$b.o o/$b.s"
        echo "nld2 -T s/app30.lds -o o/$b.elf o/libc30_posix_crt0_s.o o/$b.o o/libc30.a"
        echo "echo \"rc $b.elf \$?\""
        echo "mkdir r_$b"
        echo "cd r_$b"
        echo "../o/$b.elf arg > ../$b.out"
        echo "cd .."
    done
} > "$lc/root/go.sh"
OS18_KERNEL=kernel33.bin sh tools/os18.sh run "$lc/root" "$lc/out"
grep -q '^rc o/' "$lc/out.console" && ! grep '^rc o/' "$lc/out.console" | grep -qv ' 0$'
report $? "libc30: 部品をすべて訳し，書庫にする"
for b in $ltests; do
    grep -q "^rc $b.elf 0\$" "$lc/out.console"
    report $? "link: $b.elf を結合する"
    if [ -n "$hostcc" ]; then
        mkdir -p "$out/h_$b"
        "${HOSTCC:-gcc}" -w -funsigned-char -o "$out/h_$b.elf" "tests/stage020/libc/$b.c" -lm
        (cd "$out/h_$b" && "$repo_root/$out/h_$b.elf" arg > "$repo_root/$out/h_$b.out")
        diff -u "$out/h_$b.out" "$lc/out/$b.out" > "$out/l-$b.diff" \
            && diff -r "$out/h_$b" "$lc/out/r_$b" >> "$out/l-$b.diff"
        r=$?
        [ $r -eq 0 ] || head -20 "$out/l-$b.diff"
        report $r "run: $b の出力と作ったファイルがホストの libc と一致する"
    fi
done

section "cxxrt1: C++ の header"

# C++ の処理系が無い段なので，ホストの g++ に読ませ，libstdc++ と比べる
if command -v "${HOSTCXX:-g++}" > /dev/null 2>&1; then
    cxxf="-std=gnu++98 -Wall -Wextra -O1"
    # shellcheck disable=SC2086
    "${HOSTCXX:-g++}" $cxxf -o "$out/std.ref" tests/stage020/cxx/std.cc \
        && "${HOSTCXX:-g++}" $cxxf -fno-exceptions -fno-rtti -nostdinc++ \
            -isystem stage020/cxxrt1/include -o "$out/std.our" tests/stage020/cxx/std.cc \
        && "$out/std.ref" > "$out/std.ref.out" && "$out/std.our" > "$out/std.our.out" \
        && diff -u "$out/std.ref.out" "$out/std.our.out"
    report $? "cxxrt1: algorithm・list・map・set・string・utility・vector が libstdc++ と同じ結果を出す"
else
    echo "skip ホストの g++ が無い (HOSTCXX)。**この節は検査していない**"
fi

section "ncc2: C++ (docs/stage020-cxx.md 6 章)"

# 試験の C++ と期待は，ホストの g++ があれば組んで比べる。ncc2 は stone の
# ものとホスト版が同じ .s を出すことを上で見ているので，ホスト版を使う
if [ -n "$hostcc" ] && command -v "${HOSTCXX:-g++}" > /dev/null 2>&1; then
    sh tools/ncc20.sh cxx > "$out/cxx.log" 2>&1
    r=$?
    sed 's/^/   /' "$out/cxx.log"
    report $r "cxx: 素の実行環境で走らせた出力がホストの g++ と一致する"
    sh tools/ncc20.sh lib "$out/clib" > "$out/cxxos.log" 2>&1 \
        && sh tools/ncc20.sh os "$out/clib" tests/stage020/libc/*.cc >> "$out/cxxos.log" 2>&1
    r=$?
    sed 's/^/   /' "$out/cxxos.log"
    report $r "cxx: stone の OS で走らせた出力がホストの g++ と一致する (クラス・new・大域の構築と解体・テンプレート)"
    sh tools/ncc20.sh comdat "$out/clib" > "$out/comdat.log" 2>&1
    r=$?
    sed 's/^/   /' "$out/comdat.log"
    report $r "comdat: 2 つの単位に重なる関数・表・変数が，結合の後に 1 つずつ残る"
    if "${HOSTCXX:-g++}" -m32 -S -o /dev/null -x c++ /dev/null 2> /dev/null; then
        sh tools/ncc20.sh names > "$out/names.log" 2>&1
        r=$?
        sed 's/^/   /' "$out/names.log"
        report $r "names: 関数の記号の名前が g++ -m32 と一致する"
    else
        echo "skip ホストの g++ が -m32 を受けない。**名前の符号化は検査していない**"
    fi
else
    echo "skip ホストの g++ が無い (HOSTCXX)。**この節は検査していない**"
fi

section "sh7 と sed5: autoconf の configure が使う形"

if [ -n "$hostcc" ] && command -v "${DASH:-dash}" > /dev/null 2>&1; then
    sh tools/sh7.sh host > "$out/sh7.log" 2>&1
    report $? "host: sh7 と sed5 がホストの cc の警告なしで組める"
    sh tools/sh7.sh want "$out/sh7" > /dev/null 2>&1
    sh tools/sh7.sh check-host "$out/sh7" > "$out/sh7h.log" 2>&1
    r=$?
    grep -v '^ok' "$out/sh7h.log" | head -10
    report $r "check: ホスト版の sh7 と sed5 が dash と GNU の道具と同じ出力を出す"
    sh tools/sh7.sh stone "$out/sh7" tmp/build/sh7 tmp/build/sed5 tmp/build/awk2 > "$out/sh7s.log" 2>&1
    r=$?
    grep -v '^ok' "$out/sh7s.log" | head -10
    report $r "stone: stone で組んだ sh7 と sed5 が stone の OS の上で同じ出力を出す"
    if [ -f docs/external/gcc7/libiberty/configure ]; then
        parts="libiberty libcpp libdecnumber libbacktrace zlib"
        # GMP などの書庫が要る部品
        [ -d tmp/g7/pre ] && [ -d docs/external/gmp ] && parts="$parts gmp mpfr mpc gcc top"
        # shellcheck disable=SC2086
        sh tools/sh7.sh configure "$out/sh7" $parts > "$out/sh7c.log" 2>&1
        r=$?
        sed 's/^/   /' "$out/sh7c.log"
        report $r "configure: GCC の部品 ($parts) の configure が dash と同じ見出しを作る"
    else
        echo "skip GCC のソースが無い (sh tools/fetch.sh gcc7)。**configure は検査していない**"
    fi
else
    echo "skip ホストの cc か dash が無い。**この節は検査していない**"
fi

section "mk22: GCC の Makefile を読む make"

if [ -n "$hostcc" ]; then
    # nar2 の q は同じ名前のメンバも末尾に足し，u の付いた r は差し替える
    rm -rf "$out/nar2"
    mkdir -p "$out/nar2/d"
    (
        cd "$out/nar2" || exit 1
        "${HOSTCC:-gcc}" -std=c89 -pedantic -Wno-long-long -Wall -Wextra -Werror -o nar2 "$repo_root/stage020/nar2.c" || exit 1
        echo a > a; echo b > b; echo A > d/a
        ./nar2 cq q.a a b && ./nar2 cq q.a d/a b && ./nar2 t q.a | tr '\n' ' '
        ./nar2 cru r.a a b && ./nar2 cru r.a d/a && ./nar2 t r.a | tr '\n' ' '
        grep -c '^A$' r.a
        grep -c '^a$' r.a
    ) > "$out/nar2/log" 2>&1
    [ "$(tr '\n' ' ' < "$out/nar2/log")" = 'a b a b a b 1 0 ' ]
    report $? "host: nar2 が C89 で警告なしに組め，ar の cq と cru の振舞いをする"
    sh tools/mk22.sh check-host "$out/mk22" > "$out/mk22h.log" 2>&1
    report $? "host: mk22 が C89 で警告なしに組め，mk21 の試験と，接尾辞規則・vpath・中間のファイルの試験が GNU make と同じ出力を出す"
    sh tools/mk22.sh stone "$out/mk22s" tmp/build/mk22 tmp/build/sh7 > "$out/mk22s.log" 2>&1
    r=$?
    [ $r -eq 0 ] || tail -25 "$out/mk22s.log"
    report $r "stone: stone で組んだ mk22 と sh7 が stone の OS の上で同じ出力を出す"
    if [ -f "$out/sh7/conf/mpc/dash/Makefile" ]; then
        sh tools/mk22.sh parts "$out/sh7/conf" > "$out/mk22p.log" 2>&1
        r=$?
        sed 's/^/   /' "$out/mk22p.log"
        report $r "parts: GCC の部品と GMP・MPFR・MPC の Makefile を -n で読み，GNU make と同じ命令を出す"
    else
        echo "skip 設定した部品が無い (上の configure の節)。**部品の Makefile は検査していない**"
    fi
    if [ -f tmp/g7/obj/gcc/Makefile ]; then
        rm -rf "$out/mk22g"
        sh tools/mk22.sh gcc "$out/mk22g" > "$out/mk22g.log" 2>&1
        r=$?
        report $r "$(tail -1 "$out/mk22g.log")"
        rm -rf "$out/mk22g"
    else
        echo "skip GCC 7.5.0 の基準が無い (sh tools/gcc7.sh build)。**gcc/ の Makefile は検査していない**"
    fi
else
    echo "skip ホストの cc が無い。**この節は検査していない**"
fi

section "GCC 7.5.0 の libiberty と生成器 (docs/stage020-cxx.md 6 章)"

if [ -n "$hostcc" ] && [ -s tmp/g7/units.txt ]; then
    sh tools/gen20.sh config > "$out/gen.log" 2>&1
    report $? "config: GMP・libiberty・libcpp・gcc/ を stone の libc で configure する"
    sh tools/gen20.sh objs c > "$out/objs-c.txt" 2>&1
    report $? "objs: 生成器が使う C の単位 $(grep -c . "$out/objs-c.txt") 個を ncc2 で訳す"
    sh tools/gen20.sh iberty > "$out/iberty.log" 2>&1
    r=$?
    [ $r -eq 0 ] || head -20 "$out/iberty.log"
    report $r "run: 組んだ libiberty が stone の OS の上でホストと同じ結果を出す"
    sh tools/gen20.sh objs cxx > "$out/objs-cxx.txt" 2>&1
    report $? "objs: 生成器が使う C++ の単位 $(grep -c . "$out/objs-cxx.txt") 個を ncc2 で訳す"
    sh tools/gen20.sh run all > "$out/gens.log" 2>&1
    r=$?
    sed 's/^/   /' "$out/gens.log"
    report $r "gen: 生成器 $(grep -c '^PASS' "$out/gens.log") / 28 個を stone の OS で走らせた出力が，ホストの g++ で組んだものと一致する"
    sh tools/gen20.sh objs cc1 > "$out/objs-cc1.txt" 2>&1
    r=$?
    awk -F'\t' '$2 != "ok"' "$out/objs-cc1.txt" | head -10
    report $r "objs: cc1 の C++ の単位 $(grep -c '	ok	' "$out/objs-cc1.txt") / $(grep -c . "$out/objs-cc1.txt") 個を ncc2 で訳す"
    sh tools/gen20.sh objs cc1c > "$out/objs-cc1c.txt" 2>&1
    report $? "objs: cc1 に結合する C の単位 $(grep -c . "$out/objs-cc1c.txt") 個を ncc2 で訳す"
    sh tools/gen20.sh link-cc1 > "$out/cc1.log" 2>&1
    report $? "link: $(tail -1 "$out/cc1.log")"
    # 選択肢ごとに作業の directory が別なので並べて走らせる
    printf '%s\n' -O0 -O2 -Os | xargs -P 3 -I '{}' sh -c \
        'sh tools/gen20.sh cc1 "$1" > "$2/cc1$1.log" 2>&1 && : > "$2/cc1$1.ok"' sh '{}' "$out"
    for o in -O0 -O2 -Os; do
        sed 's/^/   /' "$out/cc1$o.log"
        [ -e "$out/cc1$o.ok" ]
        report $? "cc1: stone の OS で走らせた cc1 $o の出力が，ホストの g++ で組んだものと一致する"
    done
    sh tools/gen20.sh objs cc1plus > "$out/objs-cc1plus.txt" 2>&1
    report $? "objs: cc1plus だけが使う C++ の単位 $(grep -c . "$out/objs-cc1plus.txt") 個を ncc2 で訳す"
    sh tools/gen20.sh link-cc1plus > "$out/cc1plus.log" 2>&1
    report $? "link: $(tail -1 "$out/cc1plus.log")"
    printf '%s\n' -O0 -O2 | xargs -P 2 -I '{}' sh -c \
        'sh tools/gen20.sh cc1plus "$1" > "$2/cc1plus$1.log" 2>&1 && : > "$2/cc1plus$1.ok"' sh '{}' "$out"
    for o in -O0 -O2; do
        sed 's/^/   /' "$out/cc1plus$o.log"
        [ -e "$out/cc1plus$o.ok" ]
        report $? "cc1plus: stone の OS で走らせた cc1plus $o の出力が，ホストの g++ で組んだものと一致する"
    done
    printf '%s\n' -O0 -O2 -O3 -Os | xargs -P 2 -I '{}' sh -c \
        'sh tools/gen20.sh gcc-run "$1" > "$2/run$1.log" 2>&1 && : > "$2/run$1.ok"' sh '{}' "$out"
    for o in -O0 -O2 -O3 -Os; do
        sed 's/^/   /' "$out/run$o.log"
        [ -e "$out/run$o.ok" ]
        report $? "gcc: cc1 $o の出力を nas2 と nld2 で組み，stone の OS で走らせると，試験と ncc2 が正しく動く"
    done
    if [ "${STONE_GEN20_SELF:-}" = 1 ]; then
        sh tools/gen20.sh self > "$out/self.log" 2>&1
        r=$?
        grep '^FAIL' "$out/self.log" | head -10
        report $r "$(tail -1 "$out/self.log") (stone の OS の上の ncc2 と nas2 で訳した .o)"
        sh tools/gen20.sh self-link > "$out/self-link.log" 2>&1
        report $? "self-link: stone の OS の上で結合した cc1 が，host 版の道具のものと一致する"
        sh tools/gen20.sh boot > "$out/boot.log" 2>&1
        r=$?
        tail -2 "$out/boot.log" | sed 's/^/   /'
        report $r "boot: cc1 と cc1plus を GCC 7.5.0 自身で訳し，nas2 と nld2 で組む"
        for p in cc1 cc1plus; do
            sh tools/gen20.sh $p.gcc -O2 > "$out/$p.gcc.log" 2>&1
            r=$?
            sed 's/^/   /' "$out/$p.gcc.log"
            report $r "boot: GCC で訳した $p を stone の OS で走らせた出力が，ホストの g++ で組んだものと一致する"
        done
        for u in vec cfg recog; do cp "tmp/gen20/obj/gcc_$u.i" "$out/$u.ii"; done
        sh tools/gen20.sh cc1plus.gcc "-O2 -march=rv32ima -w -fno-exceptions -fno-rtti -fpermissive" \
            "$out/vec.ii" "$out/cfg.ii" "$out/recog.ii" > "$out/units.gcc.log" 2>&1
        report $? "boot: GCC の単位 vec・cfg・recog の .s も一致する"
        for k in drv drvc; do
            sh tools/gen20.sh objs $k > "$out/objs-$k.txt" 2>&1
            report $? "objs: ドライバの単位 ($k) $(grep -c . "$out/objs-$k.txt") 個を ncc2 で訳す"
        done
        sh tools/gen20.sh link-driver > "$out/link-driver.log" 2>&1
        report $? "link: xgcc・xg++・collect2 を結合する"
        sh tools/gen20.sh driver > "$out/driver.log" 2>&1
        r=$?
        sed 's/^/   /' "$out/driver.log"
        report $r "driver: xgcc と xg++ が stone の OS の上で，ソースから動く実行形式を作る"
        sh tools/gen20.sh libgcc > "$out/libgcc.log" 2>&1
        report $? "$(tail -1 "$out/libgcc.log")"
        for k in installed libgcc-self autoconf gcc-conf; do
            sh tools/gen20.sh $k > "$out/$k.log" 2>&1
            r=$?
            grep '^FAIL' "$out/$k.log" | head -10
            report $r "$(tail -1 "$out/$k.log")"
        done
        sh tools/gen20.sh parts-self libcpp libdecnumber libbacktrace zlib gmp mpfr mpc > "$out/parts.log" 2>&1
        r=$?
        sed 's/^/   /' "$out/parts.log"
        report $r "parts: 据え付けた gcc と stone のシェル・make で，libcpp などの 4 部品と GMP・MPFR・MPC を組む"
        sh tools/gen20.sh gcc-gen > "$out/gcc-gen.log" 2>&1
        r=$?
        grep '^FAIL' "$out/gcc-gen.log" | head -10
        report $r "$(tail -1 "$out/gcc-gen.log")"
        sh tools/gen20.sh stage3 > "$out/stage3.log" 2>&1
        r=$?
        grep '^FAIL' "$out/stage3.log" | head -10
        report $r "$(tail -1 "$out/stage3.log") (stone の OS の上の GCC が自分自身を訳した .o)"
        sh tools/gen20.sh src > "$out/src.log" 2>&1
        r=$?
        report $r "$(tail -1 "$out/src.log") (stone の OS の上の cc1plus が，GCC のソースを前処理から訳した)"
    else
        echo "skip cc1 を stone の OS の上で組む節と GCC の自己訳 (数時間かかる。STONE_GEN20_SELF=1 で走る)"
    fi
else
    echo "skip GCC 7.5.0 の基準が無い (sh tools/fetch.sh gcc7，gmp，mpfr，mpc，sh tools/gcc7.sh build，sh tools/gcc7.sh units)。**この節は検査していない**"
fi

section "ncc2: C の出力を ncc1 から変えていない (Linux 5.4 の C の単位)"

if [ -n "$hostcc" ] && [ -d tmp/linux19/kblog-stone/out ]; then
    find tmp/linux19/kblog-stone/out -name '*.i' \
        | xargs -P "$(nproc)" -n 8 sh tools/ncc20.sh same > "$out/same.log" 2>&1
    # ncc1 が誤訳する単位。if (0) の中のラベルの本体を，上から来た実行が飛び越さない
    # (tests/stage020/c/dead.c)。ncc2 で直したので，この 3 単位だけは違う
    cat > "$out/known.txt" <<'EOF'
kernel_sched_rt.o.i
kernel_smpboot.o.i
mm_page_alloc.o.i
EOF
    sed -n 's|^DIFF *[^ ]*/\([^ /]*\) .*|\1|p' "$out/same.log" | sort > "$out/diff.txt"
    diff "$out/known.txt" "$out/diff.txt" | head -5
    n=$(grep -c '^same' "$out/same.log")
    echo "   同じ $n 単位"
    [ "$n" -gt 0 ] && cmp -s "$out/known.txt" "$out/diff.txt"
    report $? "same: .s が ncc1 とバイト単位で一致する (ncc1 の誤訳を直した 3 単位を除く)"
else
    echo "skip Linux の C の単位が無い (sh tools/fetch.sh linux54，sh tools/kbuildlog.sh run，sh tools/linux19.sh pre)。**この節は検査していない**"
fi

summary
