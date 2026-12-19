#!/bin/sh
# hcc (stage019/hcc.c) を stone の root に置く (docs/stage019-linux.md 12.6)。
#
#   hcc19.sh root <root>   <root>/bin/hcc と <root>/lib/hcc を作る
#
# <root>/lib/hcc には hcc が起動する道具と libc29 を置く。
#
#   npp1     前処理器 (tmp/build/npp1)
#   cc15at   訳し (tmp/build/cc15atcmd。cc15at を OS のコマンドにしたもの)
#   ld17     結合 (tmp/build/ld17cmd)
#   include/ libc29 の見出し (.license を除く)
#   obj/     libc29 の部品 (l29_src_morecore.o を除く。posix_morecore と
#            名前がぶつかるため) と rt64.o・rtfp.o
#
# 先に sh tools/build.sh stage019 で組んでおく。<root> は repo の根からの経路か
# 絶対の経路で書く。
set -eu

repo_root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
cd "$repo_root"

die() { echo "hcc19.sh: $*" >&2; exit 1; }

install_root() {
    r=$1
    for f in hcc npp1 cc15atcmd ld17cmd rt64.o rtfp.o; do
        [ -f "tmp/build/$f" ] || die "tmp/build/$f が無い (sh tools/build.sh stage019)"
    done
    lib=$r/lib/hcc
    rm -rf "$lib"
    mkdir -p "$r/bin" "$lib/include" "$lib/obj"
    cp tmp/build/hcc "$r/bin/hcc"
    cp tmp/build/npp1 "$lib/npp1"
    cp tmp/build/cc15atcmd "$lib/cc15at"
    cp tmp/build/ld17cmd "$lib/ld17"
    (cd stage019/libc29/include && find . -type f ! -name '*.license') | while read -r f; do
        mkdir -p "$lib/include/$(dirname "$f")"
        cp "stage019/libc29/include/$f" "$lib/include/$f"
    done
    for o in tmp/build/l29_*.o; do
        [ "$o" = tmp/build/l29_src_morecore.o ] || cp "$o" "$lib/obj/"
    done
    cp tmp/build/rt64.o tmp/build/rtfp.o "$lib/obj/"
}

case "${1:-}" in
root)
    [ $# -eq 2 ] || die "使い方: hcc19.sh root <root>"
    install_root "$2"
    ;;
*)
    die "使い方: hcc19.sh root <root>"
    ;;
esac
