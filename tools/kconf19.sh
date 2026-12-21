#!/bin/sh
# kconf1 を stone の上で組んで走らせる root を作る (docs/stage019-linux.md 12.7)。
#
#   kconf19.sh root <root> <srctree> <CROSS_COMPILE>
#
# <root> に置くもの:
#
#   /bin/sh             sh6 (tmp/build/sh6)
#   /bin/hcc, /lib/hcc  tools/hcc19.sh root
#   /lib/ncc            ncc と道具 (ncc・npp1・ncc1・nas1・nld1・nobj1)，処理系の
#                       前定義 predef.h，見出し include/ (stage019/include)
#   <CROSS_COMPILE>gcc・ld・nm・objcopy・objdump
#                       /lib/ncc の道具を起動する台本。ホストと同じ絶対経路に置く
#   <srctree>/...       Kconfig* のすべてと，それが $(srctree)/scripts/ で呼ぶ台本。
#                       ホストと同じ絶対経路に置く
#   /kconf1.c           stage019/kconf1.c
#   /kconf1.sh          kconf1 を組む・走らせる台本 (下)
#   /tmp                mktemp の置き場
#
# /kconf1.sh の使い方 (stone の上で):
#
#   /bin/sh /kconf1.sh build                          /bin/kconf1 を hcc で組む
#   /bin/sh /kconf1.sh run <dir> <目標> [変数=値...]  <dir> で kconf1 -s --<目標> Kconfig
#
# run は Kbuild が conf に渡す環境 (Kconfig が参照するもの) を整える。ARCH と
# SRCARCH は riscv，KERNELVERSION は <srctree>/Makefile から，CC・LD・NM・OBJCOPY は
# <CROSS_COMPILE> の道具，HOSTCC・HOSTCXX は上流の Makefile の既定の gcc・g++，
# CC_VERSION_TEXT は上流と同じく `$(CC) --version` の 1 行目である。<変数=値> は
# KCONFIG_ALLCONFIG などを足す。
#
# 先に sh tools/build.sh stage019 で組んでおく。<root> は repo の根からの経路か
# 絶対の経路で書く。<srctree> と <CROSS_COMPILE> は絶対の経路で書く。
set -eu

repo_root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
cd "$repo_root"

die() { echo "kconf19.sh: $*" >&2; exit 1; }

install_root() {
    r=$1; src=$2; cross=$3
    case $src in /*) ;; *) die "<srctree> は絶対の経路で書く: $src" ;; esac
    case $cross in /*) ;; *) die "<CROSS_COMPILE> は絶対の経路で書く: $cross" ;; esac
    [ -f "$src/Makefile" ] || die "Linux のソースが無い: $src"
    for f in sh6 ncc npp1 ncc1 nas1 nld1 nobj1; do
        [ -f "tmp/build/$f" ] || die "tmp/build/$f が無い (sh tools/build.sh stage019)"
    done
    mkdir -p "$r"
    r=$(CDPATH='' cd -- "$r" && pwd)
    mkdir -p "$r/bin" "$r/tmp" "$r/lib/ncc/include" "$(dirname "$r$cross")"
    cp tmp/build/sh6 "$r/bin/sh"
    sh tools/hcc19.sh root "$r"
    cp stage019/kconf1.c "$r/kconf1.c"

    for f in ncc npp1 ncc1 nas1 nld1 nobj1; do
        cp "tmp/build/$f" "$r/lib/ncc/$f"
    done
    cp stage019/predef-rv32-gcc46.h "$r/lib/ncc/predef.h"
    cp -R stage019/include/. "$r/lib/ncc/include/"
    find "$r/lib/ncc/include" -name '*.license' -exec rm -f {} +
    printf '#!/bin/sh\nexec /lib/ncc/ncc "$@"\n' > "$r${cross}gcc"
    printf '#!/bin/sh\nexec /lib/ncc/nld1 "$@"\n' > "$r${cross}ld"
    for x in nm objcopy objdump; do
        printf '#!/bin/sh\nexec /lib/ncc/nobj1 %s "$@"\n' "$x" > "$r${cross}$x"
    done

    # Kconfig の木。ARCH ごとの arch/*/Kconfig も含めてすべて写す
    (cd "$src" && find . -name 'Kconfig*' -type f) | sed 's|^\./||' > "$r/kconf1.files"
    (cd "$src" && xargs grep -ho '\$(srctree)/scripts/[A-Za-z0-9_./-]*' < "$r/kconf1.files") \
        | sed 's|^\$(srctree)/||' | sort -u >> "$r/kconf1.files"
    while read -r f; do
        mkdir -p "$(dirname "$r$src/$f")"
        cp "$src/$f" "$r$src/$f"
    done < "$r/kconf1.files"
    rm -f "$r/kconf1.files"

    v=$(sed -n 's/^VERSION = //p' "$src/Makefile")
    p=$(sed -n 's/^PATCHLEVEL = //p' "$src/Makefile")
    s=$(sed -n 's/^SUBLEVEL = //p' "$src/Makefile")
    e=$(sed -n 's/^EXTRAVERSION =[[:space:]]*//p' "$src/Makefile")
    cat > "$r/kconf1.sh" <<EOT
# kconf1 を組む・走らせる (tools/kconf19.sh が作る)
case "\$1" in
build)
    /bin/hcc -O2 -std=gnu89 -o /bin/kconf1 /kconf1.c
    ;;
run)
    dir=\$2; t=\$3; shift 3
    cd "\$dir" || exit 1
    cc=${cross}gcc
    ccv=\$(\$cc --version 2> /dev/null | head -n 1)
    env ARCH=riscv SRCARCH=riscv KERNELVERSION=$v.$p.$s$e srctree=$src \\
        CC=\$cc LD=${cross}ld NM=${cross}nm OBJCOPY=${cross}objcopy \\
        HOSTCC=gcc HOSTCXX=g++ "CC_VERSION_TEXT=\$ccv" "\$@" \\
        /bin/kconf1 -s --\$t Kconfig
    ;;
*)
    echo "kconf1.sh: build | run <dir> <目標> [変数=値...]" >&2
    exit 2
    ;;
esac
EOT
}

case "${1:-}" in
root)
    [ $# -eq 4 ] || die "使い方: kconf19.sh root <root> <srctree> <CROSS_COMPILE>"
    install_root "$2" "$3" "$4"
    ;;
*)
    die "使い方: kconf19.sh root <root> <srctree> <CROSS_COMPILE>"
    ;;
esac
