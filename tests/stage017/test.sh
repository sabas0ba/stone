#!/bin/bash
# Stage 17 の検査。設計は docs/stage017-cc.md。
#
# 第 1 部は**コンパイラをコマンドとして持つ**ことである。 stone の OS の
# 上で `cc -o out in.c` と書けば動くものを作った。見るのは
#
#   1. 駆動役が pp16 -> cc15p -> ld16 を通して実行形式を出すこと
#   2. 出た実行形式が stone の OS の上で正しく走ること
#   3. tcc の configure がコンパイラとしてそれを見つけ，検出に成功すること
#
# 3 は素材 (docs/external/tcc) が要るので，無ければ飛ばす。
# **飛ばした回に「通った」と読めてはいけない**ので，飛ばしたことを
# はっきり出す (Stage 16 の configure の節と同じ扱い)。
set -u

repo_root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$repo_root"
. tests/lib.sh
out=tmp/s17t
rm -rf "$out"
mkdir -p "$out"

# stone の OS の根を組む。**/lib に置くのは 1 揃いだけである。**
# 駆動役は /lib の .o を全部並べるので，同じものの別実装 (src/morecore と
# posix/morecore) が両方あると ld が多重定義で落ちる。並びは
# tools/build/stage017.sh の cc17_run と同じでなければならない
mkroot() {
    _r=$1
    rm -rf "$_r"
    mkdir -p "$_r/bin" "$_r/include/sys" "$_r/lib"
    cp tmp/build/pp16cmd "$_r/bin/pp16"
    cp tmp/build/cc15pcmd "$_r/bin/cc15p"
    cp tmp/build/ld16cmd "$_r/bin/ld16"
    cp stage016/libc18/include/*.h "$_r/include/"
    cp stage016/libc18/include/sys/*.h "$_r/include/sys/"
    for _o in l18_src_string l18_src_stdlib l18_src_misc15 l18_posix_sys \
              l18_posix_morecore l18_posix_stdio l18_posix_assert \
              l18_posix_dir rt64 rtfp; do
        cp "tmp/build/$_o.o" "$_r/lib/"
    done
    cp tmp/build/cc17 "$_r/cc"
    cp tmp/build/cc18 "$_r/cc18"
    cp tmp/build/ar17 "$_r/ar"
    cp tmp/build/mk17 "$_r/mk"
    cp tmp/build/sh2.bin "$_r/bin/sh2"
    cp tmp/build/sh2.bin "$_r/sh2"
}

# 根をイメージにして kernel23 で走らせる。出力は $2 へ。
# イメージの大きさは $3 (既定 16 MB) / 項目数は $4 (既定 256)
runroot() {
    sh tools/sfs2.sh pack "$1" "$out/img" "${3:-16777216}" "${4:-256}" \
            > /dev/null \
        && rm -f "$out/ram" \
        && dd if=/dev/null of="$out/ram" bs=1 seek=536870912 2> /dev/null \
        && dd if="$out/img" of="$out/ram" bs=64K oflag=seek_bytes \
            seek=67108864 conv=notrunc 2> /dev/null \
        && STONE_QEMU_RAMFILE="$out/ram" STONE_QEMU_RAM=512M \
            sh tools/env.sh qemu tmp/build/kernel23.bin < /dev/null \
            > "$2" 2>&1
}

# 走ったあとのイメージを $out/ram から切り出して $2 へ展開する。
# **走らせる前に詰めた $out/img は走ったあとの姿ではない。**
# カーネルが書き換えるのは記憶の 67108864 から先である
unpackback() {
    dd if="$out/ram" of="$out/img.after" bs=64K \
        iflag=skip_bytes,count_bytes skip=67108864 count="$1" 2> /dev/null \
        && sh tools/sfs2.sh unpack "$out/img.after" "$2" > /dev/null 2>&1
}

section "cc: 駆動役が我々の OS の上で C を翻訳する (docs/stage017-cc.md)"

# フラットなイメージを OS の実行形式へ組み直したものが ELF であること。
# **ここを取り違えると spawn が ENOEXEC で落ちる**
ok=0
for f in pp16cmd cc15pcmd ld16cmd cc17 cc18 ar17 mk17; do
    [ "$(od -An -c -N 4 "tmp/build/$f" | tr -d ' ')" = '177ELF' ] || ok=1
done
[ "$ok" -eq 0 ]
report $? "build: pp16cmd / cc15pcmd / ld16cmd / cc17 / cc18 / ar17 / mk17 が ELF である"

r=$out/root
mkroot "$r"
cp tests/stage017/user/hello.c "$r/hello.c"
cp tests/stage017/user/selfhost.c "$r/selfhost.c"
cat > "$r/go.sh" <<'EOF'
cc -o hello hello.c
echo "hello-build $?"
hello
echo "hello-run $?"
cc -o selfhost selfhost.c
echo "selfhost-build $?"
selfhost
echo "selfhost-run $?"
EOF
printf 'sh2 go.sh\n' > "$r/boot"
runroot "$r" "$out/basic.out"
rc=$?
[ "$rc" -eq 0 ] && diff -u tests/stage017/expected/basic.txt "$out/basic.out" \
    > "$out/basic.diff"
report $? "run: cc が hello と selfhost を組み，どちらも正しく走る"
[ -s "$out/basic.diff" ] && sed -n '4,$p' "$out/basic.diff"

# 期待値の側も本物と突き合わせる。**selfhost.c はホストの cc でも同じ
# 答えを出すはずである** —— 出さないなら，我々の処理系か期待値の
# どちらかが間違っている
if command -v gcc > /dev/null 2>&1; then
    gcc -w -o "$out/selfhost.host" tests/stage017/user/selfhost.c 2> /dev/null \
        && "$out/selfhost.host" > "$out/selfhost.host.out"
    r2=$?
    sed -n '/^selfhost-build 0$/,/^selfhost-run 0$/p' \
        tests/stage017/expected/basic.txt \
        | sed '1d;$d' > "$out/selfhost.want"
    [ "$r2" -eq 0 ] && diff -q "$out/selfhost.want" "$out/selfhost.host.out" \
        > /dev/null
    report $? "ref: selfhost.c の期待値がホストの cc の出力と一致する"
else
    echo "   skip: ホストに gcc が無い (期待値の裏取りができない)"
fi

section "configure が我々のコンパイラを見つける (docs/stage017-cc.md 4 章)"

tccdir=docs/external/tcc
if [ ! -d "$tccdir" ]; then
    echo "   skip: $tccdir が無い (sh tools/fetch.sh tcc で取得できる)"
    echo "   **第 1 部の完了条件はこの節である。CI では走らない**"
else
    r=$out/croot
    mkroot "$r"
    cp "$tccdir/configure" "$tccdir/VERSION" "$tccdir/conftest.c" "$r/"
    cat > "$r/go.sh" <<'EOF'
cc -o conftest conftest.c
echo "conftest-build $?"
conftest compiler
conftest version
conftest minor
conftest bigendian
sh2 configure --cc=cc --cpu=x86_64
echo "configure-rc $?"
grep CC= config.mak
grep CC_NAME config.mak
EOF
    printf 'sh2 go.sh\n' > "$r/boot"
    runroot "$r" "$out/cfg.out"
    rc=$?
    [ "$rc" -eq 0 ] && diff -u tests/stage017/expected/cfg.txt "$out/cfg.out" \
        > "$out/cfg.diff"
    report $? "run: configure が cc を検出し，最後まで通る"
    [ -s "$out/cfg.diff" ] && sed -n '4,$p' "$out/cfg.diff"

    # **検出が本当に成功したことを別の角度から見る。** configure は
    # コンパイラを見つけられなかったとき cc_name を空のままにし，
    # config.mak には gcc と書く。unknown と書かれているということは，
    # conftest を実際に組んで走らせ，その答えを読んだということである
    grep -q '^CC_NAME=unknown$' "$out/cfg.out"
    report $? "run: CC_NAME が unknown (conftest を実際に走らせた証拠)"
fi

section "第 2 部: 複数の翻訳単位と書庫 (docs/stage017-cc.md 7 章)"

# **stone の OS が，複数のファイルからなるプログラムを書庫経由でビルドする** (7.6)。
#
#   cc18 -c で 2 つの .c を .o にし
#   ar rcs で書庫にまとめ
#   cc18 が main.c + 書庫 をリンクする
#
# 書庫のメンバ (addx / mulx / lenx / catx) と /lib のメンバ (printf / strcat) の
# **両方が引けること**を見る。-I は /include に無いヘッダを検出させ，
# -D は VERSION を外から与える (定義が無ければ翻訳が落ちるので，
# -D が有効であることが結果に出る)
r=$out/mroot
mkroot "$r"
mkdir -p "$r/inc"
cp tests/stage017/user/multi.c tests/stage017/user/mathx.c \
   tests/stage017/user/strx.c "$r/"
cp tests/stage017/user/inc/*.h "$r/inc/"
cat > "$r/go.sh" <<'EOF'
cc18 -c -I inc mathx.c -o mathx.o
echo "compile-mathx $?"
cc18 -c -I inc strx.c -o strx.o
echo "compile-strx $?"
ar rcs libx.a mathx.o strx.o
echo "ar-rcs $?"
ar t libx.a
cc18 -I inc -DVERSION=7 -o multi multi.c libx.a
echo "link $?"
multi
echo "run $?"
EOF
printf 'sh2 go.sh\n' > "$r/boot"
runroot "$r" "$out/multi.out"
rc=$?
[ "$rc" -eq 0 ] && diff -u tests/stage017/expected/multi.txt "$out/multi.out" \
    > "$out/multi.diff"
report $? "run: cc18 と ar が複数の翻訳単位を書庫経由でビルドする"
[ -s "$out/multi.diff" ] && sed -n '4,$p' "$out/multi.diff"

# **期待値の中の「プログラムの出力」はホストの cc でも同じはずである。**
# 出さないなら，我々の処理系か期待値のどちらかが間違っている
if command -v gcc > /dev/null 2>&1; then
    ( cd "$r" && gcc -w -I inc -DVERSION=7 -o "$OLDPWD/$out/multi.host" \
        multi.c mathx.c strx.c ) 2> /dev/null \
        && "$out/multi.host" > "$out/multi.host.out"
    r2=$?
    sed -n '/^link 0$/,/^run 0$/p' tests/stage017/expected/multi.txt \
        | sed '1d;$d' > "$out/multi.want"
    [ "$r2" -eq 0 ] && diff -q "$out/multi.want" "$out/multi.host.out" > /dev/null
    report $? "ref: multi.c の期待値がホストの cc の出力と一致する"
else
    echo "   skip: ホストに gcc が無い (期待値の裏取りができない)"
fi

# **stone の OS が作った書庫を，本物の ar が読めるか** (7.3)。
# 相互運用を見る。バイト一致は狙わない
unpackback 16777216 "$out/back"
r2=$?
if [ "$r2" -ne 0 ] || [ ! -f "$out/back/libx.a" ]; then
    report 1 "interop: OS が作った書庫を取り出せる"
elif ! command -v ar > /dev/null 2>&1; then
    echo "   skip: host に ar が無い (相互運用を確かめられない)"
else
    ar t "$out/back/libx.a" > "$out/hostar.t" 2>&1
    printf 'mathx.o\nstrx.o\n' > "$out/hostar.want"
    diff -q "$out/hostar.want" "$out/hostar.t" > /dev/null
    report $? "interop: 本物の ar t が我々の書庫の並びを列挙する"

    mkdir -p "$out/xx" && (cd "$out/xx" && rm -f ./*.o && ar x "../back/libx.a")
    cmp -s "$out/xx/mathx.o" "$out/back/mathx.o" \
        && cmp -s "$out/xx/strx.o" "$out/back/strx.o"
    report $? "interop: 本物の ar x が取り出したメンバが元とバイト一致する"

    # **索引を書いていないことを確かめる** (7.4)。書いたことにして
    # いないか，こちらから見にいく
    ! ar t "$out/back/libx.a" 2> /dev/null | grep -q '^/'
    report $? "spec: 符号の索引は書いていない (7.4 のとおり)"
fi


section "第 2 部: libc 自身を書庫にする (docs/stage017-cc.md 7.6)"

# **7.6 の完了条件そのものである。** stone の OS が
#
#   1. libc の第 18 世代の 8 本を自分のコンパイラで .o にし
#   2. 自分の ar で 1 つの書庫にまとめ
#   3. その書庫だけを頼りにプログラムをリンクして走らせる
#
# /lib に置くのは走り時の下働き (rt64 / rtfp) だけにする。libc の .o を
# 置いたままだと，書庫のメンバと /lib のメンバが同じ符号を二重に定義して ld が
# 落ちる。**書庫から本当に引けていることを見るための配置である**
r=$out/lroot
rm -rf "$r"
mkdir -p "$r/bin" "$r/include/sys" "$r/lib" "$r/src" "$r/posix"
cp tmp/build/pp16cmd "$r/bin/pp16"
cp tmp/build/cc15pcmd "$r/bin/cc15p"
cp tmp/build/ld16cmd "$r/bin/ld16"
cp stage016/libc18/include/*.h "$r/include/"
cp stage016/libc18/include/sys/*.h "$r/include/sys/"
cp tmp/build/rt64.o tmp/build/rtfp.o "$r/lib/"
cp stage016/libc18/src/*.c "$r/src/"
cp stage016/libc18/posix/*.c "$r/posix/"
cp tmp/build/cc18 "$r/cc18"
cp tmp/build/ar17 "$r/ar"
cp tmp/build/sh2.bin "$r/sh2"
cp tests/stage017/user/uselibc.c "$r/uselibc.c"
cat > "$r/go.sh" <<'EOF'
for f in src/string src/stdlib src/misc15 posix/sys posix/morecore posix/stdio posix/assert posix/dir
do
  cc18 -c $f.c -o $f.o
  echo "cc $f $?"
done
ar rcs libc.a src/string.o src/stdlib.o src/misc15.o posix/sys.o posix/morecore.o posix/stdio.o posix/assert.o posix/dir.o
echo "ar $?"
ar t libc.a
cc18 -o uselibc uselibc.c libc.a
echo "link $?"
uselibc
echo "run $?"
EOF
printf 'sh2 go.sh\n' > "$r/boot"
runroot "$r" "$out/libc.out" 33554432 512
rc=$?
[ "$rc" -eq 0 ] && diff -u tests/stage017/expected/libc.txt "$out/libc.out" \
    > "$out/libc.diff"
report $? "run: libc の 8 本が書庫になり，それだけでリンクが通る"
[ -s "$out/libc.diff" ] && sed -n '4,$p' "$out/libc.diff"

# **メンバが 8 つ揃っていること**を書庫の側からも見る。kernel22 は 9 語目
# から先を黙って捨てていたので，ここはメンバ 5 個で通ってしまっていた (8.2)
if unpackback 33554432 "$out/lback" && [ -f "$out/lback/libc.a" ] \
        && command -v ar > /dev/null 2>&1; then
    ar t "$out/lback/libc.a" > "$out/libcar.t" 2>&1
    printf 'string.o\nstdlib.o\nmisc15.o\nsys.o\nmorecore.o\nstdio.o\nassert.o\ndir.o\n' \
        > "$out/libcar.want"
    diff -q "$out/libcar.want" "$out/libcar.t" > /dev/null
    report $? "interop: 本物の ar t が 8 メンバすべてを列挙する"
else
    echo "   skip: 書庫を取り出せない (host に ar が無いか展開に失敗)"
fi

section "引数の上限は黙って超えない (docs/stage017-cc.md 8.2)"

# kernel23 の上限は 64 語である。**溢れたら E2BIG で落ちる**ことを見る。
# 落ちずに成功が返るなら，捨てられた語がどこかで静かに影響している
r=$out/aroot
mkroot "$r"
cat > "$r/args.c" <<'EOF'
#include <stdio.h>
int main(int argc, char **argv) {
  printf("argc %d last %s\n", argc, argv[argc - 1]);
  return 0;
}
EOF
{
    printf 'cc18 -o args args.c\n'
    printf 'echo "build $?"\n'
    # 32 語 (実行名 + 31)。kernel22 なら 8 で切られる
    printf 'args'
    i=1
    while [ "$i" -le 31 ]; do printf ' a%d' "$i"; i=$((i + 1)); done
    printf '\n'
    printf 'echo "many $?"\n'
    # 96 語。64 を超えるので E2BIG で落ちるはず
    printf 'args'
    i=1
    while [ "$i" -le 95 ]; do printf ' b%d' "$i"; i=$((i + 1)); done
    printf '\n'
    printf 'echo "toomany $?"\n'
} > "$r/go.sh"
printf 'sh2 go.sh\n' > "$r/boot"
runroot "$r" "$out/args.out"
rc=$?

[ "$rc" -eq 0 ] && grep -q '^argc 32 last a31$' "$out/args.out"
report $? "run: 32 語の引数が 1 語も欠けずに届く"

# 溢れた側は「成功しない」ことを見る。sh2 が返す番号そのものは
# 問わない (spawn の失敗をどう写すかは別の話) が，**0 であっては
# ならない**。0 なら黙って捨てたということである
[ "$rc" -eq 0 ] && ! grep -q '^toomany 0$' "$out/args.out"
report $? "run: 64 語を超える呼び出しは成功を返さない"
[ "$rc" -eq 0 ] && ! grep -q '^argc 96 ' "$out/args.out"
report $? "run: 溢れた呼び出しはそもそも走っていない"

section "第 3 部の 1: make が libc を組む (docs/stage017-cc.md 9.5)"

# **第 3 部の 1 の完了条件である。** 第 2 部では go.sh に 8 行並べて
# 書いていたものを，型規則と自動変数で書き直した記述 (tests/stage017/mk/
# libc.mk) を mk に入力する。同じことを 1 つの規則で言えることが，
# make を持った意味である。
#
# /lib に置くのは走り時の下働きだけ (第 2 部と同じ配置)。書庫から
# 本当に引けていなければリンクが落ちる
r=$out/kroot
rm -rf "$r"
mkdir -p "$r/bin" "$r/include/sys" "$r/lib" "$r/src" "$r/posix"
cp tmp/build/pp16cmd "$r/bin/pp16"
cp tmp/build/cc15pcmd "$r/bin/cc15p"
cp tmp/build/ld16cmd "$r/bin/ld16"
cp tmp/build/sh2.bin "$r/bin/sh2"
cp stage016/libc18/include/*.h "$r/include/"
cp stage016/libc18/include/sys/*.h "$r/include/sys/"
cp tmp/build/rt64.o tmp/build/rtfp.o "$r/lib/"
cp stage016/libc18/src/*.c "$r/src/"
cp stage016/libc18/posix/*.c "$r/posix/"
cp tmp/build/cc18 "$r/cc18"
cp tmp/build/ar17 "$r/ar"
cp tmp/build/mk17 "$r/mk"
cp tmp/build/sh2.bin "$r/sh2"
cp tests/stage017/user/uselibc.c "$r/uselibc.c"
cp tests/stage017/mk/libc.mk "$r/Makefile"
cat > "$r/go.sh" <<'EOF'
mk
echo "mk $?"
uselibc
echo "run $?"
EOF
printf 'sh2 go.sh\n' > "$r/boot"
runroot "$r" "$out/mk.out" 33554432 512
rc=$?
[ "$rc" -eq 0 ] && diff -u tests/stage017/expected/mk.txt "$out/mk.out" \
    > "$out/mk.diff"
report $? "run: mk が Makefile どおりに libc を組み，繋いだものが走る"
[ -s "$out/mk.diff" ] && sed -n '4,$p' "$out/mk.diff"

# **同じ記述を本物の make に与えたとき，命令の並びが一致すること。**
# 出来上がりだけ見ていると，別の順で別のものを作っても気づけない
if command -v make > /dev/null 2>&1 && command -v gcc > /dev/null 2>&1; then
    d=$out/mkdry
    rm -rf "$d"
    mkdir -p "$d/src" "$d/posix"
    cp tests/stage017/mk/libc.mk "$d/Makefile"
    touch "$d/uselibc.c"
    for f in src/string src/stdlib src/misc15 posix/sys posix/morecore \
             posix/stdio posix/assert posix/dir; do
        touch "$d/$f.c"
    done
    gcc -w -o "$out/mkhost" tests/stage017/host/mkhost.c 2> /dev/null
    r2=$?
    ( cd "$d" && make -n --no-print-directory ) > "$out/mkdry.ref" 2>&1
    [ "$r2" -eq 0 ] && ( cd "$d" && "$OLDPWD/$out/mkhost" -n ) \
        > "$out/mkdry.got" 2>&1
    [ "$r2" -eq 0 ] && diff -q "$out/mkdry.ref" "$out/mkdry.got" > /dev/null
    report $? "ref: 本物の make と命令の並びが一致する (libc.mk)"
    [ -s "$out/mkdry.got" ] && diff -u "$out/mkdry.ref" "$out/mkdry.got" \
        | sed -n '4,$p'
else
    echo "   skip: host に make か gcc が無い (並びの裏取りができない)"
fi

# **関数は黙って空に展開しない** (9.5)。第 3 部の 2 まで落ちること
if [ -x "$out/mkhost" ]; then
    d=$out/mkfn
    rm -rf "$d" && mkdir -p "$d"
    printf 'A = $(subst x,y,axb)\nall:\n\t@echo $(A)\n' > "$d/Makefile"
    ( cd "$d" && "$OLDPWD/$out/mkhost" ) > "$out/mkfn.out" 2>&1
    [ $? -ne 0 ] && grep -q 'functions are not implemented' "$out/mkfn.out"
    report $? "spec: 未実装の関数は空に展開せず落ちる (9.5)"
fi

section "第 4 部の 1: sfs3 が時刻を持つ (docs/stage017-cc.md 11 章)"

# ファイルの mtime を "上位語 下位語" の形で出す。**期待値は手で書かず
# ここで作る** —— 手で書いた値は，ホストと OS の両方が間違っていても
# 気づけないうえ，実際に 1 度書き間違えた
hilo() {
    _v=$(stat -c '%.9Y' "$1")
    _s=${_v%.*}; _f=${_v#*.}
    _f=$(printf '%s' "$_f" | sed 's/^0*//')
    [ -n "$_f" ] || _f=0
    _ns=$((_s * 1000000000 + _f))
    printf '%s %s' $((_ns / 4294967296)) $((_ns % 4294967296))
}

