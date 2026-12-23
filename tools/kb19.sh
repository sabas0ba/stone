#!/bin/sh
# 補助プログラムを stone の上で上流の Makefile から組む (docs/stage019-linux.md 12.10)。
# KB19_ALL=1 なら Kbuild 全体 (vmlinux と Image。同 12.12) を組む。
#
#   kb19.sh ref <木>
#       ホストの基準。<木> に上流の木を写し，GNU make・ホストの gcc (HOSTCC)・
#       ホスト版の ncc (KB18_NCC) で木の中に組む (tools/kb18.sh run の
#       KB18_INTREE)。目標は下の goals
#   kb19.sh root <root> <木>
#       stone の root を作る。<木> は ref で組んだ木 (絶対の経路)。元のファイルと
#       道具を <木> と同じ絶対の経路に置く
#   kb19.sh run <木> <作業>
#       <作業>/root を作って stone の OS (kernel32) で回し，<作業>/res に取り出す
#   kb19.sh cmp <木> <取り出した木>
#       基準の木と stone で組んだ木の生成物を比べる
#
# KB19_ALL=1 の時は目標を vmlinux と Image に，上流の元のファイルの並びを
# stage019/kb19-all.files にし，run は像を 512 MiB (kernel32 の sfs の窓の
# 大きさ) 取って，時間切れを 12 時間にする (既定は 4 時間)。
#
# 設定は allnoconfig (KCONFIG_ALLCONFIG=stage019/rv32-stone.config)，make の
# 命令行に CONFIG_DTC= を渡す (12.1)。stone の上では上流の conf の代わりに
# kconf1 で allnoconfig と syncconfig を回してから make を走らせる (12.7)。
#
# root に置くもの (12.10):
#
#   tools/kconf19.sh root が置くもの
#                  sh6 (/bin/sh)，hcc，ncc の道具，Kconfig* のすべて，kconf1.c
#   /bin/make      mk21
#   /bin/bc        bc1
#   /bin/sed       sed4
#   /bin/gcc       hcc (Kbuild の HOSTCC は既定の gcc のまま)
#   <木>/kb18/bin/riscv32-stone-{gcc,ld,ar,nm,objcopy,objdump}
#                  /lib/ncc の道具を起動する台本。gcc は NCC_PREDEF と
#                  NCC_INCLUDE をホストの基準と同じ経路 (stage019 の下) にする
#   stage019/predef-rv32-gcc46.h・stage019/include・stage019/rv32-stone.config
#                  リポジトリと同じ絶対の経路
#   <木>/...       stage019/kb19-helpers.files に並べた上流の元のファイル
#   /kb19.sh       stone の上で回す台本 (結果を /kb19/status に書く)
#
# 先に sh tools/build.sh stage019 と sh tools/ncc19.sh host で組んでおく。
# stage019/kb19-helpers.files は ref の組立をホストの strace -ff で追い，開いた
# ファイルと読んだディレクトリの直下の通常ファイルを並べたものである。
set -eu

repo_root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
cd "$repo_root"
linux="$repo_root/docs/external/linux54"
acfg="$repo_root/stage019/rv32-stone.config"
if [ "${KB19_ALL:-0}" = 1 ]; then
    files=stage019/kb19-all.files
    goals="vmlinux Image"
    imgsize=536870912
    timeout=43200
else
    files=stage019/kb19-helpers.files
    goals="lib/crc32.o usr/initramfs_data.o"
    imgsize=67108864
    timeout=14400
fi
timestamp='Thu Jan  1 00:00:00 UTC 1970'

die() { echo "kb19.sh: $*" >&2; exit 1; }

