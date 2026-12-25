#!/bin/sh
# stone で組んだ Linux を起動する (docs/stage019-linux.md 13 章，S6)。
#
#   boot19.sh build <stone の木> <作業>
#       stone の OS (kernel32) の上で SBI (sbi1)・init (init1)・initramfs を組み，
#       <作業>/res に取り出す。initramfs は <stone の木> の usr/gen_init_cpio
#       (stone の上の Kbuild が hcc で組んだもの) で作る
#   boot19.sh cmp <ホストの木> <作業>
#       取り出した SBI と init をホストの組立 (tools/boot18.sh build) とバイト単位で
#       比べ，initramfs を <ホストの木> の usr/gen_init_cpio (ホストの gcc で
#       組んだもの) が同じ一覧と同じ init から作るものと比べる
#   boot19.sh run <stone の木> <作業>
#       <stone の木> の arch/riscv/boot/Image を，<作業>/res の SBI と initramfs で
#       QEMU virt (rv32) に起動する。console は <作業>/console.log
#
# <stone の木> は tools/kb19.sh run が取り出した木 (<作業>/res<木>)。build には
# usr/gen_init_cpio だけが要るので，補助プログラムの段 (KB19_ALL なし) の木でも
# よい。run には KB19_ALL=1 の木 (Image がある) が要る。
#
# stone の上の組み方は Stage 18 の tools/boot18.sh と同じ: npp1 で前処理し
# (-E -P -undef -nostdinc。処理系の前定義を与えない)，ncc1 で訳し，nas1 で
# 組み立て，nld1 で結合する。gen_init_cpio には -t 0 を与える (ディレクトリと
# 装置の項の時刻。ファイルの項は init の更新時刻が入る)。
#
# 起動の形は boot18.sh run と同じ: -bios に SBI の ELF を，-kernel に Image を，
# -initrd に cpio を渡す。init は syscall を確かめて reboot(POWER_OFF) で電源を
# 切り，SBI の shutdown が test finisher に書いて QEMU が終了コード 0 で止まる。
#
# 先に sh tools/build.sh stage019 で組んでおく。cmp には sh tools/boot18.sh build
# <ホストの木> を済ませておく。
set -eu

repo_root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
cd "$repo_root"

die() { echo "boot19.sh: $*" >&2; exit 1; }

# stone の上で組むもの (ホストの tools/boot18.sh build と同じ名前)
outs="sbi1.elf init initramfs.cpio"

install_root() {
    r=$1; kt=$2
    [ -s "$kt/usr/gen_init_cpio" ] || die "gen_init_cpio が無い: $kt/usr (tools/kb19.sh run)"
    for f in sh6 npp1 ncc1 nas1 nld1 kernel32.bin; do
        [ -f "tmp/build/$f" ] || die "tmp/build/$f が無い (sh tools/build.sh stage019)"
    done
    mkdir -p "$r/bin" "$r/lib/ncc" "$r/src" "$r/boot19"
    cp tmp/build/sh6 "$r/bin/sh"
    for f in npp1 ncc1 nas1 nld1; do
        cp "tmp/build/$f" "$r/lib/ncc/$f"
    done
    cp "$kt/usr/gen_init_cpio" "$r/bin/gen_init_cpio"
    for f in sbi1s.s sbi1.c init1s.s init1.c init1.lds; do
        cp "stage018/$f" "$r/src/$f"
    done
    # 一覧は boot18.sh build と同じ 3 項。init の置き場だけが違う
    {
        echo "dir /dev 0755 0 0"
        echo "nod /dev/console 0600 0 0 c 5 1"
        echo "file /init /boot19/init 0755 0 0"
    } > "$r/src/initramfs.list"
    cat > "$r/boot19.sh" <<'EOT'
# SBI・init・initramfs を組む (tools/boot19.sh が作る)
st() { echo "$1 $2" >> /boot19/status; }
n=/lib/ncc
b=/boot19
cc() {
    $n/npp1 -E -P -undef -nostdinc -x c /src/$1.c -o $b/$1.o.i \
        && $n/ncc1 -o $b/$1.o.s $b/$1.o.i \
        && $n/nas1 -o $b/$1.o $b/$1.o.s
}
$n/nas1 -o $b/sbi1s.o /src/sbi1s.s
st sbi1s $?
cc sbi1
st sbi1 $?
$n/nld1 -o $b/sbi1.elf $b/sbi1s.o $b/sbi1.o
st sbi1.elf $?
$n/nas1 -o $b/init1s.o /src/init1s.s
st init1s $?
cc init1
st init1 $?
$n/nld1 -T /src/init1.lds -o $b/init $b/init1s.o $b/init1.o
st init $?
/bin/gen_init_cpio -t 0 /src/initramfs.list > $b/initramfs.cpio
st initramfs $?
EOT
    echo 'bin/sh boot19.sh > boot19/out 2> boot19/err' > "$r/go.sh"
}

