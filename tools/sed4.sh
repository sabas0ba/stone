#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# sed4 (stage019/sed4.c) の確かめの駆動 (docs/stage019-linux.md 12.8 節)。
#
#   sed4.sh host               ホスト版を tmp/sed4/sed4 に組む
#   sed4.sh check-host <作業>  tests/stage019/sed の場合をホスト版の sed4 で走らせる
#   sed4.sh stone <作業>       同じ場合を stone の OS の上の sed4 で走らせる
#   sed4.sh expect             期待をホストの GNU sed で作り直す
#
# 場合 <名前> は，引数を 1 行に 1 つずつ並べた <名前>.args と，標準入力に
# 渡す <名前>.in (無ければ空) から成る。引数の中のファイルの名前は
# tests/stage019/sed から見た名前である。標準出力を <作業>/<名前>.out に，
# 終了状態を <作業>/<名前>.st に置く。期待 <名前>.expect はホストの
# GNU sed 4.9 で `env -i PATH=/usr/bin:/bin sed <引数> < <名前>.in` として作った。
#
# stone の上では sh6 を /bin/sh に，sed4 を /bin/sed に置き，場合ごとの命令を
# 並べた run.sh を sh6 で走らせる。場合は `sed` の名前で呼ぶので，sh6 が
# PATH から /bin/sed を探すことも同時に見る。続けて PATH の引き方を見る
# 命令を走らせ，その出力を <作業>/path.out に置く (sh6。12.8 節):
#
#   command -v sed          PATH=/bin で /bin/sed と答える
#   PATH を消して sed       PATH が無ければ /bin を探す
#   PATH=/nowhere sed       見つからなければ 127
#   PATH=/t/bin2:/bin hello PATH の先の #! の無い台本を /bin/sh で読む
#   ./hello                 斜線を含む名前は PATH を引かない
#
# 標準出力は端末に出して console から場合ごとに切り出す (tools/bc1.sh と
# 同じ)。標準エラーはファイルに受けて，走らせた後の根から写す。
set -eu

repo_root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
cd "$repo_root"
HOSTCC=${HOSTCC:-gcc}
t=tests/stage019/sed

die() { echo "sed4.sh: $*" >&2; exit 1; }

cases() {
    for f in "$t"/*.args; do
        n=${f##*/}
        echo "${n%.args}"
    done
}

build_host() {
    mkdir -p tmp/sed4
    "$HOSTCC" -std=c89 -pedantic -Wall -Wextra -Werror -Wno-unused-but-set-variable -O1 -Istage017 \
        -o tmp/sed4/sed4 stage019/sed4.c stage017/re2.c
    echo "built tmp/sed4/sed4" >&2
}

# 場合を 1 つ走らせる: run_one <sed> <名前> <作業>。<作業> は絶対の経路
run_one() {
    in=/dev/null
    [ -f "$t/$2.in" ] && in=$repo_root/$t/$2.in
    sedp=$1
    name=$2
    work=$3
    set --
    while IFS= read -r a; do set -- "$@" "$a"; done < "$t/$name.args"
    st=0
    (cd "$t" && env -i PATH=/usr/bin:/bin "$sedp" "$@" < "$in" \
        > "$work/$name.out" 2> "$work/$name.err") || st=$?
    echo "$st" > "$work/$name.st"
}

check_host() {
    work=$1
    [ -x tmp/sed4/sed4 ] || die "ホスト版が無い: tmp/sed4/sed4 (sh tools/sed4.sh host)"
    rm -rf "$work"
    mkdir -p "$work"
    work=$(CDPATH='' cd -- "$work" && pwd)
    for n in $(cases); do
        run_one "$repo_root/tmp/sed4/sed4" "$n" "$work"
    done
}

# 1 つの語を sh の単一引用で書く
quote() {
    printf "'%s'" "$(printf '%s' "$1" | sed "s/'/'\\\\''/g")"
}

stone() {
    work=$1
    for f in sed4 sh6 sh2.bin kernel32.bin; do
        [ -s "tmp/build/$f" ] || die "stone の生成物が無い: tmp/build/$f (sh tools/build.sh stage019)"
    done
    rm -rf "$work"
    mkdir -p "$work/root/bin" "$work/root/t/bin2"
    cp tmp/build/sh6 "$work/root/bin/sh"
    cp tmp/build/sed4 "$work/root/bin/sed"
    : > "$work/root/t/empty"
    printf 'echo hello from script\n' > "$work/root/t/bin2/hello"
    printf 'echo hello from cwd\n' > "$work/root/t/hello"
    for f in "$t"/*; do
        case "$f" in
        *.expect|*.license) ;;
        *) cp "$f" "$work/root/t/" ;;
        esac
    done
    {
        echo "PATH=/bin"
        echo "export PATH"
        echo "cd /t"
        for n in $(cases); do
            in=empty
            [ -f "$t/$n.in" ] && in=$n.in
            line=sed
            while IFS= read -r a; do line="$line $(quote "$a")"; done < "$t/$n.args"
            echo "echo \"== $n\""
            printf '%s < %s 2> %s.err\n' "$line" "$in" "$n"
            echo 'echo "st=$?"'
        done
        echo 'echo "== path"'
        echo 'command -v sed'
        echo '(unset PATH; echo a | sed s/a/b/)'
        echo 'PATH=/nowhere sed p < empty 2> path.err; echo "st=$?"'
        echo 'PATH=/t/bin2:/bin hello'
        echo './hello'
        echo 'echo "== end"'
    } > "$work/root/t/run.sh"
    echo "/bin/sh /t/run.sh" > "$work/root/go.sh"
    OS18_KERNEL=kernel32.bin sh tools/os18.sh run "$work/root" "$work/out"
    for n in $(cases); do
        sed -n "/^== $n\$/,/^== /p" "$work/out.console" | sed '1d;$d' > "$work/$n.all"
        sed '$d' "$work/$n.all" > "$work/$n.out"
        sed -n '$s/^st=//p' "$work/$n.all" > "$work/$n.st"
        cp "$work/out/t/$n.err" "$work/$n.err" 2> /dev/null || : > "$work/$n.err"
    done
    sed -n '/^== path$/,/^== end$/p' "$work/out.console" | sed '1d;$d' > "$work/path.out"
}

# 期待をホストの GNU sed で作り直す
expect() {
    work=$repo_root/tmp/sed4/expect
    rm -rf "$work"
    mkdir -p "$work"
    for n in $(cases); do
        run_one /usr/bin/sed "$n" "$work"
        [ "$(cat "$work/$n.st")" = 0 ] || die "$n: GNU sed が失敗した"
        cp "$work/$n.out" "$t/$n.expect"
    done
    env -i PATH=/usr/bin:/bin sed --version | head -n 1 >&2
}

cmd=${1:-}
case "$cmd" in
host) build_host ;;
check-host)
    [ $# -eq 2 ] || die "check-host <作業の置き場>"
    check_host "$2"
    ;;
stone)
    [ $# -eq 2 ] || die "stone <作業の置き場>"
    stone "$2"
    ;;
expect) expect ;;
*)
    echo "usage: sed4.sh {host | check-host <作業の置き場> | stone <作業の置き場> | expect}" >&2
    exit 2
    ;;
esac