# 根を sfs3 で詰めて kernel24 で走らせる。$1=根 $2=出力 $3=大きさ $4=件数
#
# **記憶は 512M でなければならない。** kernel19 以降はユーザの
# フレームスタックの上端を USP = 0x9700_0000 に置いており，256M
# (0x8000_0000〜0x9000_0000) では届かない。届かないと最初の spawn が
# 積む引数の書込みでストアアクセス例外 (mcause 7) になり，
# **何も出さずに落ちる** (docs/stage016-os.md 8 章)
runroot3() {
    sh tools/sfs3.sh pack "$1" "$out/i3" "${3:-4194304}" "${4:-128}" \
            > /dev/null \
        && rm -f "$out/r3" \
        && dd if=/dev/null of="$out/r3" bs=1 seek=536870912 2> /dev/null \
        && dd if="$out/i3" of="$out/r3" bs=64K oflag=seek_bytes \
            seek=67108864 conv=notrunc 2> /dev/null \
        && STONE_QEMU_RAMFILE="$out/r3" STONE_QEMU_RAM=512M \
            sh tools/env.sh qemu tmp/build/kernel24.bin < /dev/null \
            > "$2" 2>&1
}

# **第 4 部の 1 の完了条件である。**
#
# ホストが既知の mtime を与えたファイルを sfs3 で詰め，kernel24 の上で
# stamp に読ませて，**ホストが与えた値とナノ秒まで一致すること**を見る。
#
# 時刻はわざと「ありえない過去」に置く。**今の時刻をそのまま使うと，
# カーネルが表から読んだのか，カーネルが立て直したのか区別が付かない**
r=$out/troot
rm -rf "$r"
mkdir -p "$r/bin" "$r/d"
cp tmp/build/sh2.bin "$r/bin/sh2"
cp tmp/build/sh2.bin "$r/sh2"
cp tmp/build/stamp "$r/stamp"
printf 'hello\n'   > "$r/a.txt"        # 6 バイト
printf 'worldly\n' > "$r/d/b.txt"      # 8 バイト
: > "$r/zero"                          # 0 バイト
touch -d '@1700000000.123456789' "$r/a.txt"
touch -d '@1600000123.000000001' "$r/d/b.txt"
touch -d '@1500000000.999999999' "$r/zero"
touch -d '@1400000000.500000000' "$r/d"
cat > "$r/go.sh" <<'EOF'
stamp a.txt d/b.txt zero d
echo "stamp $?"
stamp nosuch
echo "missing $?"
EOF
printf 'sh2 go.sh\n' > "$r/boot"

{
    printf 'f 6 %s a.txt\n' "$(hilo "$r/a.txt")"
    printf 'f 8 %s d/b.txt\n' "$(hilo "$r/d/b.txt")"
    printf 'f 0 %s zero\n' "$(hilo "$r/zero")"
    printf 'd 0 %s d\n' "$(hilo "$r/d")"
    printf 'stamp 0\n'
    printf '? nosuch\n'
    printf 'missing 1\n'
} > "$out/stamp.want"

runroot3 "$r" "$out/stamp.out"
rc=$?
[ "$rc" -eq 0 ] && diff -u "$out/stamp.want" "$out/stamp.out" > "$out/stamp.diff"
report $? "run: ホストが詰めた時刻を OS が読み，ナノ秒まで一致する"
[ -s "$out/stamp.diff" ] && sed -n '4,$p' "$out/stamp.diff"

# **OS が書いたファイルには今の時刻が立つこと。** 読めるだけでは
# 足りない —— 立てる側が働いていなければ差分ビルドはできない
r=$out/wroot
rm -rf "$r"
mkdir -p "$r/bin"
cp tmp/build/sh2.bin "$r/bin/sh2"
cp tmp/build/sh2.bin "$r/sh2"
cp tmp/build/stamp "$r/stamp"
printf 'old\n' > "$r/old.txt"
touch -d '@1500000000.000000000' "$r/old.txt"
cat > "$r/go.sh" <<'EOF'
echo made > new.txt
stamp old.txt new.txt
EOF
printf 'sh2 go.sh\n' > "$r/boot"
oldwant="f 4 $(hilo "$r/old.txt") old.txt"
before=$(date +%s)
runroot3 "$r" "$out/wstamp.out"
rc=$?
after=$(date +%s)

[ "$rc" -eq 0 ] && grep -qxF "$oldwant" "$out/wstamp.out"
report $? "run: 触っていないファイルの時刻は変わらない"
[ "$rc" -eq 0 ] && grep -qxF "$oldwant" "$out/wstamp.out" \
    || { echo "   want: $oldwant"; sed -n '1,4p' "$out/wstamp.out"; }