abs_tree() {
    case $1 in /*) ;; *) die "<木> は絶対の経路で書く: $1" ;; esac
    [ -f "$1/Makefile" ] || die "基準の木が無い: $1 (kb19.sh ref)"
}

ref() {
    t=$1
    case $t in /*) ;; *) die "<木> は絶対の経路で書く: $t" ;; esac
    # 前処理と翻訳はホスト版の ncc と npp1 (stone の上と同じ道具をホストの cc で
    # 組んだもの)。依存の記録 (.missing-syscalls.d) の書式まで揃う
    [ -x tmp/npp1/ncc ] || die "tmp/npp1/ncc が無い (sh tools/ncc19.sh host)"
    KB18_INTREE=1 KB18_GOALS=$goals KB18_NCC="$repo_root/tmp/npp1/ncc" \
        sh tools/kb18.sh run "$t" allnoconfig \
        KCONFIG_ALLCONFIG="$acfg" CONFIG_DTC=
}

install_root() {
    r=$1; t=$2
    abs_tree "$t"
    for f in mk21 bc1 sed4 hcc nar1; do
        [ -f "tmp/build/$f" ] || die "tmp/build/$f が無い (sh tools/build.sh stage019)"
    done
    cross="$t/kb18/bin/riscv32-stone-"
    sh tools/kconf19.sh root "$r" "$t" "$cross"
    r=$(CDPATH='' cd -- "$r" && pwd)
    cp tmp/build/mk21 "$r/bin/make"
    cp tmp/build/bc1 "$r/bin/bc"
    cp tmp/build/sed4 "$r/bin/sed"
    cp "$r/bin/hcc" "$r/bin/gcc"
    cp tmp/build/nar1 "$r/lib/ncc/nar1"

    # 処理系の資料はホストの基準 (tools/kb18cc.sh) と同じ経路に置く。
    # 命令行の -isystem と依存の記録に経路が残るため
    s="$r$repo_root/stage019"
    mkdir -p "$s/include"
    cp stage019/predef-rv32-gcc46.h stage019/rv32-stone.config "$s/"
    cp -R stage019/include/. "$s/include/"
    find "$s/include" -name '*.license' -exec rm -f {} +
    printf '#!/bin/sh\nNCC_PREDEF="%s" NCC_INCLUDE="%s" exec /lib/ncc/ncc "$@"\n' \
        "$repo_root/stage019/predef-rv32-gcc46.h" "$repo_root/stage019/include" > "$r${cross}gcc"
    printf '#!/bin/sh\nexec /lib/ncc/nar1 "$@"\n' > "$r${cross}ar"

    # 上流の元のファイル。木の中の基準の組立てが開いたものと，中を読んだ
    # ディレクトリの直下のファイル
    while read -r f; do
        mkdir -p "$(dirname "$r$t/$f")"
        cp "$linux/$f" "$r$t/$f"
    done < "$files"

    mkdir -p "$r/kb19" "$r$t/kb18"
    cat > "$r/kb19.sh" <<EOT
# 補助プログラムを上流の Makefile から組む (tools/kb19.sh が作る)
st() { echo "\$1 \$2" >> /kb19/status; }
/bin/sh /kconf1.sh build > /kb19/kconf1.out 2>&1
st kconf1 \$?
/bin/sh /kconf1.sh run $t allnoconfig srctree=. KCONFIG_ALLCONFIG=$acfg > /kb19/allnoconfig.out 2>&1
st allnoconfig \$?
/bin/sh /kconf1.sh run $t syncconfig srctree=. > /kb19/syncconfig.out 2>&1
st syncconfig \$?
cd $t
env -i PATH=/bin HOME=/ "KBUILD_BUILD_TIMESTAMP=$timestamp" \\
    KBUILD_BUILD_USER=stone KBUILD_BUILD_HOST=stone \\
    make -k ARCH=riscv CROSS_COMPILE=$cross CONFIG_DTC= V=1 $goals > $t/kb18/build.out 2>&1
st make \$?
EOT
    echo 'bin/sh kb19.sh > kb19/out 2> kb19/err' > "$r/go.sh"
}

run() {
    t=$1; w=$2
    abs_tree "$t"
    rm -rf "$w"
    mkdir -p "$w"
    install_root "$w/root" "$t"
    OS18_KERNEL=kernel32.bin OS18_MAXENT=$(($(find "$w/root" | wc -l) + 4096)) \
        OS18_IMGSIZE=$imgsize \
        STONE_QEMU_TIMEOUT=${STONE_QEMU_TIMEOUT:-$timeout} \
        sh tools/os18.sh run "$w/root" "$w/res"
    [ -f "$w/res/kb19/status" ] || die "stone の上の台本が終わらなかった ($w/res.console)"
    cat "$w/res/kb19/status"
    # 4 つ (kconf1・allnoconfig・syncconfig・make) がどれも状態 0 なら成功
    [ "$(grep -c ' 0$' "$w/res/kb19/status")" -eq 4 ]
}

# 木の中のファイルの一覧 (kb18/ を除く)
tree_list() {
    (cd "$1" && find . -path ./kb18 -prune -o \( -type f -o -type l \) -print) | sed 's|^\./||' | sort
}

# ホストの gcc と stone の hcc で中身が違うもの。補助プログラムとその .o，
# それらの依存の記録 (処理系の見出しの経路が入る)
hostprog() {
    case $1 in
    scripts/basic/fixdep | scripts/basic/.fixdep.cmd) return 0 ;;
    scripts/mod/mk_elfconfig | scripts/mod/.mk_elfconfig.cmd) return 0 ;;
    scripts/mod/modpost | scripts/mod/.modpost.cmd) return 0 ;;
    scripts/mod/modpost.o | scripts/mod/.modpost.o.cmd) return 0 ;;
    scripts/mod/file2alias.o | scripts/mod/.file2alias.o.cmd) return 0 ;;
    scripts/mod/sumversion.o | scripts/mod/.sumversion.o.cmd) return 0 ;;
    lib/gen_crc32table | lib/.gen_crc32table.cmd) return 0 ;;
    usr/gen_init_cpio | usr/.gen_init_cpio.cmd) return 0 ;;
    esac
    return 1
}

cmp_trees() {
    a=$1; b=$2
    [ -d "$a" ] || die "基準の木が無い: $a"
    [ -d "$b" ] || die "取り出した木が無い: $b"
    w=$(mktemp -d)
    (cd "$linux" && find . -path ./.git -prune -o \( -type f -o -type l \) -print) \
        | sed 's|^\./||' | sort > "$w/src"
    tree_list "$a" | comm -23 - "$w/src" > "$w/a"
    tree_list "$b" | comm -23 - "$w/src" > "$w/b"
    bad=0
    # 上流の conf とその部品は stone では組まない (kconf1 で置き換える。12.1)
    grep -v '^scripts/kconfig/' "$w/a" > "$w/a2" || true
    if ! cmp -s "$w/a2" "$w/b"; then
        echo "生成物の名前が違う (< 基準 > stone):"
        diff "$w/a2" "$w/b" || true
        bad=1
    fi
    same=0; host=0
    while read -r f; do
        [ -f "$b/$f" ] || continue
        if hostprog "$f"; then
            host=$((host + 1))
            continue
        fi
        if [ "$f" = scripts/mod/elfconfig.h ]; then
            # stone は ILP32 なので HOST_ELFCLASS だけが違う (12.6)
            grep -v HOST_ELFCLASS "$a/$f" > "$w/e1"
            grep -v HOST_ELFCLASS "$b/$f" > "$w/e2"
            if cmp -s "$w/e1" "$w/e2"; then
                same=$((same + 1))
            else
                echo "違う: $f"
                bad=1
            fi
            continue
        fi
        if cmp -s "$a/$f" "$b/$f"; then
            same=$((same + 1))
        else
            echo "違う: $f"
            bad=1
        fi
    done < "$w/a2"
    rm -rf "$w"
    echo "kb19.sh: 一致 $same 個，補助プログラムとその記録 $host 個"
    return $bad
}

case "${1:-}" in
ref)
    [ $# -eq 2 ] || die "使い方: kb19.sh ref <木>"
    ref "$2"
    ;;
root)
    [ $# -eq 3 ] || die "使い方: kb19.sh root <root> <木>"
    install_root "$2" "$3"
    ;;
run)
    [ $# -eq 3 ] || die "使い方: kb19.sh run <木> <作業>"
    run "$2" "$3"
    ;;
cmp)
    [ $# -eq 3 ] || die "使い方: kb19.sh cmp <木> <取り出した木>"
    cmp_trees "$2" "$3"
    ;;
*)
    die "使い方: kb19.sh {ref <木> | root <root> <木> | run <木> <作業> | cmp <木> <取り出した木>}"
    ;;
esac