build() {
    kt=$1; w=$2
    rm -rf "$w"
    mkdir -p "$w"
    install_root "$w/root" "$kt"
    OS18_KERNEL=kernel32.bin sh tools/os18.sh run "$w/root" "$w/res"
    [ -f "$w/res/boot19/status" ] || die "stone の上の台本が終わらなかった ($w/res.console)"
    cat "$w/res/boot19/status"
    # 7 つ (sbi1s・sbi1・sbi1.elf・init1s・init1・init・initramfs) がどれも状態 0
    [ "$(grep -c ' 0$' "$w/res/boot19/status")" -eq 7 ] || die "stone の上で組めなかった ($w/res/boot19/err)"
    for f in $outs; do
        [ -s "$w/res/boot19/$f" ] || die "$f が空か無い"
    done
}

cmp_host() {
    ht=$1; w=$2
    b="$w/res/boot19"
    [ -x "$ht/usr/gen_init_cpio" ] || die "ホストの gen_init_cpio が無い: $ht/usr"
    for f in sbi1.elf init; do
        [ -s "tmp/boot18/$f" ] || die "tmp/boot18/$f が無い (sh tools/boot18.sh build <ホストの木>)"
    done
    bad=0
    for f in sbi1.o.s init1.o.s sbi1.elf init; do
        if cmp -s "tmp/boot18/$f" "$b/$f"; then
            echo "一致: $f"
        else
            echo "違う: $f"
            bad=1
        fi
    done
    # ホストの gen_init_cpio に stone で組んだ init (更新時刻は sfs4 から
    # 取り出した時に戻してある) を同じ一覧で渡す
    sed "s|/boot19/init|$repo_root/$b/init|" "$w/root/src/initramfs.list" > "$w/host.list"
    "$ht/usr/gen_init_cpio" -t 0 "$w/host.list" > "$w/host.cpio"
    if cmp -s "$w/host.cpio" "$b/initramfs.cpio"; then
        echo "一致: initramfs.cpio"
    else
        echo "違う: initramfs.cpio"
        bad=1
    fi
    return $bad
}

run() {
    kt=$1; w=$2
    img="$kt/arch/riscv/boot/Image"
    [ -s "$img" ] || die "Image が無い: $img (KB19_ALL=1 tools/kb19.sh run)"
    for f in sbi1.elf initramfs.cpio; do
        [ -s "$w/res/boot19/$f" ] || die "$f が無い (boot19.sh build)"
    done
    # コンテナの中の QEMU にはリポジトリからの相対経路で渡す
    rel() {
        case $1 in
        "$repo_root"/*) echo "${1#"$repo_root"/}" ;;
        /*) die "リポジトリの外の経路は渡せない: $1" ;;
        *) echo "$1" ;;
        esac
    }
    i=$(rel "$img")
    s=$(rel "$w/res/boot19/sbi1.elf")
    c=$(rel "$w/res/boot19/initramfs.cpio")
    set +e
    sh tools/env.sh run timeout 300 qemu-system-riscv32 -M virt -m 128M -smp 1 \
        -display none -monitor none -serial stdio -no-reboot \
        -bios "$s" -kernel "$i" -initrd "$c" \
        -append "earlycon=sbi console=hvc0 rdinit=/init" \
        < /dev/null > "$w/console.log" 2>&1
    rc=$?
    set -e
    echo "boot19.sh: QEMU の終了コード $rc (console: $w/console.log)" >&2
    [ $rc -eq 0 ] || return $rc
    con="$w/console.log"
    grep -q '^Linux version 5\.4\.302' "$con" || die "カーネルの版の行が無い"
    grep -q '^Run /init as init process' "$con" || die "/init を走らせていない"
    [ "$(grep -c '^init: ok ' "$con")" -eq 8 ] || die "init の確かめが 8 つ通っていない"
    ! grep -q '^init: FAIL' "$con" || die "init の確かめが失敗した"
    grep -q '^stone sbi: shutdown' "$con" || die "SBI の shutdown に届いていない"
    echo "boot19.sh: init の 8 つの確かめが通り，電源を切った" >&2
}

case "${1:-}" in
build)
    [ $# -eq 3 ] || die "使い方: boot19.sh build <stone の木> <作業>"
    build "$2" "$3"
    ;;
cmp)
    [ $# -eq 3 ] || die "使い方: boot19.sh cmp <ホストの木> <作業>"
    cmp_host "$2" "$3"
    ;;
run)
    [ $# -eq 3 ] || die "使い方: boot19.sh run <stone の木> <作業>"
    run "$2" "$3"
    ;;
*)
    die "使い方: boot19.sh {build <stone の木> <作業> | cmp <ホストの木> <作業> | run <stone の木> <作業>}"
    ;;
esac