# 新しいほうは**この実行の間の時刻**であること。秒へ直して
# before <= t <= after を見る (前後 2 秒の余裕を取る)
newline=$(grep ' new.txt$' "$out/wstamp.out" 2> /dev/null || true)
if [ -n "$newline" ]; then
    hi=$(echo "$newline" | cut -d' ' -f3); lo=$(echo "$newline" | cut -d' ' -f4)
    sec=$(( (hi * 4294967296 + lo) / 1000000000 ))
    [ "$sec" -ge $((before - 2)) ] && [ "$sec" -le $((after + 2)) ]
    report $? "run: OS が書いたファイルに今の時刻が立つ"
    [ "$sec" -ge $((before - 2)) ] && [ "$sec" -le $((after + 2)) ] \
        || echo "   before=$before sec=$sec after=$after"
else
    report 1 "run: OS が書いたファイルに今の時刻が立つ"
fi

# ホスト側の詰め直し。**中身だけ見ていると 11 章で遭遇した誤りを見落とす**
s3=$out/s3rt
rm -rf "$s3" "$s3.back"
mkdir -p "$s3/sub"
printf 'x\n' > "$s3/f1"; printf 'yy\n' > "$s3/sub/f2"
touch -d '@1234567890.111111111' "$s3/f1"
touch -d '@1111111111.222222222' "$s3/sub/f2"
touch -d '@1000000000.333333333' "$s3/sub"
sh tools/sfs3.sh pack "$s3" "$out/rt.img" 262144 32 > /dev/null 2>&1 \
    && sh tools/sfs3.sh unpack "$out/rt.img" "$s3.back" > /dev/null 2>&1
r2=$?
[ "$r2" -eq 0 ] && diff -r "$s3" "$s3.back" > /dev/null 2>&1
report $? "roundtrip: sfs3 に詰めて展開すると中身が元と一致する"

# **実物の木が全体として収まるか。** GCC を載せる前に，いま手元にある実物
# (tcc のソース。546 ファイル・深さ 6・4.5 MB) で確かめる
# (docs/stage017-gcc.md 6.2)
if [ ! -d docs/external/tcc ]; then
    echo "   skip: docs/external/tcc が無い (sh tools/fetch.sh tcc)"
else
    rm -rf "$out/big" "$out/big.back"
    mkdir -p "$out/big"
    ( cd docs/external/tcc \
      && find . -path ./.git -prune -o -type f -print | tar -cf - -T - ) \
        | tar -xf - -C "$out/big" 2> /dev/null
    sh tools/sfs3.sh pack "$out/big" "$out/big.img" 16777216 1024 > /dev/null 2>&1 \
        && sh tools/sfs3.sh unpack "$out/big.img" "$out/big.back" > /dev/null 2>&1 \
        && diff -r "$out/big" "$out/big.back" > /dev/null 2>&1
    report $? "cap: 実物の木 (tcc のソース 546 ファイル) が sfs3 に載って戻る"
fi

# GCC 4.7.4 の全配布木を，現在の sfs4 と kernel25 の実際の上限に当てる。
# size と maxent は pack の引数だが，ゲストでは SFSA から SFSTOP までを
# 超えられない。sfs4 が表現しない symbolic link その他の entry も同時に
# 数え、0件であることを期待値で固定する。
#
# **木が無くても算術は検査する。** 上限の側 (名前・項目幅・ウィンドウ) は
# tools/sfs4.sh と stage017/kernel25.c から読んでいるので，新しい世代を作った
# ときに式が置き去りになりうる。答の判っている小さな木で先に確かめる
rm -rf "$out/mt"; mkdir -p "$out/mt/d1/d2"
printf '12345' > "$out/mt/a"            # 5 バイト -> 詰めて 8
printf '1234'  > "$out/mt/d1/b"         # 4 バイト -> 詰めて 4
: > "$out/mt/d1/d2/c"                   # 0 バイト
{
    printf 'source=mt\nfiles=3\ndirectories=3\nsymbolic-links=0\n'
    printf 'other-unsupported-entries=0\nhard-linked-files=0\nentries=5\n'
    printf 'file-bytes=9\npadded-file-bytes=12\n'
    printf 'max-name-bytes=2\nmax-path-bytes=7\nmax-depth=3\n'
    printf 'sfs4-name-limit=103\nnames-over-limit=0\n'
    printf 'libstdcxx-header-max-name-bytes=0\nlibstdcxx-headers-over-limit=0\n'
    printf 'sfs4-table-entries=6\n'     # 3 ファイル + 3 ディレクトリ
    printf 'sfs4-table-bytes=800\n'     # 32 + 6 * 128
    printf 'sfs4-minimum-image-bytes=812\n'         # 800 + 12
    printf 'kernel25-sfs-window-bytes=536870912\n'  # 0xc000_0000 - 0xa000_0000
    printf 'sfs4-workspace-table-entries=131072\n'
    printf 'sfs4-workspace-free-entries=131066\n'   # 131072 - 6
    printf 'sfs4-workspace-used-bytes=16777260\n'   # 32 + 131072 * 128 + 12
    printf 'sfs4-workspace-headroom-bytes=520093652\n'  # 536870912 - 16777260
    printf 'fits-entry-types=yes\nfits-name-limit=yes\nfits-kernel25-window=yes\n'
    printf 'fits-kernel25-workspace=yes\n'
} > "$out/mt.want"
STONE_GCC47_SRC="$PWD/$out/mt" sh tools/gcc17.sh measure > "$out/mt.out" 2>&1
diff -u "$out/mt.want" "$out/mt.out" > "$out/mt.diff"
report $? "cap: 容量の式が sfs4 / kernel25 の実際の値を読んでいる"
[ -s "$out/mt.diff" ] && sed -n '4,$p' "$out/mt.diff"

if [ ! -d docs/external/gcc47 ]; then
    echo "   skip: docs/external/gcc47 が無い (sh tools/fetch.sh gcc47)"
else
    sh tools/gcc17.sh measure > "$out/gcc47-tree.out"
    diff -u tests/stage017/expected/gcc47-tree.txt "$out/gcc47-tree.out" \
        > "$out/gcc47-tree.diff"
    report $? "cap: GCC 4.7.4 の木を実測し，sfs4/kernel25 の上限と比較する"
    [ -s "$out/gcc47-tree.diff" ] && sed -n '4,$p' "$out/gcc47-tree.diff"
fi

# **長すぎる名前は黙って切らずに拒む。** 切ると同名衝突が起きて，
# 別のファイルが上書きされる。「無いものは無いと言う」(artifacts.md)
rm -rf "$out/nm"
mkdir -p "$out/nm"
: > "$out/nm/$(printf 'b%.0s' $(seq 1 48))"
sh tools/sfs3.sh pack "$out/nm" "$out/nm.img" 65536 8 > "$out/nm.log" 2>&1
[ $? -ne 0 ] && grep -q 'name too long' "$out/nm.log"
report $? "cap: 47 文字を超える名前は pack が名指しで拒む (黙って切らない)"
ok=0
for f in f1 sub/f2 sub; do
    [ "$(stat -c '%.9Y' "$s3/$f" 2> /dev/null)" \
      = "$(stat -c '%.9Y' "$s3.back/$f" 2> /dev/null)" ] || ok=1
done
[ "$r2" -eq 0 ] && [ "$ok" -eq 0 ]
report $? "roundtrip: 時刻もナノ秒まで一致する (ディレクトリを含む)"

section "第 4 部の 2: mk が差分ビルドする (docs/stage017-cc.md 11.6)"

# **第 4 部の 2 の完了条件である。**
#
# stone の OS の上で mk を 2 度走らせ，2 度目が何も作らないこと。そのあと
# 依存を 1 つだけ触って 3 度目を走らせ，**触ったものに繋がる分だけ**が
# 作り直されること。
#
# 触るのに使うのは sh2 の `>` である (OS の中で時刻を立て直す)。
# ホストで触ってから詰め直すと，**カーネルが時刻を立てているのか
# ホストが立てた時刻を読んでいるだけなのか区別が付かない**
r=$out/iroot
rm -rf "$r"
mkdir -p "$r/bin"
cp tmp/build/sh2.bin "$r/bin/sh2"
cp tmp/build/sh2.bin "$r/sh2"
cp tmp/build/mk18 "$r/mk"
printf 'A\n' > "$r/a.src"
printf 'B\n' > "$r/b.src"
touch -d '@1500000000.000000000' "$r/a.src" "$r/b.src"
cat > "$r/Makefile" <<'MK'
all: prog

%.cp: %.src
	cat $< > $@

prog: a.cp b.cp
	cat $^ > $@
MK
cat > "$r/go.sh" <<'EOF'
echo "--1--"
mk
echo "--2--"
mk
echo "--3--"
echo C > b.src
mk
echo "--4--"
mk -B
echo "--end--"
EOF
printf 'sh2 go.sh\n' > "$r/boot"
runroot3 "$r" "$out/inc.out"
rc=$?
[ "$rc" -eq 0 ] && diff -u tests/stage017/expected/inc.txt "$out/inc.out" \
    > "$out/inc.diff"
report $? "run: 2 度目は作らず，触った依存に繋がる分だけ作り直す"
[ -s "$out/inc.diff" ] && sed -n '4,$p' "$out/inc.diff"

# **同じ筋道を本物の make でも辿ること。** 我々の判定だけが正しく
# 見えていても意味が無い
if command -v make > /dev/null 2>&1 && command -v gcc > /dev/null 2>&1; then
    gcc -w -o "$out/mk18host" tests/stage017/host/mk18host.c 2> /dev/null
    r2=$?
    d=$out/incdry
    for who in ref got; do
        rm -rf "$d"
        mkdir -p "$d"
        cp "$r/Makefile" "$d/Makefile"
        printf 'A\n' > "$d/a.src"; printf 'B\n' > "$d/b.src"
        {
            if [ "$who" = ref ]; then
                ( cd "$d" && make --no-print-directory )
                echo "--2--"
                ( cd "$d" && make --no-print-directory )
                echo "--3--"
                sleep 1; printf 'C\n' > "$d/b.src"
                ( cd "$d" && make --no-print-directory )
            else
                ( cd "$d" && "$OLDPWD/$out/mk18host" )
                echo "--2--"
                ( cd "$d" && "$OLDPWD/$out/mk18host" )
                echo "--3--"
                sleep 1; printf 'C\n' > "$d/b.src"
                ( cd "$d" && "$OLDPWD/$out/mk18host" )
            fi
        } 2>&1 | grep -v "^make: \|^mk: " > "$out/inc.$who"
    done
    [ "$r2" -eq 0 ] && diff -q "$out/inc.ref" "$out/inc.got" > /dev/null
    report $? "ref: 本物の make と，走る命令の並びが 3 回とも一致する"
    [ "$r2" -eq 0 ] && diff -u "$out/inc.ref" "$out/inc.got" | sed -n '4,$p'
else
    echo "   skip: host に make か gcc が無い (裏取りができない)"
fi

section "第 3 部の 2: make の関数 (docs/stage017-cc.md 9.1)"

# **第 3 部の 2 の完了条件である。**
#
# 第 3 部の 1 では目的ファイルを 8 個手で並べていた。ここでは
# **元のファイルの並びから $(patsubst) で導く** —— 同じことを言うのに
# 手で並べ直さなくてよくなるのが，関数を持った意味である。
r=$out/froot
rm -rf "$r"
mkdir -p "$r/bin" "$r/include/sys" "$r/lib" "$r/src" "$r/posix"
cp tmp/build/pp16cmd "$r/bin/pp16"
cp tmp/build/cc15pcmd "$r/bin/cc15p"
cp tmp/build/ld16cmd "$r/bin/ld16"
cp tmp/build/sh2.bin "$r/bin/sh2"
cp stage016/libc18/include/*.h "$r/include/"
cp stage016/libc18/include/sys/*.h "$r/include/sys/"
cp tmp/build/rt64.o tmp/build/rtfp.o "$r/lib/"
cp stage016/libc18/src/*.c "$r/src/"
cp stage016/libc18/posix/*.c "$r/posix/"
cp tmp/build/cc18 "$r/cc18"
cp tmp/build/ar17 "$r/ar"
cp tmp/build/mk19 "$r/mk"
cp tmp/build/sh2.bin "$r/sh2"
cp tests/stage017/user/uselibc.c "$r/uselibc.c"
cp tests/stage017/mk/fn.mk "$r/Makefile"
cat > "$r/go.sh" <<'EOF'
mk show
mk
echo "mk $?"
uselibc
echo "run $?"
EOF
printf 'sh2 go.sh\n' > "$r/boot"
runroot3 "$r" "$out/fn.out" 33554432 512
rc=$?
[ "$rc" -eq 0 ] && diff -u tests/stage017/expected/fn.txt "$out/fn.out" \
    > "$out/fn.diff"
report $? "run: 関数で導いた並びから libc が組め，繋いだものが走る"
[ -s "$out/fn.diff" ] && sed -n '4,$p' "$out/fn.diff"

# **同じ記述を本物の make に与えて突き合わせる。** 関数は結果が
# 静かに空になる形の誤りが出やすいので，並びそのものを見る
if command -v make > /dev/null 2>&1 && command -v gcc > /dev/null 2>&1; then
    gcc -w -o "$out/mk19host" tests/stage017/host/mk19host.c 2> /dev/null
    r2=$?
    d=$out/fndry
    rm -rf "$d"
    mkdir -p "$d/src" "$d/posix"
    cp tests/stage017/mk/fn.mk "$d/Makefile"
    touch "$d/uselibc.c"
    for f in src/string src/stdlib src/misc15 posix/sys posix/morecore \
             posix/stdio posix/assert posix/dir; do
        touch "$d/$f.c"
    done
    ( cd "$d" && make -n --no-print-directory; make -s show ) \
        > "$out/fndry.ref" 2>&1
    [ "$r2" -eq 0 ] && ( cd "$d" && "$OLDPWD/$out/mk19host" -n; \
        "$OLDPWD/$out/mk19host" -s show ) > "$out/fndry.got" 2>&1
    [ "$r2" -eq 0 ] && diff -q "$out/fndry.ref" "$out/fndry.got" > /dev/null
    report $? "ref: 本物の make と，関数の展開と命令の並びが一致する"
    [ "$r2" -eq 0 ] && diff -u "$out/fndry.ref" "$out/fndry.got" | sed -n '4,$p'

    # **知らない関数は空に展開せず落ちること** (9.5 からの決まり)
    rm -rf "$out/fnbad" && mkdir -p "$out/fnbad"
    printf 'all:\n\t@echo $(notdir a/b.c)\n' > "$out/fnbad/Makefile"
    ( cd "$out/fnbad" && "$OLDPWD/$out/mk19host" ) > "$out/fnbad.out" 2>&1
    [ $? -ne 0 ] && grep -q 'unknown function' "$out/fnbad.out"
    report $? "spec: 知らない関数は空に展開せず落ちる"
else
    echo "   skip: host に make か gcc が無い (裏取りができない)"
fi

section "第 3 部の 3 の 1: tcc の Makefile の形 (docs/stage017-cc.md 15.1)"

# **第 3 部の 3 の 1 の完了条件である。**
#
# 完了条件は「tcc の Makefile が読めること」ではない —— **そこから出る
# 命令の並びが本物の make と一致すること**である。読めることと正しく
# 読めることは違う。実際，読めてはいたが $< が別のファイルを指し，
# 目標特有の += が変数を凍らせていた (15.3)。
#
# 本物の tcc の Makefile での突き合わせは下の 15.2 に置いた手順で行う。
# 素材 (docs/external/tcc) は repo に入れない決まりなので CI では走らない。
# ここでは tcc の Makefile が使う 6 つの形を自前で並べた記述を使う
r=$out/kroot
rm -rf "$r"
mkdir -p "$r/bin" "$r/src" "$r/lib"
cp tmp/build/sh2.bin "$r/bin/sh2"
cp tmp/build/sh2.bin "$r/sh2"
cp tmp/build/mk20 "$r/mk"
cp tmp/build/mk20 "$r/bin/mk"
cp tests/stage017/mk/tccish-os.mk "$r/Makefile"
cp tests/stage017/mk/tccish-oslib.mk "$r/lib/Makefile"
printf 'BASE\n'  > "$r/base.txt"
printf 'EXTRA\n' > "$r/extra.txt"
printf 'M\n'     > "$r/src/main.src"
printf 'U\n'     > "$r/src/util.src"
printf 'H\n'     > "$r/config.h"
printf 'A\n'     > "$r/asm.asm"
printf 'a\n'     > "$r/lib/a.src"
printf 'b\n'     > "$r/lib/b.src"
touch -d '@1500000000.000000000' "$r/base.txt" "$r/extra.txt" \
    "$r/src/main.src" "$r/src/util.src" "$r/config.h" "$r/asm.asm" \
    "$r/lib/a.src" "$r/lib/b.src"
cat > "$r/go.sh" <<'EOF'
echo "--dry--"
mk -n
echo "--build--"
mk
echo "--again--"
mk
echo "--touch--"
echo U2 > src/util.src
mk
echo "--prog--"
cat prog
echo "--libx--"
cat lib/libx
echo "--end--"
EOF
printf 'sh2 go.sh\n' > "$r/boot"
runroot3 "$r" "$out/tccish.out"
rc=$?
[ "$rc" -eq 0 ] && diff -u tests/stage017/expected/tccish.txt "$out/tccish.out" \
    > "$out/tccish.diff"
report $? "run: 6 つの形が我々の OS の上で順に機能する (再帰する MAKE を含む)"
[ -s "$out/tccish.diff" ] && sed -n '4,$p' "$out/tccish.diff"

# **本物の make と突き合わせる。** 我々の -n の出力だけを見ていても，
# それが正しいかどうかは判らない。ホストに素材があるときはここで見る
if command -v make > /dev/null 2>&1 && command -v gcc > /dev/null 2>&1; then
    gcc -w -o "$out/mk20host" tests/stage017/host/mk20host.c 2> /dev/null
    r2=$?
    d=$out/tidry
    rm -rf "$d"
    mkdir -p "$d/src" "$d/lib"
    cp tests/stage017/mk/tccish.mk "$d/Makefile"
    cp tests/stage017/mk/tccish-lib.mk "$d/lib/Makefile"
    # zmain は **並びを見るため**に置く。readdir の順は作った順なので，
    # 名前の順に直していなければここで食い違う (15.3)
    touch "$d/src/zmain.c" "$d/src/util.c" "$d/src/main.c" \
          "$d/config.h" "$d/asm.S" "$d/lib/a.c" "$d/lib/b.c"
    ( cd "$d" && make -n --no-print-directory all lib ) > "$out/ti.ref" 2>&1
    if [ "$r2" -eq 0 ]; then
        ( cd "$d" && "$OLDPWD/$out/mk20host" -n all lib ) > "$out/ti.raw" 2>&1
        # $(MAKE) は自分自身なので綴りが違う。そこだけ揃える
        sed "s#$OLDPWD/$out/mk20host -n#make#g" "$out/ti.raw" > "$out/ti.got"
    fi
    [ "$r2" -eq 0 ] && diff -q "$out/ti.ref" "$out/ti.got" > /dev/null
    report $? "ref: 本物の make と，出る命令の並びが一致する"
    [ "$r2" -eq 0 ] && diff -u "$out/ti.ref" "$out/ti.got" | sed -n '4,$p'
else
    echo "   skip: host に make か gcc が無い (裏取りができない)"
fi

section "第 3 部の 3 の 2: -I を探索パスとして持つ (docs/stage017-cc.md 19 章)"

# **第 3 部の 3 の 2 の要である。**
#
# ヘッダを inc/ にだけ置き，バンドルには入れない。cc18 の「-I は階層ごと
# バンドルする」ではこれも通るが，tcc の木ではメンバが上限を超えて落ちる (16.2)。
# cc19 は -I を pp17 へ渡し，pp17 が要るものだけを開く。
#
# **経路は変えたが出るものは変わっていないこと**を，cc18 の出力と
# バイトで突き合わせて見る。
#
# 併せて 19.3 の破壊が戻っていないことを見る。cc18 は -o を付けた
# 結合で「最後に走査したヘッダ」を .o で上書きしていた。**症状が出ない**
# 壊れ方なので，出力ではなく**入力が無傷であること**を見るしかない。
r=$out/proot
rm -rf "$r"
mkdir -p "$r/bin" "$r/include/sys" "$r/lib" "$r/inc"
cp tmp/build/pp16cmd "$r/bin/pp16"
cp tmp/build/pp17 "$r/bin/pp17"
cp tmp/build/cc15pcmd "$r/bin/cc15p"
cp tmp/build/ld16cmd "$r/bin/ld16"
cp tmp/build/sh2.bin "$r/bin/sh2"
cp tmp/build/sh2.bin "$r/sh2"
cp stage017/libc19/include/*.h "$r/include/"
cp stage017/libc19/include/sys/*.h "$r/include/sys/"
cp tmp/build/l19_src_string.o tmp/build/l19_src_stdlib.o \
   tmp/build/l19_src_misc15.o tmp/build/l19_posix_sys.o \
   tmp/build/l19_posix_morecore.o tmp/build/l19_posix_stdio.o \
   tmp/build/l19_posix_assert.o tmp/build/l19_posix_dir.o \
   tmp/build/rt64.o tmp/build/rtfp.o "$r/lib/"
cp tmp/build/cc18 "$r/cc18"
cp tmp/build/cc19 "$r/cc19"
printf '#define BASE 40\n' > "$r/inc/conf.h"
printf '#include "conf.h"\n#define TOTAL (BASE + 2)\n' > "$r/inc/extra.h"
cat > "$r/main.c" <<'CEOF'
#include <stdio.h>
#include "extra.h"
int main(void) { printf("total %d\n", TOTAL); return 0; }
CEOF
cat > "$r/go.sh" <<'EOF'
cc18 -c main.c -o m18.o -I inc
echo "cc18 $?"
cc19 -c main.c -o m19.o -I inc
echo "cc19 $?"
cc19 -o prog main.c -I inc
echo "link $?"
prog
echo "run $?"
cc19 -c main.c -o bad.o
echo "noinc $?"
EOF
printf 'sh2 go.sh\n' > "$r/boot"
runroot3 "$r" "$out/pi.out" 8388608 512
rc=$?
[ "$rc" -eq 0 ] && diff -u tests/stage017/expected/incpath.txt "$out/pi.out" \
    > "$out/pi.diff"
report $? "run: ヘッダが -I にしか無くても cc19 が翻訳・結合し，走る"
[ -s "$out/pi.diff" ] && sed -n '4,$p' "$out/pi.diff"

# 走った後のイメージを戻して中身を見る
if [ "$rc" -eq 0 ]; then
    dd if="$out/r3" of="$out/pi.img" bs=64K skip=1024 2> /dev/null
    rm -rf "$out/piback"
    sh tools/sfs3.sh unpack "$out/pi.img" "$out/piback" > /dev/null 2>&1
fi

# **バンドルする経路と探索パスの経路が同じ .o を出すこと** (19.2 の C)
[ "$rc" -eq 0 ] && cmp -s "$out/piback/m18.o" "$out/piback/m19.o"
report $? "same: cc18 (バンドル) と cc19 (探索パス) が同じ .o を出す"

# **入力が無傷であること** (19.3 の破壊が戻っていないこと)
ok=0
for f in inc/conf.h inc/extra.h main.c include/sys/time.h include/sys/stat.h; do
    if ! cmp -s "$r/$f" "$out/piback/$f"; then
        ok=1
        echo "   壊れた: $f ($(wc -c < "$r/$f") -> $(wc -c < "$out/piback/$f" 2> /dev/null) バイト)"
    fi
done
[ "$rc" -eq 0 ] && [ "$ok" -eq 0 ]
report $? "spec: 結合しても入力のヘッダとソースが 1 バイトも変わらない (19.3)"

# .o が名前どおりの場所にできていること (上書きした先へ書いていない証拠)
[ "$rc" -eq 0 ] && [ -s "$out/piback/_t0.o" ]
report $? "spec: 中間の .o が _t0.o として在る (19.3)"

section "第 3 部の 3 の 2 の完了条件: tcc の Makefile を回す (21 章)"

# **これが第 3 部の 3 の 2 の完了条件である。**
#
# 上の節までは「同じ形が同じに読める」「-I が探索パスとして機能する」を
# 見ているだけで，**本物の tcc の Makefile を回してはいない**。
# 素材 (docs/external/tcc) は repo に入れない決まりなので CI では
# 取得できず，ここは走らない。手元では必ず走らせること。
#
#   sh tools/fetch.sh tcc      素材を取る
#   sh tools/tcc.sh src        patch を当てる
#   sh tools/tcc17.sh all      11 本を訳す (1 本ずつ。中断しても続きから)
#   sh tools/tcc17.sh mk       **Makefile を mk20 に読ませて回す**
#   sh tools/tcc17.sh check    出来た tcc に実際に翻訳させる
#
# 21.2 の突き合わせ 2 つ (Makefile から出た tcc == 手で回した tcc /
# 我々の c2str が作った tccdefs_.h == ホストのもの) までを見ること。
if [ ! -d docs/external/tcc ]; then
    echo "   skip: docs/external/tcc が無い (sh tools/fetch.sh tcc で取得できる)"
    echo "   **第 3 部の 3 の 2 の完了条件はこの節である。CI では走らない**"
    echo "   手元では sh tools/tcc17.sh all && sh tools/tcc17.sh mk を走らせること"
elif [ ! -s tmp/s17/tcc-mk ] || [ ! -s tmp/s17/tcc ] \
    || [ ! -s tmp/s17/hello.o ] || [ ! -s tmp/s17/tccdefs_.h-mk ]; then
    # **見るものが揃っていなければ飛ばす。** 前提を 1 つだけ見て断言を
    # 3 つ立てていたので，手で別の実験をした後に素の FAIL になった。
    # 「材料が無い」と「壊れている」は別である
    echo "   skip: tmp/s17 の材料が揃っていない"
    echo "   **第 3 部の 3 の 2 の完了条件はこの節である**"
    echo "   sh tools/tcc17.sh all && sh tools/tcc17.sh link \\"
    echo "     && sh tools/tcc17.sh mk && sh tools/tcc17.sh check"
else
    # **同じものが出ること。** 経路が 2 つあって違うものが出るなら，
    # どちらかが間違っている。
    #
    # **両方を同じ回で作ること。** 片方だけ作り直すと出所の違うものを
    # 比べることになり，中身の話でないところで落ちる (実際に落とした)
    cmp -s tmp/s17/tcc tmp/s17/tcc-mk
    report $? "same: Makefile から出た tcc と，命令を直に並べた tcc がバイト一致"
    # **stone の OS の上で作った tccdefs_.h** がホストのものと一致すること。
    #
    # **見るのは mk が取り分けた写しである。** back を見てはいけない ——
    # back は次の走行 (check や lib) で上書きされ，その root には
    # do_root が**ホストの** tccdefs_.h を写しているので，back を見ると
    # ホスト同士を比べることになって検査が空回りする
    # (レビューで指摘を受けて直した)
    cmp -s tmp/s17/tccdefs_.h-mk tmp/tcc/build/tccdefs_.h
    report $? "same: 我々の c2str が作った tccdefs_.h がホストのものとバイト一致"
    # 出来た tcc が実際に翻訳できること
    [ -s tmp/s17/hello.o ]
    report $? "run: 我々の OS の上で組んだ tcc が hello.o を出した (tcc17.sh check)"
fi

section "第 3 部の 3 の 3: libtcc1.a (手元でのみ走る)"

# 出来た tcc が lib/Makefile を回して libtcc1.a を作れること。
# ここも素材が要るので CI では走らない。
#
#   sh tools/tcc17.sh lib
#
# **ファイルが出たことを完了条件にしてはいけない。** 実際に，メンバの
# 見出しが 2 進数のまま 50,412 バイトの「書庫でないファイル」が出て
# いた (docs/stage017-cc.md 27〜28 章)。見るのは ar17 が読めたメンバの
# 並びである
LIBTCC1_MEMBERS="libtcc1.o riscv32.o stdatomic.o atomic.o builtin.o
alloca.o alloca-bt.o tcov.o armflush.o dsohandle.o"

if [ ! -d docs/external/tcc ]; then
    echo "   skip: docs/external/tcc が無い (sh tools/fetch.sh tcc で取得できる)"
    echo "   **第 3 部の 3 の 3 の完了条件はこの節である。CI では走らない**"
elif [ ! -s tmp/s17/libtcc1.a ]; then
    # **飛ばしてよいのは「書庫がまだ無い」ときだけ。** 書庫が在るのに
    # メンバの並びが無い (ar17 が読めなかった) のは壊れているということで，
    # それは飛ばさず落とす —— **「材料が無い」と「壊れている」は別**
    echo "   skip: tmp/s17 の材料が揃っていない"
    echo "   sh tools/tcc17.sh all && sh tools/tcc17.sh link \\"
    echo "     && sh tools/tcc17.sh mk && sh tools/tcc17.sh lib"
else
    # 我々の ar17 が，我々の tcc が作った書庫を読めること。
    # 10 本すべてが，Makefile の並びどおりに出ること。
    # libtcc1.list が空 (読めなかった) ならここで落ちる
    printf '%s\n' $LIBTCC1_MEMBERS > tmp/s17/libtcc1.want
    cmp -s tmp/s17/libtcc1.list tmp/s17/libtcc1.want
    report $? "lib: 我々の OS の上で組んだ tcc の -ar が作った libtcc1.a を ar17 が読め，メンバが 10 本そろっている"
    # **最後まで通ること。** libtcc1.a の後にも作るものがある (runmain.o)。
    # 逆進 (backtrace) を切る前は bt-exe.c で止まっていた (29 章)
    grep -q '^lib 0$' tmp/s17/lib.log
    report $? "lib: lib/Makefile が最後まで通る (mk -C t/lib が rc 0)"
fi

section "第 5 部 (撤回): tcc の生成物を我々の OS に置く方式は取りやめた"

# **30〜32 章でやったことは方針に反していた** (docs/stage017-cc.md 34 章)。
# tcc・GCC・Linux は stone の処理系の成熟度を測る**的**であって道具ではない
# (roadmap.md 71 行 / artifacts.md 3 章)。
#
#   crt1.S / crt1c.c / syscall.S      落とした
#   tcc17.sh の crt / oslibc / ext    落とした
#
# **測って判った我々の側の直しは残る** —— cc15r / cc15s (tests/stage015 の
# staticstr2 / staticstr3 / strsizeof) と libc21 である。あれは
# 「外部のソースを入力として読む」範囲の成果で、方針どおりである。
echo "   note: 30〜32 章の道は撤回した (34 章)。的を道具に使わない"

section "第 5 部 (測り直し): 実物を我々の器で組んで走らせる (5.1)"

# **stone の OS の上で stone の処理系が** zlib / bzip2 を訳し，我々の ar が書庫に
# まとめ，我々の ld が繋ぎ，走らせて往復する (docs/stage017-gcc.md 5.1)。
#
#   sh tools/ext17.sh run
#
# QEMU の中で 22 単位を訳すので 10 分を超える。**CI では走らせない** ——
# ここは出来た記録を見るだけにする。
if [ ! -s tmp/e17/run.log ]; then
    echo "   skip: tmp/e17/run.log が無い"
    echo "   **5.1 の完了条件はこの節である。CI では走らない**"
    echo "   手元では sh tools/ext17.sh run を走らせること"
else
    ok=0
    for k in arz arbz arzt arbzt linkz linkbz linkzex runz runbz runzex; do
        grep -q "^$k 0\$" tmp/e17/run.log || ok=1
    done
    [ "$ok" -eq 0 ]
    report $? "ext: 22 単位を訳し，我々の ar で書庫にし，我々の ld で繋いで走った"

    # **往復するだけでは足りない。** 往路と復路で誤りが打ち消し合えば
    # 中身が違っても元に戻る。実際 adler32 が誤ったまま "z ok" が出て
    # いた (cc15u で直した)。**外の物差しと値を突き合わせる**
    ok=0
    for w in 'crc32 282d245a' 'adler32 459e7153'              'level 1 ok 3042' 'level 5 ok 1537' 'level 9 ok 1537'              'bz ok 927'; do
        grep -q "^$w\$" tmp/e17/run.log || ok=1
    done
    [ "$ok" -eq 0 ]
    report $? "ext: 値がホストの gcc / Python の zlib と一致する (往復だけで済ませない)"

    # **zlib 自身の検査も通す。** 我々が書いた駆動は我々が思いついた経路しか
    # 通らない。example.c は gzopen / gzprintf / gzseek / gzgets /
    # gzungetc / inflateSync / 辞書つき伸長まで通し，**libc のファイル層
    # まで一緒に測る**。出力はホストで組んだものと 1 行ずつ一致すること
    # (版と compile flags の行だけは語長で必ず違うので外す)
    ok=0
    for w in 'uncompress(): hello, hello!' 'gzread(): hello, hello!' \
             'gzgets() after gzseek:  hello!' 'inflate(): hello, hello!' \
             'large_inflate(): OK' 'after inflateSync(): hello, hello!' \
             'inflate with dictionary: hello, hello!'; do
        grep -qF "$w" tmp/e17/run.log || ok=1
    done
    [ "$ok" -eq 0 ]
    report $? "ext: zlib 自身の検査 (test/example.c) の出力がホストと一致する"
fi

section "第 5 部: 長い名前と広いウィンドウ (sfs4 / kernel25。docs/stage017-gcc.md 7 章)"

# **なぜ新しい世代を作ったか。** GCC 4.7.4 の配布木は名前の最長が 92 バイト
# あり，最小のイメージが 473,459,336 バイト要る
# (tests/stage017/expected/gcc47-tree.txt)。sfs3 は名前が 47 バイトまで，
# kernel24 のウィンドウは SFSA から UBASE までの 32 MiB までである。どちらも
# 届かない。
#
# sfs4 は**名前の枠を広げただけ**である (72 -> 128 バイト，名前は
# 48 -> 104)。kernel25 は**sfs4 を読み，イメージを退避領域より上へ移しただけ**
# である (SFSA 0x8400_0000 -> 0xa000_0000。ウィンドウ 32 MiB -> 512 MiB)。

G92=$(printf 'g%.0s' $(seq 1 92))       # GCC の木の最長と同じ長さ

# ホスト側の往復。中身も時刻もナノ秒まで一致すること
s4=$out/s4rt
rm -rf "$s4" "$s4.back"
mkdir -p "$s4/sub"
printf 'x\n' > "$s4/f1"; printf 'yy\n' > "$s4/sub/f2"
printf 'long\n' > "$s4/sub/$G92"
touch -d '@1234567890.111111111' "$s4/f1"
touch -d '@1111111111.222222222' "$s4/sub/f2"
touch -d '@1333333333.444444444' "$s4/sub/$G92"
touch -d '@1000000000.333333333' "$s4/sub"
sh tools/sfs4.sh pack "$s4" "$out/rt4.img" 262144 32 > /dev/null 2>&1 \
    && sh tools/sfs4.sh unpack "$out/rt4.img" "$s4.back" > /dev/null 2>&1
r4=$?
[ "$r4" -eq 0 ] && diff -r "$s4" "$s4.back" > /dev/null 2>&1
report $? "roundtrip: sfs4 に詰めて展開すると中身が元と一致する (92 バイトの名前を含む)"

ok=0
for f in f1 sub/f2 "sub/$G92" sub; do
    [ "$(stat -c '%.9Y' "$s4/$f" 2> /dev/null)" \
      = "$(stat -c '%.9Y' "$s4.back/$f" 2> /dev/null)" ] || ok=1
done
[ "$r4" -eq 0 ] && [ "$ok" -eq 0 ]
report $? "roundtrip: sfs4 の時刻もナノ秒まで一致する (ディレクトリを含む)"

# **同じ木を sfs3 は拒む。** 新しい世代を作った理由がここにある。
# 通ってしまうなら sfs4 は要らなかったことになる
sh tools/sfs3.sh pack "$s4" "$out/rt3.img" 262144 32 > "$out/rt3.log" 2>&1
[ $? -ne 0 ] && grep -q 'name too long' "$out/rt3.log"
report $? "cap: 同じ木を sfs3 は名指しで拒む (だから新しい世代を作った)"

# 上限は 103 バイト。104 バイトは黙って切らずに拒む
rm -rf "$out/nm4"; mkdir -p "$out/nm4"
: > "$out/nm4/$(printf 'c%.0s' $(seq 1 103))"
sh tools/sfs4.sh pack "$out/nm4" "$out/nm4.img" 65536 8 > /dev/null 2>&1
report $? "cap: 103 バイトの名前は sfs4 に載る"
rm -rf "$out/nm4"; mkdir -p "$out/nm4"
: > "$out/nm4/$(printf 'c%.0s' $(seq 1 104))"
sh tools/sfs4.sh pack "$out/nm4" "$out/nm4.img" 65536 8 > "$out/nm4.log" 2>&1
[ $? -ne 0 ] && grep -q 'name too long' "$out/nm4.log"
report $? "cap: 104 バイトの名前は sfs4 が名指しで拒む (黙って切らない)"

# **深さ 12 の木が載ること。** GCC 4.7.4 の木は深さ 12 である。
# pack はディレクトリを浅い順に並べてから作るが，深さの印を 0 詰めせずに
# 並べると文字列として比べられ，"10" が "2" より前に来る。親より先に子が
# 出て "parent not found" で落ちる。tcc の木は深さ 6 だったので，
# これまで表に出ていなかった
rm -rf "$out/dp" "$out/dp.back"
DEEP=aaaaaaaaaa/bbbbbbbbbb/cccccccccc/dddddddddd/eeeeeeeeee/ffffffffff/gggggggggg/hhhhhhhhhh/iiiiiiiiii/jjjjjjjjjj/kkkkkkkkkk/target.txt
mkdir -p "$out/dp/${DEEP%/*}"
printf 'deep file\n' > "$out/dp/$DEEP"
sh tools/sfs4.sh pack "$out/dp" "$out/dp.img" 262144 32 > "$out/dp.log" 2>&1 \
    && sh tools/sfs4.sh unpack "$out/dp.img" "$out/dp.back" > /dev/null 2>&1 \
    && diff -r "$out/dp" "$out/dp.back" > /dev/null 2>&1
report $? "cap: 深さ 12 の木 (経路 131 バイト) が sfs4 に載って戻る"
[ -s "$out/dp.log" ] && sed -n '1,2p' "$out/dp.log"

# 根を sfs4 で詰めて kernel25 で走らせる。$1=根 $2=出力 $3=大きさ $4=件数
#
# **記憶は 1G でなければならない。** kernel25 は sfs のイメージを
# SFSA = 0xa000_0000 に置く。512M (0x8000_0000〜0xa000_0000) では
# イメージの置き場そのものが無く，何も出さずに落ちる。
# イメージは記憶の 0x2000_0000 (536870912) から先に置く
runroot4() {
    sh tools/sfs4.sh pack "$1" "$out/i4" "${3:-4194304}" "${4:-128}" \
            > /dev/null \
        && rm -f "$out/r4" \
        && dd if=/dev/null of="$out/r4" bs=1 seek=1073741824 2> /dev/null \
        && dd if="$out/i4" of="$out/r4" bs=64K oflag=seek_bytes \
            seek=536870912 conv=notrunc 2> /dev/null \
        && STONE_QEMU_RAMFILE="$out/r4" STONE_QEMU_RAM=1G \
            sh tools/env.sh qemu tmp/build/kernel25.bin < /dev/null \
            > "$2" 2>&1
}

# **第 5 部の完了条件の 1 つめ。** 長い名前が OS の側でも通ること。
# ホストで詰められても，カーネルが引けなければ意味がない
G92B=$(printf 'h%.0s' $(seq 1 92))      # ゲストが作る側の長い名前
r=$out/n4root
rm -rf "$r"; mkdir -p "$r/bin"
cp tmp/build/sh2.bin "$r/bin/sh2"
cp tmp/build/sh2.bin "$r/sh2"
cp tmp/build/stamp "$r/stamp"
printf 'ninety-two\n' > "$r/$G92"
mkdir -p "$r/${DEEP%/*}"
printf 'deep file\n' > "$r/$DEEP"
touch -d '@1700000001.222222222' "$r/$G92"
touch -d '@1700000002.333333333' "$r/$DEEP"

# **名前を広げただけでは足りない。** 名前 1 段が 103 バイト持てても，
# 経路を受ける器が 63 バイトなら，92 バイトの名前は根に置いても stat
# できない。open は経路をそのまま辿るので cat だけでは表に出ない
cat > "$r/go.sh" <<EOF
cat $G92
echo "cat \$?"
cp $G92 $G92B
echo "cp \$?"
cat $G92B
stamp $G92
echo "name-stat \$?"
stamp $DEEP
echo "deep-stat \$?"
EOF
printf 'sh2 go.sh\n' > "$r/boot"
{
    printf 'ninety-two\ncat 0\ncp 0\nninety-two\n'
    printf 'f 11 %s %s\n' "$(hilo "$r/$G92")" "$G92"
    printf 'name-stat 0\n'
    printf 'f 10 %s %s\n' "$(hilo "$r/$DEEP")" "$DEEP"
    printf 'deep-stat 0\n'
} > "$out/n4.want"
runroot4 "$r" "$out/n4.out"
rc=$?
[ "$rc" -eq 0 ] && diff -u "$out/n4.want" "$out/n4.out" > "$out/n4.diff"
report $? "run: 92 バイトの名前と 131 バイトの経路を，引き・読み・作り・stat する"
[ -s "$out/n4.diff" ] && sed -n '4,$p' "$out/n4.diff"

# **走った後のイメージをホスト側で開く。** 「cat できた」だけでは，カーネルが
# 表に書いた項目が sfs4 の形になっているとは言えない。記憶から切り出して
# sfs4.sh で展開し，ゲストが作った長い名前がそこに在ることを確かめる
rm -rf "$out/n4.back"
dd if="$out/r4" of="$out/i4.after" bs=64K \
    iflag=skip_bytes,count_bytes skip=536870912 count=4194304 2> /dev/null \
    && sh tools/sfs4.sh unpack "$out/i4.after" "$out/n4.back" > /dev/null 2>&1 \
    && [ "$(cat "$out/n4.back/$G92B" 2> /dev/null)" = 'ninety-two' ]
report $? "run: ゲストが作った 92 バイトの名前がホスト側でも開ける"

# **第 5 部の完了条件の 2 つめ。** 旧世代のウィンドウ (32 MiB) の外に置いた
# 中身が読めること。
#
# kernel24 では SFSA + 32 MiB が UBASE である。そこから先へイメージを伸ばすと，
# 詰めた中身がユーザイメージのロード先と重なる。40 MiB のイメージの，34 MiB を
# 過ぎた位置にあるファイルが読めれば，ウィンドウが本当に広がっている
r=$out/farroot
rm -rf "$r"; mkdir -p "$r/bin"
cp tmp/build/sh2.bin "$r/bin/sh2"
cp tmp/build/sh2.bin "$r/sh2"
dd if=/dev/zero of="$r/00filler" bs=1M count=34 2> /dev/null
printf 'beyond the old window\n' > "$r/zz-far.txt"
printf 'sh2 go.sh\n' > "$r/boot"
printf 'cat zz-far.txt\necho "far $?"\n' > "$r/go.sh"
printf 'beyond the old window\nfar 0\n' > "$out/far.want"
runroot4 "$r" "$out/far.out" 41943040 128
rc=$?
[ "$rc" -eq 0 ] && diff -u "$out/far.want" "$out/far.out" > "$out/far.diff"
report $? "run: 旧世代のウィンドウ (32 MiB) の外に置いた中身が読める"
[ -s "$out/far.diff" ] && sed -n '4,$p' "$out/far.diff"

# **形の違うものは黙って動かない。** sfs3 のイメージを kernel25 に与えても，
# 項目の幅が違うので名前も親も別の場所を指す。読めたつもりで壊すより，
# magic を見て止まるほうがよい
rm -rf "$out/mixroot"; mkdir -p "$out/mixroot/bin"
cp tmp/build/sh2.bin "$out/mixroot/bin/sh2"
cp tmp/build/sh2.bin "$out/mixroot/sh2"
printf 'sh2 go.sh\n' > "$out/mixroot/boot"
printf 'echo alive\n' > "$out/mixroot/go.sh"
sh tools/sfs3.sh pack "$out/mixroot" "$out/mix.img" 4194304 128 > /dev/null 2>&1
rm -f "$out/rmix"
dd if=/dev/null of="$out/rmix" bs=1 seek=1073741824 2> /dev/null
dd if="$out/mix.img" of="$out/rmix" bs=64K oflag=seek_bytes \
    seek=536870912 conv=notrunc 2> /dev/null
STONE_QEMU_RAMFILE="$out/rmix" STONE_QEMU_RAM=1G \
    sh tools/env.sh qemu tmp/build/kernel25.bin < /dev/null \
    > "$out/mix.out" 2>&1 || true
grep -qx '?' "$out/mix.out"
report $? "run: sfs3 のイメージは kernel25 が '?' で拒む (読めたつもりにならない)"

# **ウィンドウに入らないイメージは載せない。** はみ出した先は何も無い番地なので，
# 書いた中身が黙って消える。頭の大きさの欄だけをウィンドウより大きく書き換え，
# 中身は正しいままにして，カーネルが大きさを見ているかを確かめる
# 頭の +4 が大きさの欄。中身は正しいまま，そこだけ書き換える。
# $1 = 欄に書く 4 バイト (8 進のエスケープ)  $2 = 出力
bigsize() {
    sh tools/sfs4.sh pack "$out/s4rt" "$out/big4.img" 262144 32 > /dev/null 2>&1
    # shellcheck disable=SC2059
    printf "$1" | dd of="$out/big4.img" bs=1 seek=4 conv=notrunc 2> /dev/null
    rm -f "$out/rbig"
    dd if=/dev/null of="$out/rbig" bs=1 seek=1073741824 2> /dev/null
    dd if="$out/big4.img" of="$out/rbig" bs=64K oflag=seek_bytes \
        seek=536870912 conv=notrunc 2> /dev/null
    STONE_QEMU_RAMFILE="$out/rbig" STONE_QEMU_RAM=1G \
        sh tools/env.sh qemu tmp/build/kernel25.bin < /dev/null \
        > "$2" 2>&1 || true
}

# 0x20000001 = ウィンドウ (512 MiB) より 1 バイト大きい
bigsize '\001\000\000\040' "$out/big4.out"
grep -qx 'S' "$out/big4.out"
report $? "run: ウィンドウを超える大きさのイメージは kernel25 が 'S' で拒む"

# **符号つきで比べていたら通り抜ける値。** 0xffffffff は int で見ると
# -1 であり，ウィンドウより小さいことになってしまう
bigsize '\377\377\377\377' "$out/neg4.out"
grep -qx 'S' "$out/neg4.out"
report $? "run: 2^31 を超える大きさも 'S' で拒む (符号なしで比べている)"

section "第 6 部: 展開の結果に現れた defined (pp18。docs/stage017-gcc.md 8.4)"

# **GCC の libcpp 13 単位すべてが，この 1 つの形で止まっていた。**
# `system.h` 379 行が defined を含む本体のマクロを定義し，`internal.h`
# 577 行が #if でそれを使う。dodefined() は展開より先に走るので
# (C89 の規定)，展開してはじめて現れる defined は残ってしまい，pp17 まで
# は識別子として 0 に置き換えて続く '(' で構文が壊れていた。
#
# **原文をそのまま置く。** 縮めて書くと「縮めた形では通る」ことしか
# 言えない。GCC の 2 つのファイルから写した形で見る。
#
# 3 つ見る ——
#   a  GCC の原文。pp17 は 4 で拒み，pp18 は通して正しい分岐を選ぶ
#   b  operand が未定義の名前。pp18 が 0 を出す
#   c  **operand が定義済みマクロ。pp18 も 4 で拒む** (限界。下の註)
# **記録した印は照合する。** 誰も見ない SHA-256 は註釈にすぎない
# (docs/artifacts.md 5)
want=$(grep -Eo '^SHA-256: [0-9a-f]{64}' stage017/pp18.md | cut -d' ' -f2)
got=$(sha256sum tmp/build/pp18); got=${got%% *}
[ -n "$want" ] && [ "$want" = "$got" ]
report $? "build: pp18 の SHA-256 が stage017/pp18.md の記載値と一致"

r=$out/ppd
rm -rf "$r"
mkdir -p "$r/bin" "$r/s"
cp tmp/build/pp17 "$r/pp17"
cp tmp/build/pp18 "$r/pp18"
cp tmp/build/sh2.bin "$r/bin/sh2"
cp tmp/build/sh2.bin "$r/sh2"

ppcase() {
    cat > "$r/s/c.c"
    sh tools/bundle.sh "$r/s/c.c" > "$r/$1.b"
}

ppcase a < tests/stage017/fixtures/gcc47-defined.c

ppcase b <<'CEOF'
#define M (defined(NOT_DEFINED_ANYWHERE))
#if M
b_yes
#else
b_no
#endif
CEOF

# **限界。** defined の operand は，展開のときに operand 自身が展開される
# ので，pp18 が見るときには名前が消えている。**黙って違う答を出すのでは
# なく 4 で拒む。** GCC 4.7.4 の libiberty / libcpp の閉包でマクロ本体に
# defined が現れるのは system.h の 1 箇所だけで，その operand は
# __cplusplus (我々が定義しない名前) なので，この限界は当たらない
ppcase c <<'CEOF'
#define X 1
#define M (defined(X))
#if M
c_yes
#else
c_no
#endif
CEOF
rm -rf "$r/s"

cat > "$r/go.sh" <<'EOF'
pp17 < a.b > o17.txt
echo "a17 $?"
pp18 < a.b > oa.txt
echo "a18 $?"
grep a_no oa.txt
echo "abranch $?"
pp18 < b.b > ob.txt
echo "b18 $?"
grep b_no ob.txt
echo "bbranch $?"
pp18 < c.b > oc.txt
echo "c18 $?"
EOF
printf 'sh2 go.sh\n' > "$r/boot"
runroot3 "$r" "$out/ppd.out" 8388608 512
diff -u tests/stage017/expected/ppdefined.txt "$out/ppd.out" > "$out/ppd.diff"
report $? "run: 展開の後に残った defined を pp18 が評価する (pp17 は 4 で拒む)"
[ -s "$out/ppd.diff" ] && sed -n '4,$p' "$out/ppd.diff"

# ---------------------------------------------------------------------------
section "第 7 部: putc をマクロとして持つ (libc22。docs/stage017-gcc.md 8.3 の 8)"

# **GCC の libcpp 3 単位 (lex / line-map / mkdeps) がこの 1 つで止まって
# いた。** C89 7.9.7.8 の putc を我々は持っておらず、しかもビルドチェーンの前置部が
# **1 引数の putc** を primitive として持つので、関数として宣言しても
# 器の組込みが勝つ (引数個数の不一致 5)。C89 7.9.1 が認めるマクロで置いた
# (stage017/libc22.md)。

# **ビルドチェーンは変わらない。** 我々自身のソースは putc を 1 度も呼んでいないので、
# マクロを置いても展開される場所が無い。.o がバイト一致することで示す
ok=0
for n in src_string src_ctype src_stdlib src_morecore src_misc15 \
         posix_sys posix_morecore posix_stdio posix_assert posix_dir \
         posix_signal; do
    cmp -s "tmp/build/l21_$n.o" "tmp/build/l22_$n.o" || ok=1
done
[ "$ok" -eq 0 ]
report $? "build: libc22 の .o 11 本が libc21 とバイト一致 (header だけの差)"

# **header を足しただけでは「訳せた」までしか言えない。** stone の OS の
# 上で cc19 に訳させ、走らせて、fputc へ書き換わった先が本当に書けることを
# 見る。第 6 部と同じくイメージを詰めて kernel24 で起動する
r=$out/putc
rm -rf "$r"
mkdir -p "$r/bin" "$r/include/sys" "$r/lib" "$r/t"
cp tmp/build/pp16cmd  "$r/bin/pp16"
cp tmp/build/pp17     "$r/bin/pp17"
# cc19 は器の位置を "/bin/cc15p" と焼き込んでいる (cc19.c 53 行)。
# 凍結世代なので名前は変えられない。中身は最前線の cc15ab を置く
cp tmp/build/cc15abcmd "$r/bin/cc15p"
cp tmp/build/ld17cmd  "$r/bin/ld16"
cp tmp/build/sh2.bin  "$r/bin/sh2"
cp tmp/build/sh2.bin  "$r/sh2"
cp tmp/build/cc19     "$r/cc19"
# **ヘッダと .o は同じ世代にする** (tools/ext17.sh の反省)
cp stage017/libc22/include/*.h     "$r/include/"
cp stage017/libc22/include/sys/*.h "$r/include/sys/"
for f in l22_src_string l22_src_ctype l22_src_stdlib l22_src_misc15 \
         l22_posix_sys l22_posix_morecore l22_posix_stdio \
         l22_posix_assert l22_posix_dir l22_posix_signal rt64 rtfp; do
    cp "tmp/build/$f.o" "$r/lib/"
done
cp tests/stage017/ext/putct.c "$r/t/putct.c"
cat > "$r/go.sh" <<'PUTCEOF'
cc19 -o putct t/putct.c
echo "cc $?"
putct
echo "run $?"
PUTCEOF
printf 'sh2 go.sh\n' > "$r/boot"
runroot3 "$r" "$out/putc.out" 33554432 1024
diff -u tests/stage017/expected/putc.txt "$out/putc.out" > "$out/putc.diff"
report $? "run: 我々の OS の上で putc(c, stdout) が書ける (libc22 のマクロ)"
[ -s "$out/putc.diff" ] && sed -n '4,$p' "$out/putc.diff"

section "第 9 部: プロセスの時間と経路の上限 (kernel27 / libc25。docs/stage017-gcc.md 8.9)"

# **GCC の libiberty 2 単位 (getruntime / lrealpath) がここで止まっていた。**
# times / sysconf(_SC_CLK_TCK) / pathconf(_PC_PATH_MAX) / PATH_MAX を
# 足した (stage017/libc25.md)。times はカーネルの times (153) を呼ぶ。
#
# ホストと突き合わせられる性質は差分試験の OS 側 (probe/timesx.c) が見る。
# ここで見るのはホストに無いものである —— spawn した子の時間と，
# kernel27 で定義どおりに直した経路の上限。

# 根を sfs4 で詰めて kernel27 で走らせる。runroot4 と同じ手順で，
# カーネルだけが違う。$1=根 $2=出力 $3=大きさ $4=件数
runroot5() {
    sh tools/sfs4.sh pack "$1" "$out/i5" "${3:-4194304}" "${4:-128}" \
            > /dev/null \
        && rm -f "$out/r5" \
        && dd if=/dev/null of="$out/r5" bs=1 seek=1073741824 2> /dev/null \
        && dd if="$out/i5" of="$out/r5" bs=64K oflag=seek_bytes \
            seek=536870912 conv=notrunc 2> /dev/null \
        && STONE_QEMU_RAMFILE="$out/r5" STONE_QEMU_RAM=1G \
            sh tools/env.sh qemu tmp/build/kernel27.bin < /dev/null \
            > "$2" 2>&1
}

r=$out/tmroot
rm -rf "$r"; mkdir -p "$r/bin"
cp tmp/build/sh2.bin "$r/bin/sh2"
cp tmp/build/sh2.bin "$r/sh2"
cp tmp/build/tmx "$r/tmx"
printf 'tmx\necho "rc $?"\n' > "$r/go.sh"
printf 'sh2 go.sh\n' > "$r/boot"
# 期待値の意味は tests/stage017/user/tmx.c の註にある。p255 が通るのが
# kernel27 の直した所で，kernel26 までは E2BIG (7) だった
cat > "$out/tm.want" <<'TMEOF'
clk 100
pre-cut y
spawn 0
cut y
own-small y
path-max 256 256
path-noent -1 2
mkdir y
p254 0 0
p255 0 0
p256 -1 7
rc 0
TMEOF
runroot5 "$r" "$out/tm.out" 4194304 128
rc=$?
[ "$rc" -eq 0 ] && diff -u "$out/tm.want" "$out/tm.out" > "$out/tm.diff"
report $? "run: 子の時間が cutime へ入り，255 バイトの経路が stat を通る (kernel27 / libc25)"
[ -s "$out/tm.diff" ] && sed -n '4,$p' "$out/tm.diff"

section "第 10 部: 押し戻しの器 (pp19。docs/stage017-gcc.md 8.10)"

# **GCC の libiberty/regex がここで止まっていた。** 識別子の直後の 1 文字を
# 押し戻したまま置換結果のフレームを積むので，展開の入れ子 1 段ごとに
# 押し戻しが 1 つ溜まる。pp18 の器は 16 で，入れ子 15 段で 6 になる。
# pp19 は器を 256 にしただけである (stage017/pp19.sc)。
want=$(grep -Eo '^SHA-256: [0-9a-f]{64}' stage017/pp19.md | cut -d' ' -f2)
got=$(sha256sum tmp/build/pp19); got=${got%% *}
[ -n "$want" ] && [ "$want" = "$got" ]
report $? "build: pp19 の SHA-256 が stage017/pp19.md の記載値と一致"

r=$out/pbk
rm -rf "$r"
mkdir -p "$r/bin" "$r/s"
cp tmp/build/pp18 "$r/pp18"
cp tmp/build/pp19 "$r/pp19"
cp tmp/build/sh2.bin "$r/bin/sh2"
cp tmp/build/sh2.bin "$r/sh2"
# A0 から An まで 1 段ずつ展開させる入力。$1 = n
nest() {
    i=1
    echo '#define A0 nest_ok'
    while [ "$i" -le "$1" ]; do
        echo "#define A$i A$((i - 1))"
        i=$((i + 1))
    done
    echo "A$1"
}
for n in 14 15 60; do
    nest "$n" > "$r/s/c.c"
    sh tools/bundle.sh "$r/s/c.c" > "$r/n$n.b"
done
rm -rf "$r/s"
cat > "$r/go.sh" <<'EOF'
pp18 < n14.b > o18_14.txt
echo "pp18 14 $?"
pp18 < n15.b > o18_15.txt
echo "pp18 15 $?"
pp19 < n14.b > o19_14.txt
echo "pp19 14 $?"
grep nest_ok o18_14.txt
grep nest_ok o19_14.txt
pp19 < n15.b > o19_15.txt
echo "pp19 15 $?"
grep nest_ok o19_15.txt
pp19 < n60.b > o19_60.txt
echo "pp19 60 $?"
grep nest_ok o19_60.txt
EOF
printf 'sh2 go.sh\n' > "$r/boot"
# 期待: pp18 は 14 段まで通り 15 段で 6。pp19 は 60 段 (フレームの上限の
# 手前) まで通り，どちらも最後の置換結果 nest_ok を出す。14 段では pp18 と
# pp19 が同じ行を出す (器を広げただけで出力は変わらない)
cat > "$out/pbk.want" <<'PBKEOF'
pp18 14 0
pp18 15 6
pp19 14 0
nest_ok
nest_ok
pp19 15 0
nest_ok
pp19 60 0
nest_ok
PBKEOF
runroot3 "$r" "$out/pbk.out" 8388608 512
# 行末の空白は落として比べる。置換のたびに補いの空白が 1 個付くので，
# 段数ぶんの空白が並ぶ (前処理の結果としては正しい)
sed 's/ *$//' "$out/pbk.out" > "$out/pbk.norm"
diff -u "$out/pbk.want" "$out/pbk.norm" > "$out/pbk.diff"
report $? "run: pp18 は入れ子 15 段の展開で 6，pp19 は 60 段まで通る"
[ -s "$out/pbk.diff" ] && sed -n '4,$p' "$out/pbk.diff"

section "第 11 部: マクロ表の容量 (pp20。docs/stage017-gcc.md 8.11)"

# **GCC の gcc/ 本体の全単位がここで止まっていた。** 対象の記述を読むので
# マクロを 7,000〜15,000 個定義し，最長のマクロ名は 64 バイトある。pp19 の
# 表は 4096 個・名前 63 バイトまでである。pp20 は表を広げ，名前を
# ハッシュ表で引く (stage017/pp20.sc)
want=$(grep -Eo '^SHA-256: [0-9a-f]{64}' stage017/pp20.md | cut -d' ' -f2)
got=$(sha256sum tmp/build/pp20); got=${got%% *}
[ -n "$want" ] && [ "$want" = "$got" ]
report $? "build: pp20 の SHA-256 が stage017/pp20.md の記載値と一致"

r=$out/mtab
rm -rf "$r"
mkdir -p "$r/bin" "$r/s"
cp tmp/build/pp19 "$r/pp19"
cp tmp/build/pp20 "$r/pp20"
cp tmp/build/sh2.bin "$r/bin/sh2"
cp tmp/build/sh2.bin "$r/sh2"
# 5000 個のマクロ (最後のものが前のものを参照する) と，64 バイトの名前
L64=$(printf 'n%.0s' $(seq 1 64))
{
    i=0
    while [ "$i" -lt 5000 ]; do
        echo "#define M$i $i"
        i=$((i + 1))
    done
    echo "#define $L64 long_ok"
    echo "M4999 M0 $L64"
} > "$r/s/c.c"
sh tools/bundle.sh "$r/s/c.c" > "$r/m.b"
rm -rf "$r/s"
cat > "$r/go.sh" <<'EOF'
pp19 < m.b > o19.txt
echo "pp19 $?"
pp20 < m.b > o20.txt
echo "pp20 $?"
grep long_ok o20.txt
EOF
printf 'sh2 go.sh\n' > "$r/boot"
cat > "$out/mtab.want" <<'MTEOF'
pp19 6
pp20 0
4999 0 long_ok
MTEOF
runroot3 "$r" "$out/mtab.out" 8388608 512
# 空白の並びは 1 個にまとめて比べる (置換結果の後ろに補いの空白が付く)
sed 's/  */ /g; s/ *$//' "$out/mtab.out" > "$out/mtab.norm"
diff -u "$out/mtab.want" "$out/mtab.norm" > "$out/mtab.diff"
report $? "run: マクロ 5000 個と 64 バイトの名前を pp19 は 6 で拒み，pp20 は展開する"
[ -s "$out/mtab.diff" ] && sed -n '4,$p' "$out/mtab.diff"

# ---------------------------------------------------------------------------
# 第 8 部: configure が使う道具 (docs/stage017-gcc.md 5.5〜5.9)
#
# **物差しはホストの実装で，期待値は我々が書かない。** どの段も
# 同じ台本を両方に与えて出力を突き合わせる

section "sed --- 我々の OS の上でホストの sed と突き合わせる (5.5)"

# **我々の OS には正規表現が 1 つも無かった。** autoconf の configure は
# ほぼすべてを sed でやるので，4.2 はここで止まる。
#
# 測るのは我々が書いた期待値ではなく**ホストの sed の出力**である
# (tools/diffsed.sh)。台本は autoconf の configure が使う形を選んである。
# 走行は 1 回の起動に全件を詰めてある (1 分ほど)
if ! command -v sed > /dev/null 2>&1; then
    echo "   skip: ホストに sed が無い (突き合わせる相手がいない)"
else
    sh tools/diffsed.sh os > "$out/diffsed.log" 2>&1
    r=$?
    sed 's/^/   /' "$out/diffsed.log"
    [ "$r" -eq 0 ]
    report $? "diff: sed の出力が我々の OS とホストで一致する"
fi

section "道具 --- 我々の OS の道具をホストの同名の道具と突き合わせる (5.6)"

# grep (正規表現)・tr・expr・basename・dirname・wc・sort。**無いと
# configure は落ちるのではなく，空の値を掴んで進む**
if ! command -v tr > /dev/null 2>&1; then
    echo "   skip: ホストに tr が無い"
else
    sh tools/difftool.sh > "$out/difftool.log" 2>&1
    r=$?
    sed 's/^/   /' "$out/difftool.log"
    [ "$r" -eq 0 ]
    report $? "diff: 道具の出力が我々の OS とホストで一致する"
fi

section "経路展開 --- 我々のシェルの glob をホストのシェルと突き合わせる (5.9)"

# sh2 は glob を持たなかった。GCC の Makefile は `*.c` を使うので，
# **無いと落ちるのではなく語がそのまま残って進む**。同じ台本を両方の
# シェルに与えて測る (tools/diffglob.sh)
if [ -s tmp/build/sh5 ]; then
    sh tools/diffglob.sh os > "$out/diffglob.log" 2>&1
    r=$?
    sed 's/^/   /' "$out/diffglob.log"
    [ "$r" -eq 0 ]
    report $? "diff: 経路展開が我々の OS とホストで一致する"
else
    echo "   skip: tmp/build/sh5 が無い"
fi

section "awk --- 我々の OS の上でホストの awk と突き合わせる (5.8)"

# **awk は言語ひとつぶんある。** 我々が期待値を書くと我々の読み違いが
# そのまま期待値になるので，物差しはホストの awk である
# (tools/diffawk.sh)。config.status は awk 無しでは 1 行も書き出せない。
# 走行は 1 回の起動に全件を詰めてある (数分)
if ! command -v awk > /dev/null 2>&1; then
    echo "   skip: ホストに awk が無い (突き合わせる相手がいない)"
else
    sh tools/diffawk.sh os > "$out/diffawk.log" 2>&1
    r=$?
    sed 's/^/   /' "$out/diffawk.log"
    [ "$r" -eq 0 ]
    report $? "diff: awk の出力が我々の OS とホストで一致する"
fi

section "awk --- ホストと分かれる形 (値をここに書く。5.8)"

# `substr(s, m, n)` の m が 1 未満のとき，**POSIX の文言と gawk は
# 「位置 m〜m+n-1 のうち在るものだけ」を返す**ので substr("hello",0,3)
# は "he" になる。mawk は m を 1 に切り上げてから n 文字取るので "hel"。
#
# 我々は POSIX に合わせた。差分試験には置けないので，**値をここに直に
# 書く** —— 5.2 の「ホストは万能の物差しではない」の 2 例目である
if [ -s tmp/build/awk1 ] && [ -s tmp/build/kernel24.bin ]; then
    rm -rf "$out/awkposix"
    mkdir -p "$out/awkposix/root"
    cat > "$out/awkposix/root/p.awk" <<'AWKEOF'
BEGIN {
  print "[" substr("hello", 0, 3) "]"
  print "[" substr("hello", -1, 3) "]"
  print "[" substr("hello", 0) "]"
  print "[" substr("hello", 3, -1) "]"
}
AWKEOF
    cp tmp/build/awk1 "$out/awkposix/root/awk"
    cp tmp/build/sh2.bin "$out/awkposix/root/sh2"
    printf 'awk -f p.awk\necho @@end\n' > "$out/awkposix/root/go.sh"
    printf 'sh2 go.sh\n' > "$out/awkposix/root/boot"
    sh tools/sfs3.sh pack "$out/awkposix/root" "$out/awkposix/fs.img" \
        4194304 64 > /dev/null \
        && rm -f "$out/awkposix/ram" \
        && dd if=/dev/null of="$out/awkposix/ram" bs=1 seek=536870912 2> /dev/null \
        && dd if="$out/awkposix/fs.img" of="$out/awkposix/ram" bs=64K \
            oflag=seek_bytes seek=67108864 conv=notrunc 2> /dev/null \
        && STONE_QEMU_TIMEOUT=${STONE_QEMU_TIMEOUT:-300} \
            STONE_QEMU_RAMFILE="$out/awkposix/ram" STONE_QEMU_RAM=512M \
            sh tools/env.sh qemu tmp/build/kernel24.bin < /dev/null \
            > "$out/awkposix/run.out" 2>&1
    printf '[he]\n[h]\n[hello]\n[]\n' > "$out/awkposix/want"
    sed -n '/^\[/p' "$out/awkposix/run.out" > "$out/awkposix/got"
    cmp -s "$out/awkposix/want" "$out/awkposix/got"
    report $? "awk: substr の開始位置が 1 未満のとき POSIX の値を返す"
else
    echo "   skip: tmp/build/awk1 が無い"
fi

section "第 12 部: cc1 を組む道具 (ld18 / libc26 / kernel28。docs/stage017-gcc.md 8.15)"

# GCC の cc1 は 128 MB を超えるコードになり，ld17 では組めない
# (stage015/ld18.md)。cc1 をリンクして名指しされた libc の不足は libc26 で
# 足した (stage017/libc26.md)。ここでは小さなプログラムを遠距離呼出し
# (cc15ao 以降。alloca を呼んだ関数の戻りで返す) で訳し，ld18 で libc26 を
# **ライブラリの部品として**組んで kernel28 (fstat2) の上で走らせる。
# 期待値の意味は tests/stage017/user/l26x.c の註にある

# 根を sfs4 で詰めて kernel28 で走らせる。runroot5 とカーネルだけが違う
runroot6() {
    sh tools/sfs4.sh pack "$1" "$out/i6" "${3:-4194304}" "${4:-128}" \
            > /dev/null \
        && rm -f "$out/r6" \
        && dd if=/dev/null of="$out/r6" bs=1 seek=1073741824 2> /dev/null \
        && dd if="$out/i6" of="$out/r6" bs=64K oflag=seek_bytes \
            seek=536870912 conv=notrunc 2> /dev/null \
        && STONE_QEMU_RAMFILE="$out/r6" STONE_QEMU_RAM=1G \
            sh tools/env.sh qemu tmp/build/kernel28.bin < /dev/null \
            > "$2" 2>&1
}

r=$out/l26root
rm -rf "$r"; mkdir -p "$r"
ok=0
sh tools/bundle.sh stage017/libc26/include/*.h \
        "sys/time.h=stage017/libc26/include/sys/time.h" \
        "sys/times.h=stage017/libc26/include/sys/times.h" \
        "sys/stat.h=stage017/libc26/include/sys/stat.h" \
        "sys/types.h=stage017/libc26/include/sys/types.h" \
        tests/stage017/user/l26x.c \
    | sh tools/env.sh qemu tmp/build/pp16.bin > "$out/l26x.i" \
    && { printf '#pragma stone far_call\n'; cat "$out/l26x.i"; } \
        | sh tools/env.sh qemu tmp/build/cc15as.bin > "$out/l26x.o" \
    && sh tools/ld18.sh -o "$r/l26x" -L tmp/build/l26_*.o tmp/build/rt64.o \
        tmp/build/rtfp.o -N "$out/l26x.o" > "$out/l26x.ld" 2>&1 || ok=1
[ "$ok" -eq 0 ]
report $? "build: ld18 が libc26 をライブラリの部品として組む"
cp tmp/build/sh2.bin "$r/sh2"
printf 'l26x\necho "rc $?"\ncat y.txt\n' > "$r/go.sh"
printf 'sh2 go.sh\n' > "$r/boot"
cat > "$out/l26.want" <<'L26EOF'
tok [a] [b] [c]
cmp 1 1 1
frexp 750 6 -62500 -2
fstat 0 6 1 1
access 0 -1
asctime Sun Sep 16 01:03:52 1973
alloca 42000 50000
unlink 0 8 -1
excl -1 17 1 1 0 -1 0 0 1
misc 5 123 4096 1 3 3
qsort 0 3 6 2 5 8 1 4 7
fmt 0.01 0.12 2.5 2
rc 0
freopen y
L26EOF
runroot6 "$r" "$out/l26.out" 4194304 128
rc=$?
[ "$rc" -eq 0 ] && diff -u "$out/l26.want" "$out/l26.out" > "$out/l26.diff"
report $? "run: libc26 の関数が kernel28 の上で期待どおりに動く (ld18 / cc15as の遠距離呼出しと alloca の返却)"
[ -s "$out/l26.diff" ] && sed -n '4,$p' "$out/l26.diff"

want=$(grep -Eo '^SHA-256: [0-9a-f]{64}' stage017/pp21.md | cut -d' ' -f2)
got=$(sha256sum tmp/build/pp21); got=${got%% *}
[ "$want" = "$got" ]
report $? "build: pp21 の SHA-256 が stage017/pp21.md の記載値と一致 (指令行の器を 64 KiB へ広げた)"

section "第 13 部: RAM 2 GiB の配置 (kernel29。docs/stage017-gcc.md 8.15)"

# GCC の cc1 (イメージ 142 MB) は kernel28 のユーザ領域 256 MiB ではヒープが
# 約 115 MB しか残らず，gcc/insn-recog の -O2 で記憶域が尽きた。kernel29 は
# RAM を 2 GiB (0x8000_0000〜0xffff_ffff) にし，ユーザ領域を 1 GiB に
# 広げる。sfs の窓は 0xe000_0000 へ移り，RAM ファイルでは 0x6000_0000 から先

# 根を sfs4 で詰めて kernel29 で走らせる。runroot6 と配置だけが違う。
# $5 が空でなければ，詰めた後のイメージを書き換える関数として呼ぶ
runroot7() {
    sh tools/sfs4.sh pack "$1" "$out/i7" "${3:-4194304}" "${4:-128}" \
            > /dev/null \
        && { [ -z "${5:-}" ] || "$5" "$out/i7"; } \
        && rm -f "$out/r7" \
        && dd if=/dev/null of="$out/r7" bs=1 seek=2147483648 2> /dev/null \
        && dd if="$out/i7" of="$out/r7" bs=64K oflag=seek_bytes \
            seek=1610612736 conv=notrunc 2> /dev/null \
        && STONE_QEMU_RAMFILE="$out/r7" STONE_QEMU_RAM=2G \
            sh tools/env.sh qemu tmp/build/kernel29.bin < /dev/null \
            > "$2" 2>&1
}

# 第 12 部と同じ根を kernel29 で走らせる。syscall は変えていないので
# 期待値も同じである (spawn の退避領域も 0xc700_0000 から先へ移った)
rc=0
runroot7 "$out/l26root" "$out/l29.out" 4194304 128 \
    && diff -u "$out/l26.want" "$out/l29.out" > "$out/l29.diff" || rc=1
[ "$rc" -eq 0 ]
report $? "run: 第 12 部の libc26 のプログラムが kernel29 の上でも同じ結果になる"
[ -s "$out/l29.diff" ] && sed -n '4,$p' "$out/l29.diff"

# ユーザ領域が 1 GiB あること。48 MiB を 16 回取る (tests/stage017/user/bigheap.c)
r=$out/bhroot
rm -rf "$r"; mkdir -p "$r"
ok=0
sh tools/bundle.sh stage017/libc26/include/*.h tests/stage017/user/bigheap.c \
    | sh tools/env.sh qemu tmp/build/pp16.bin > "$out/bigheap.i" \
    && { printf '#pragma stone far_call\n'; cat "$out/bigheap.i"; } \
        | sh tools/env.sh qemu tmp/build/cc15as.bin > "$out/bigheap.o" \
    && sh tools/ld18.sh -o "$r/bigheap" -L tmp/build/l26_*.o tmp/build/rt64.o \
        tmp/build/rtfp.o -N "$out/bigheap.o" > "$out/bigheap.ld" 2>&1 || ok=1
[ "$ok" -eq 0 ]
report $? "build: bigheap を libc26 と組む"
cp tmp/build/sh2.bin "$r/sh2"
printf 'bigheap\n' > "$r/go.sh"
printf 'sh2 go.sh\n' > "$r/boot"
runroot7 "$r" "$out/bh29.out" 4194304 128
grep -qx 'heap 768 0 1' "$out/bh29.out"
report $? "run: kernel29 のヒープは 768 MiB を取れ，0x9600_0000 (kernel28 の上限) を超える"
# 同じプログラムを kernel28 で走らせると途中で malloc が NULL を返す
runroot6 "$r" "$out/bh28.out" 4194304 128
grep -Eq '^heap [0-9]+ 0 0$' "$out/bh28.out" && ! grep -qx 'heap 768 0 1' "$out/bh28.out"
report $? "run: 同じプログラムは kernel28 では 256 MiB の内で止まる (比べる相手)"
sed 's/^/   kernel28: /' "$out/bh28.out"

# **窓の上端 (0xffff_fff0〜0xffff_ffff) が RAM であること。** 窓いっぱい
# (512 MiB) のイメージを詰め，カーソル (頭の +16) を最後の 16 バイトへ
# 置く。ゲストが作るファイルはカーソルの位置に置かれるので，16 バイト
# 書けば RAM の最後の 16 バイトに入る。もう 1 バイト足すと ENOSPC になり，
# 0 番地へ回り込まない
topcur() {
    # 0x1fff_fff0 (リトルエンディアン)
    printf '\360\377\377\037' | dd of="$1" bs=1 seek=16 conv=notrunc 2> /dev/null
}
r=$out/toproot
rm -rf "$r"; mkdir -p "$r"
cp tmp/build/sh2.bin "$r/sh2"
printf 'echo 0123456789abcde > top.txt\necho x >> top.txt\ncat top.txt\n' > "$r/go.sh"
printf 'sh2 go.sh\n' > "$r/boot"
runroot7 "$r" "$out/top29.out" 536870912 32 topcur
top=$(dd if="$out/r7" bs=1 skip=2147483632 count=16 2> /dev/null)
[ "$(cat "$out/top29.out")" = "0123456789abcde" ] && [ "$top" = "0123456789abcde" ]
report $? "run: kernel29 は窓の最後の 16 バイト (RAM の上端) に書き，その先へは伸ばさない"
rm -f "$out/r7" "$out/i7"

# 窓 (512 MiB) より 1 バイト大きいイメージは kernel29 も 'S' で拒む。
# 上端の番地は 2^32 で定数にできないので，大きさ (SFSSZ) と比べる
sh tools/sfs4.sh pack "$out/s4rt" "$out/big7.img" 262144 32 > /dev/null 2>&1
printf '\001\000\000\040' | dd of="$out/big7.img" bs=1 seek=4 conv=notrunc 2> /dev/null
rm -f "$out/rbig7"
dd if=/dev/null of="$out/rbig7" bs=1 seek=2147483648 2> /dev/null
dd if="$out/big7.img" of="$out/rbig7" bs=64K oflag=seek_bytes \
    seek=1610612736 conv=notrunc 2> /dev/null
STONE_QEMU_RAMFILE="$out/rbig7" STONE_QEMU_RAM=2G \
    sh tools/env.sh qemu tmp/build/kernel29.bin < /dev/null \
    > "$out/big7.out" 2>&1 || true
grep -qx 'S' "$out/big7.out"
report $? "run: 窓を超える大きさのイメージは kernel29 も 'S' で拒む"
rm -f "$out/rbig7"

section "差分試験の OS 側 (libc を我々の OS の上でホストと突き合わせる)"

# **libc の不足は，我々が書いた期待値では出ない。** 我々は自分が使う
# 書き方しか試さないからである (cc15u と同じ構図)。前置部だけで走る
# 側は Stage 15 が見ているので，ここは libc を繋いで OS の上で走らせる
# 側だけを見る (docs/stage017-gcc.md 5.3)。
#
# 走行は 1 回の起動に全プローブを詰めてある (2 分ほど)
if ! command -v "${CC:-gcc}" > /dev/null 2>&1; then
    echo "   skip: ホストに ${CC:-gcc} が無い (突き合わせる相手がいない)"
else
    sh tools/diff17.sh os > "$out/diff17os.log" 2>&1
    r=$?
    sed 's/^/   /' "$out/diff17os.log"
    [ "$r" -eq 0 ]
    report $? "diff: libc の値が我々の OS とホストで一致する"
fi

section "案 A の測定の道具 (C++ の形を数える走査器)"

# tools/gcc7-ast.awk は clang の AST の文字の形を読む。clang も GCC 7 のソースも
# 無い環境でも，答の判っている小さな入力の AST を置いておけば数え方は
# 確かめられる (docs/stage017-gcc7.md)
awk -v src=/none -f tools/gcc7-ast.awk tests/stage017/fixtures/gcc7-ast.txt \
    | grep -v '^@file\|^@kind' | sed 's|tests/stage017/fixtures/||' \
    | LC_ALL=C sort > "$out/gcc7-ast.out"
diff -u tests/stage017/expected/gcc7-ast.txt "$out/gcc7-ast.out" > "$out/gcc7-ast.diff"
report $? "cxx: 使われた C++ の形と位置を，答のとおりに出す"
[ -s "$out/gcc7-ast.diff" ] && sed -n '4,$p' "$out/gcc7-ast.diff"

summary
