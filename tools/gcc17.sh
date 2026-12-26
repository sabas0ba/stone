#!/bin/sh
# GCC 4.7.4 を Stage 17 の測定対象として扱う。
#
#   gcc17.sh measure   取得済みソースと現在の sfs4/kernel25 の容量を比較する
#   gcc17.sh pack      全配布ツリーをウィンドウと同じ大きさの sfs4 に実際に詰める (手動)
#
#   gcc17.sh configure            libiberty / libcpp を host で configure し config.h を作る
#   gcc17.sh configure-gcc        gcc/ を測る準備 (生成物・auto-host.h・gmp.h。GMP / MPFR / MPC が要る)
#   gcc17.sh headers [lib]        単位ごとに header の閉包を取り，我々の libc に無いものを数える
#   gcc17.sh closure <lib>/<unit> 1 単位の閉包 (無い header は空の代役で埋める) を出す
#   gcc17.sh unit <lib>/<unit>    1 単位を bundle -> pp -> cc15v に通し，結果を 1 行で出す
#   gcc17.sh units [lib]          全単位を通し，tmp/g17u/units.txt に表を出す (6.1 の 4)
#   gcc17.sh where <lib>/<unit>   gap の単位で，cc が落ちる最初の関数の塊を絞る
#   gcc17.sh objects [lib]        単位を遠距離呼出しで .o にする (tmp/g17u/obj)
#   gcc17.sh link                 cc1 を ld18 で組む (tmp/g17u/cc1)
#   gcc17.sh run-cc1 <file> [opt...]  cc1 を kernel29 の上で走らせ，<file> を訳す
#   gcc17.sh func-cache <置き場> <configure>  configure が調べる関数について，<置き場>/libc.funcs の
#                                 libc の答を cache 変数で出す (tools/gen20.sh が使う)
#   gcc17.sh host-cc1             突き合わせの基準になる cc1 を host で組む (tmp/g17u/gcc-gen/gcc/cc1)
#   gcc17.sh cmp-cc1 <lib>/<unit> [opt...]  単位の .i を stone の OS の cc1 と host の cc1 で訳し，.s を突き合わせる
#   gcc17.sh cmp-all <lib...> -- [opt...]   ライブラリの全単位を cmp-cc1 し，表に足していく (途中から再開できる)
#
# ソースは tools/fetch.sh gcc47 で docs/external/gcc47 に取得する。
# unit / units はビルドチェーンで生成したバイナリ (tmp/build) と QEMU を要る。STONE_ENGINE と
# qemu-system-riscv32 は呼ぶ側の環境で与える (tools/env.sh の契約のまま)。
#
# STONE_GCC17_PP=os で pp の段を**stone の OS の上の pp20** (既定。STONE_GCC17_PPOS で替えられる) に替える
# (既定はベアメタル実行の pp16)。docs/stage017-gcc.md 8.7 の 2。
#
# STONE_GCC17_JOBS で units の単位を並列に通す。STONE_GCC17_RESUME=1 で，止まった
# units を書き終えた単位の続きから再開する (測る基準と cc が前回と同じときだけ)。
#
# STONE_GCC47_SRC で測るツリーを差し替えられる。**答の判っている小さなツリーで
# 算術そのものを検査するため**である (tests/stage017 第 5 部)。GCC のツリーが
# 手元に無い環境でも，式が合っているかはそれで確かめられる。
set -eu

repo_root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)

# 作業用の表の項目数。
#
# **最小 image は「読むだけ」の値である。** 表を実測ちょうど (81,356) で
# 切ると，ゲストは file を 1 つも作れない。GCC をビルドする間に出る .o や .a は
# 表に項目を要るので，詰める側は最初から余りを持たせる。
#
# 2^17 は実測の 81,356 を超える最小の 2 の冪で，49,716 項目の余りが残る。
# 項目幅が 128 バイトなので表は 16 MiB 丁度になり，ウィンドウ 512 MiB のうち
# data 領域に 52,491,992 バイトの余りが残る (docs/stage017-gcc.md 7.4)。
#
# STONE_SFS4_WORKSPACE_ENTRIES で下げられる。**pack の経路そのものを
# 現実的な時間で検査するため**である。この shell 実装は表の空き枠も
# 1 つずつ走査するので，131,072 枠のままでは検査に数十分かかる。
WORKSPACE_ENTRIES=${STONE_SFS4_WORKSPACE_ENTRIES:-131072}
if [ -n "${STONE_GCC47_SRC:-}" ]; then
    src=$STONE_GCC47_SRC
    src_name=$(basename "$src")
else
    src="$repo_root/docs/external/gcc47"
    src_name=gcc-4.7.4
fi
# GCC の前提 (gmp / mpfr / mpc) の取得先。gcc/ を測るときだけ要る
ext="$repo_root/docs/external"

die() {
    echo "gcc17.sh: $*" >&2
    exit 1
}

constant() {
    awk -F= -v name="$2" '$1 == name { print $2; exit }' "$1"
}

define() {
    awk -v name="$2" '$1 == "#define" && $2 == name { print $3; exit }' "$1"
}

measure() {
    [ -d "$src" ] || die "測るツリーが無い: $src (sh tools/fetch.sh gcc47)"

    files=$(find "$src" -type f -printf '.\n' | wc -l | tr -d ' ')
    directories=$(find "$src" -type d -printf '.\n' | wc -l | tr -d ' ')
    symbolic_links=$(find "$src" -type l -printf '.\n' | wc -l | tr -d ' ')
    other_unsupported_entries=$(find "$src" ! -type f ! -type d ! -type l \
        -printf '.\n' | wc -l | tr -d ' ')
    unsupported_entries=$((symbolic_links + other_unsupported_entries))
    hard_linked_files=$(find "$src" -type f -links +1 -printf '.\n' \
        | wc -l | tr -d ' ')
    entries=$((files + directories + unsupported_entries - 1))

    size_stats=$(find "$src" -type f -printf '%s\n' | awk '
        {
            bytes += $1
            padded += int(($1 + 3) / 4) * 4
        }
        END { printf "%.0f %.0f", bytes, padded }
    ')
    file_bytes=${size_stats%% *}
    padded_file_bytes=${size_stats#* }

    max_name_bytes=$(find "$src" -mindepth 1 -printf '%f\n' \
        | LC_ALL=C awk 'length($0) > max { max = length($0) } END { print max }')
    max_path_bytes=$(find "$src" -mindepth 1 -printf '%P\n' \
        | LC_ALL=C awk 'length($0) > max { max = length($0) } END { print max }')
    max_depth=$(find "$src" -mindepth 1 -printf '%P\n' \
        | LC_ALL=C awk -F/ 'NF > max { max = NF } END { print max }')

    sfs_name_limit=$(constant "$repo_root/tools/sfs4.sh" NAMEMAX)
    table_offset=$(constant "$repo_root/tools/sfs4.sh" TBLOFF)
    entry_size=$(constant "$repo_root/tools/sfs4.sh" ENTSZ)
    [ -n "$sfs_name_limit" ] || die "sfs4 の名前上限を読めない"
    [ -n "$table_offset" ] || die "sfs4 の表位置を読めない"
    [ -n "$entry_size" ] || die "sfs4 の項目幅を読めない"

    names_over_limit=$(find "$src" -mindepth 1 -printf '%f\n' \
        | LC_ALL=C awk -v limit="$sfs_name_limit" '
            length($0) > limit { count++ }
            END { print count + 0 }
        ')
    # libstdc++ の header は**案 A で最初に要る**ので別に数える。
    # STONE_GCC47_SRC で小さなツリーを測るときは無いので，そのときは 0 と出す
    cxx_inc="$src/libstdc++-v3/include"
    if [ -d "$cxx_inc" ]; then
        cxx_header_max_name_bytes=$(find "$cxx_inc" -mindepth 1 \
            -printf '%f\n' | LC_ALL=C awk '
                length($0) > max { max = length($0) }
                END { print max + 0 }
            ')
        cxx_headers_over_limit=$(find "$cxx_inc" -mindepth 1 \
            -printf '%f\n' | LC_ALL=C awk -v limit="$sfs_name_limit" '
                length($0) > limit { count++ }
                END { print count + 0 }
            ')
    else
        cxx_header_max_name_bytes=0
        cxx_headers_over_limit=0
    fi

    # sfs4 pack が表へ格納するのは regular file と directory だけである。
    # hard link は各 path の内容を regular file として materialize するが、
    # symbolic link その他の型は表現できない。後者があれば容量の下限を
    # 数字だけ出すと「全treeを収容できる」と誤読できるため unknown とする。
    table_entries=$((files + directories))
    table_bytes=$((table_offset + table_entries * entry_size))
    minimum_image_bytes=$((table_bytes + padded_file_bytes))

    # kernel24 ではウィンドウの上端が UBASE (ユーザイメージのロード先) だった。
    # kernel25 はイメージを退避領域より上へ移したので，上端は SFSTOP である
    sfsa=$(define "$repo_root/stage017/kernel25.c" SFSA)
    sfstop=$(define "$repo_root/stage017/kernel25.c" SFSTOP)
    [ -n "$sfsa" ] || die "kernel25 の SFSA を読めない"
    [ -n "$sfstop" ] || die "kernel25 の SFSTOP を読めない"
    sfs_window_bytes=$((sfstop - sfsa))

    # 作業用に表を広げた場合。**表は先に切ってしまうので，余りは data
    # 領域だけに残る。** ここが GCC をビルドする間に出る生成物の置き場になる
    workspace_table_bytes=$((table_offset + WORKSPACE_ENTRIES * entry_size))
    workspace_used_bytes=$((workspace_table_bytes + padded_file_bytes))
    workspace_free_entries=$((WORKSPACE_ENTRIES - table_entries))
    workspace_headroom_bytes=$((sfs_window_bytes - workspace_used_bytes))

    fits_name_limit=yes
    [ "$names_over_limit" -eq 0 ] || fits_name_limit=no
    fits_entry_types=yes
    fits_window=yes
    fits_workspace=yes
    if [ "$unsupported_entries" -ne 0 ]; then
        minimum_image_bytes=unknown
        workspace_used_bytes=unknown
        workspace_headroom_bytes=unknown
        fits_entry_types=no
        fits_window=unknown
        fits_workspace=unknown
    else
        [ "$minimum_image_bytes" -le "$sfs_window_bytes" ] || fits_window=no
        # 余りが負なら，ツリーそのものが予約した項目数に入っていない
        [ "$workspace_free_entries" -ge 0 ] || fits_workspace=no
        [ "$workspace_headroom_bytes" -ge 0 ] || fits_workspace=no
    fi

    cat <<EOF
source=$src_name
files=$files
directories=$directories
symbolic-links=$symbolic_links
other-unsupported-entries=$other_unsupported_entries
hard-linked-files=$hard_linked_files
entries=$entries
file-bytes=$file_bytes
padded-file-bytes=$padded_file_bytes
max-name-bytes=$max_name_bytes
max-path-bytes=$max_path_bytes
max-depth=$max_depth
sfs4-name-limit=$sfs_name_limit
names-over-limit=$names_over_limit
libstdcxx-header-max-name-bytes=$cxx_header_max_name_bytes
libstdcxx-headers-over-limit=$cxx_headers_over_limit
sfs4-table-entries=$table_entries
sfs4-table-bytes=$table_bytes
sfs4-minimum-image-bytes=$minimum_image_bytes
kernel25-sfs-window-bytes=$sfs_window_bytes
sfs4-workspace-table-entries=$WORKSPACE_ENTRIES
sfs4-workspace-free-entries=$workspace_free_entries
sfs4-workspace-used-bytes=$workspace_used_bytes
sfs4-workspace-headroom-bytes=$workspace_headroom_bytes
fits-entry-types=$fits_entry_types
fits-name-limit=$fits_name_limit
fits-kernel25-window=$fits_window
fits-kernel25-workspace=$fits_workspace
EOF
}

# 全配布ツリーを，ウィンドウと同じ大きさの sfs4 に実際に詰めて，詰めた結果を検算する。
#
# **見積りと実物は別である。** measure は表の幅と詰めた大きさから下限を
# 出すだけで，pack がその規模を通せるかは見ていない。深さ 12・81,355 経路
# という規模では，並び順や親の索引付けなど計算に出ない所で落ちうる
# (実際に深さ 10 以上で落ちる誤りが後から見つかっている)。
#
# **CI では実行しない。** tools/sfs4.sh の pack は項目ごとに dd と od を呼ぶ
# POSIX shell であり，81,356 項目では 1 時間半かかる (実測 1h27m)。手で
# 測るための手順として置く。進行は SFS4_PROGRESS で stderr へ出る
# (docs/stage017-gcc.md 7.5)。
pack() {
    [ -d "$src" ] || die "詰めるツリーが無い: $src (sh tools/fetch.sh gcc47)"

    # sfs4 が表現できない entry があれば，詰めた結果はツリーと一致しない。
    # 数だけ数えて先へ進むと「全部収まった」と誤読するので，名指しで止める
    link=$(find "$src" -type l -print -quit)
    other=$(find "$src" ! -type f ! -type d ! -type l -print -quit)
    [ -z "$link" ] || die "symbolic link は sfs4 に格納できない: $link"
    [ -z "$other" ] || die "未対応の entry は sfs4 に格納できない: $other"

    files=$(find "$src" -type f -printf '.\n' | wc -l | tr -d ' ')
    directories=$(find "$src" -type d -printf '.\n' | wc -l | tr -d ' ')
    table_entries=$((files + directories))
    paths=$((table_entries - 1))            # ルートは経路を持たない
    padded_file_bytes=$(find "$src" -type f -printf '%s\n' | awk '
        { padded += int(($1 + 3) / 4) * 4 }
        END { printf "%.0f", padded }
    ')

    table_offset=$(constant "$repo_root/tools/sfs4.sh" TBLOFF)
    entry_size=$(constant "$repo_root/tools/sfs4.sh" ENTSZ)
    [ -n "$table_offset" ] || die "sfs4 の表位置を読めない"
    [ -n "$entry_size" ] || die "sfs4 の項目幅を読めない"

    # ゲストが格納できる上限そのもので詰める。ここを超えた image は
    # kernel25 が S を出して拒む (docs/stage017-gcc.md 7.2)
    sfsa=$(define "$repo_root/stage017/kernel25.c" SFSA)
    sfstop=$(define "$repo_root/stage017/kernel25.c" SFSTOP)
    [ -n "$sfsa" ] || die "kernel25 の SFSA を読めない"
    [ -n "$sfstop" ] || die "kernel25 の SFSTOP を読めない"
    image_bytes=$((sfstop - sfsa))

    out="$repo_root/tmp/g17"
    image="$out/gcc47.sfs4"
    mkdir -p "$out"
    SFS4_PROGRESS=1 sh "$repo_root/tools/sfs4.sh" pack "$src" "$image" \
        "$image_bytes" "$WORKSPACE_ENTRIES"

    [ "$(dd if="$image" bs=4 count=1 2> /dev/null)" = sfs4 ] \
        || die "詰めた後の magic が sfs4 でない"

    # 頭の 16 バイト目は data の書き込み位置である。表を先に切ってから
    # 詰めた分だけ進むので，見積りと 1 バイトも違わないはずである
    cursor=$(od -An -tu4 -j 16 -N 4 "$image" | tr -d ' ')
    expected=$((table_offset + WORKSPACE_ENTRIES * entry_size \
        + padded_file_bytes))
    [ "$cursor" -eq "$expected" ] \
        || die "使用量が一致しない (expected=$expected image=$cursor)"

    # 詰めた image を読み直して，種別と経路の集合をそのまま突き合わせる。
    #
    # **数を数えるだけでは足りない。** 親の索引が 1 つずれても，項目は
    # 有効なまま残るので list は同じ行数を出す。数が合ったまま，guest から
    # 見えるツリーだけが別物になる。同じ理由で，重複した経路や種別の取り違えも
    # 数には出ない。ここは親の索引付けを通すための検査なので，集合で比べる。
    want="$out/want.txt"
    got="$out/got.txt"
    (cd "$src" && { find . -mindepth 1 -type d -printf 'd\t%P\n'
                    find . -mindepth 1 -type f -printf 'f\t%P\n'; }) \
        | LC_ALL=C sort > "$want"
    # list は "種別 長さ 時刻 経路" を空白で揃えて出す。経路には空白が
    # ありうるので，前の 3 語だけを落として残りをそのまま経路とする
    sh "$repo_root/tools/sfs4.sh" list "$image" | awk '
        {
            end = index($0, $3) + length($3) + 1
            printf "%s\t%s\n", $1, substr($0, end)
        }' | LC_ALL=C sort > "$got"
    diff -u "$want" "$got" > "$out/paths.diff" \
        || die "経路の集合が一致しない ($out/paths.diff を見る)"
    packed_paths=$(wc -l < "$got" | tr -d ' ')
    [ "$packed_paths" -eq "$paths" ] \
        || die "経路の数が一致しない (source=$paths image=$packed_paths)"

    cat <<EOF
image=$image
image-bytes=$image_bytes
used-bytes=$cursor
headroom-bytes=$((image_bytes - cursor))
table-entries=$WORKSPACE_ENTRIES
free-entries=$((WORKSPACE_ENTRIES - table_entries))
paths=$packed_paths
EOF
}

# ---- 翻訳単位を stone の処理系に読ませる (6.1 の 4) ----
#
# tcc のときと同じ測り方である (docs/stage017-gcc.md 4.1) —— ソースを
# 読ませ，**通らなかった単位とその理由を数える**。その表の長さが，
# stone の処理系と GCC の C との距離になる。
#
# 対象は libiberty と libcpp である。GCC 本体 (gcc/) は configure が
# 生成する header (tm.h / insn-*.h) を要り，しかも 4.7.4 には riscv の
# backend が無いので host 向けに configure するしかない。まず純粋な C で
# 書かれた 2 つの書庫で測る。

work="$repo_root/tmp/g17u"
# どの libc の header で測るか。
#
# **既定は最前線の libc25 である。** GCC の単位が止まった理由を 1 つずつ
# 足してきた世代で，我々が実物に向けて持っている header はこれが全部で
# ある (stage017/libc25.md)。
#
# STONE_GCC17_LIBC で差し替えられる。stage015/libc はベアメタル実行側 ——
# tools/diff17.sh の bare が測る対象で，sys/ の下は time.h しか無い。
# **どちらで測ったかで header の不足数が変わる**ので明示する
ours=${STONE_GCC17_LIBC:-$repo_root/stage017/libc26/include}
# その libc の .o (関数の有無を configure に教えるために記号表を読む)。
# cc1 を組むときにリンクするのもこれである (docs/stage017-gcc.md 8.15)
libc_objs=${STONE_GCC17_LIBC_OBJS:-tmp/build/l26_*.o}
pp16=tmp/build/pp16.bin
# OS 側の前処理器。**最前線の pp20 で測る** (pp18 は入れ子 15 段の展開で
# 押し戻しの器が尽き，pp19 は gcc/ のマクロ表に収まらない。docs/stage017-gcc.md
# 8.10 / 8.11)。STONE_GCC17_PPOS で
# 前の世代を測り直せる
ppos=${STONE_GCC17_PPOS:-tmp/build/pp21}
cc15=tmp/build/cc15as.bin        # 最前線の世代で測る (tools/diff17.sh と同じ)
shim="$repo_root/tests/hostshim/shim-gcc.h"
HOSTCC=${CC:-gcc}

# pp の段をどちらの系で実行するか (docs/stage017-gcc.md 8.7 の 2)。
#
#   bare  pp16 を OS なし (bare metal) で実行する (既定)。stdin からバンドルを読み，
#         stdout へ .i を出す。QEMU の起動は 1 単位につき 1 回
#   os    **stone の OS の上の pp20 (pp18 / pp19 の後継) を実行する。** pp16 では測れないものが
#         2 つある —— 展開の結果に現れた defined (pp17 以降だけが評価
#         する) と，バンドルのメンバ数 256 / アリーナ 64 KiB という広がった容量。
#         13 単位が ppext に落ちているのはすべて前者である
#
# **OS 側は 1 単位あたりイメージを詰めて起動し直す。** pp16 を OS なしで実行するのと
# 比べて 1 単位あたり数十秒増える。既定を替えないのはそのためで，
# 測り直すときだけ明示して使う。
PP_ENGINE=${STONE_GCC17_PP:-bare}
case "$PP_ENGINE" in
bare|os) ;;
*) die "STONE_GCC17_PP は bare か os (与えられた値: $PP_ENGINE)" ;;
esac

# バンドルのメンバ数の上限。pp16 は mbname 4096 バイト / 64 バイトスロットで 64 メンバ，
# pp17 以降は 16384 バイトで 256 メンバである (stage017/pp17.sc 114 行)。
# 超えるものは走らせない —— 走らせても 6 で落ちるだけで，何も判らない
pp_members_max() {
    case "$PP_ENGINE" in
    os) echo 256 ;;
    *)  echo 64 ;;
    esac
}

# バンドル ($1) を pp に通し，.i を $2 へ，pp の stderr を $3 へ出す。
# 終了コードをそのまま返す
pp_run() {
    case "$PP_ENGINE" in
    os) pp_run_os "$1" "$2" "$3" ;;
    *)  sh tools/env.sh qemu "$pp16" < "$1" > "$2" 2> "$3" ;;
    esac
}

# **stone の OS の上で pp20 に通す** (8.7 の 2)。
#
# tools/tcc17.sh が既に持つ形と同じである —— 作業用のルートを sfs3 で詰め，
# メモリイメージの 64 MiB の位置へ置いて kernel24 を起動し，走った後のイメージを
# 読み直して出来たものを取り出す。
#
# pp18 / pp19 は OS 側の世代なので OS なしでは実行できない (ld16 の 'E' 前置きが付いて
# いる)。パスを付けない名前はイメージのルートからしか参照できないので，前処理器も sh2 もルートに置く。
# **作業の置き場は単位ごとに分ける** ($b.os)。units を並列に回すとき
# (STONE_GCC17_JOBS)，置き場を共有すると別の単位のイメージを読み戻してしまう
pp_run_os() {
    b=$1; i=$2; e=$3
    for f in sh2.bin kernel24.bin; do
        [ -s "tmp/build/$f" ] || die "OS 側のイメージが無い: tmp/build/$f (sh tools/build.sh stage017)"
    done
    d="$b.os"
    rm -rf "$d"
    mkdir -p "$d/root"
    cp tmp/build/sh2.bin "$d/root/sh2"
    [ -s "$ppos" ] || die "OS 側の前処理器が無い: $ppos (sh tools/build.sh stage017)"
    cp "$ppos" "$d/root/pp"
    cp "$b" "$d/root/u.b"
    printf 'pp < u.b > u.i\necho "rc $?"\n' > "$d/root/go.sh"
    printf 'sh2 go.sh\n' > "$d/root/boot"
    sh tools/sfs3.sh pack "$d/root" "$d/pp.img" 33554432 1024 > /dev/null
    dd if=/dev/null of="$d/pp.ram" bs=1 seek=536870912 2> /dev/null
    dd if="$d/pp.img" of="$d/pp.ram" bs=64K oflag=seek_bytes \
        seek=67108864 conv=notrunc 2> /dev/null
    # **RAMFILE はリポジトリからの相対で渡す。** QEMU はコンテナの中で走り，
    # リポジトリは /work に見える (tools/env.sh)。host の絶対経路はそこに無い
    STONE_QEMU_TIMEOUT=${STONE_QEMU_TIMEOUT:-1800} \
        STONE_QEMU_RAMFILE="${d#"$repo_root"/}/pp.ram" STONE_QEMU_RAM=512M \
        sh tools/env.sh qemu tmp/build/kernel24.bin < /dev/null \
        > "$e" 2>&1 || true
    dd if="$d/pp.ram" of="$d/pp.back.img" bs=64K skip=1024 2> /dev/null
    sh tools/sfs3.sh unpack "$d/pp.back.img" "$d/back" \
        > /dev/null 2>&1 || true
    : > "$i"
    if [ -f "$d/back/u.i" ]; then cp "$d/back/u.i" "$i"; fi
    # 512 MiB のメモリイメージを単位の数だけ残さない
    rm -rf "$d"
    rc=$(sed -n 's/^rc \([0-9][0-9]*\)$/\1/p' "$e" | tail -n 1)
    [ -n "$rc" ] || return 125
    return "$rc"
}

# 書庫の -I を順に出す。$2 は単位 (gcc/ では単位の階層 (c-family など) が
# 探索パスに入るので要る。GCC の Makefile の INCLUDES の -I$(@D) と
# -I$(srcdir)/$(@D))
lib_dirs() {
    case $1 in
    libiberty) echo "-I$work/libiberty -I$src/libiberty -I$src/include" ;;
    libcpp)    echo "-I$work/libcpp -I$src/libcpp -I$src/libcpp/include -I$src/include" ;;
    gcc)
        # gcc/Makefile.in の INCLUDES と同じ順である。$work/gcc が build の
        # 階層 (-I.)，GMPINC と DECNUMINC は configure_gcc が作ったもの
        _d=$(dirname "${2:-x}")
        _sub=""
        [ "$_d" != . ] && _sub="-I$work/gcc/$_d -I$src/gcc/$_d"
        echo "-I$work/gcc $_sub -I$src/gcc -I$src/include -I$src/libcpp/include" \
             "-I$work/gmp -I$ext/mpfr/src -I$ext/mpc/src" \
             "-I$src/libdecnumber -I$src/libdecnumber/bid -I$work/libdecnumber"
        ;;
    # libdecnumber は configure_gcc が configure した階層に config.h と
    # gstdint.h がある (Makefile の INCLUDES = -I$(srcdir) -I.)。bid の単位は
    # ../dpd/ の実装を取り込むので bid/ の中から相対で引ける
    libdecnumber) echo "-I$src/libdecnumber -I$work/libdecnumber" ;;
    # zlib は configure を要らない (zconf.h が既定で足りる)
    zlib) echo "-I$src/zlib" ;;
    # GMP は configure した階層 (config.h / gmp.h / 生成した表) を先に，
    # ソースの階層 (gmp-impl.h / longlong.h) を後に探す。mpn/ の単位は
    # mpn/ の生成物 (perfsqr.h / jacobitab.h) も読む
    gmp) echo "-I$work/gmp -I$work/gmp/mpn -I$ext/gmp -I$ext/gmp/mpn" ;;
    mpfr) echo "-I$work/mpfr/src -I$ext/mpfr/src -I$work/gmp" ;;
    mpc) echo "-I$work/mpc -I$ext/mpc/src -I$ext/mpfr/src -I$work/gmp" ;;
    *) die "未知の書庫: $1 (libiberty | libcpp | gcc | libdecnumber | zlib | gmp | mpfr | mpc)" ;;
    esac
}

# 単位のソースの経路。libiberty / libcpp は <書庫>/<単位>.c だけである。
#
# gcc/ は 4 通りある —— 本体 (gcc/*.c)，c-family/，configure_gcc が生成した
# もの (insn-*.c / gtype-desc.c / options*.c)，対象と host ごとの実装
# (config/i386/i386.c など)。どこから来るかは Makefile の規則が決めているが，
# 名前は重ならないので**順に探して最初にあったもの**で足りる
unit_src() {
    case $1 in
    gcc)
        for _c in "$src/gcc/$2.c" "$work/gcc/$2.c" \
                  "$src/gcc/config/i386/$2.c" "$src/gcc/config/$2.c" \
                  "$src/gcc/common/config/i386/$2.c"; do
            [ -f "$_c" ] && { echo "$_c"; return 0; }
        done
        die "gcc/$2 のソースが見つからない"
        ;;
    libdecnumber)
        # 10 進浮動小数点は bid で configure してある (enable_decimal_float)。
        # decimal32/64/128 と bid の変換は bid/ に，decNumber と decContext は直下にある
        for _c in "$src/libdecnumber/$2.c" "$src/libdecnumber/bid/$2.c"; do
            [ -f "$_c" ] && { echo "$_c"; return 0; }
        done
        die "libdecnumber/$2 のソースが見つからない"
        ;;
    gmp)
        # mpn/ は configure が置いた繋ぎ (generic/ の実装への記号リンク) と
        # 生成した表 (fib_table / mp_bases) である
        case $2 in
        mpn/*) echo "$work/gmp/$2.c" ;;
        *) echo "$ext/gmp/$2.c" ;;
        esac
        ;;
    mpfr) echo "$ext/mpfr/src/$2.c" ;;
    mpc) echo "$ext/mpc/src/$2.c" ;;
    *) echo "$src/$1/$2.c" ;;
    esac
}

# 単位に与える -D と -I を 1 行に 1 つ出す。GCC の build は全単位に
# -DIN_GCC -DCROSS_DIRECTORY_STRUCTURE (host と対象が違うとき) を与え，
# 一部の単位には Makefile の CFLAGS-<単位>.o が足す (version.o の BASEVER，
# lto-compress.o の zlib の -I など)。**Makefile から読む** —— 自分で書くと，
# 何を与えたかが我々の記憶だけになる
unit_flags() {
    case $1 in
    gmp)
        # GMP の Makefile の AM_CPPFLAGS。mpn/ の単位は 1 つのソースから
        # 複数の関数を作るので，どれを作るかを OPERATION_<名前> で選ぶ
        # (mpn/Makefile の -DOPERATION_$*)
        echo "-DHAVE_CONFIG_H"
        echo "-D__GMP_WITHIN_GMP"
        case $2 in mpn/*) echo "-DOPERATION_${2#mpn/}" ;; esac
        return 0
        ;;
    mpfr)
        # MPFR は config.h を持たず，configure の結果を DEFS で渡す
        _raw=$(make -s -C "$work/mpfr/src" -f Makefile -f "$work/print.mk" \
                   print-DEFS 2> /dev/null) || _raw=""
        eval "set -- $_raw"
        for _a in "$@"; do
            case $_a in -D*) printf '%s\n' "$_a" ;; esac
        done
        return 0
        ;;
    esac
    echo "-DHAVE_CONFIG_H"
    [ "$1" = gcc ] || return 0
    echo "-DIN_GCC"
    echo "-DCROSS_DIRECTORY_STRUCTURE"
    # $(info) は make の値をシェルに通さずに出す。そのあと set -- で
    # シェルの引用を 1 度だけ外す (make がコマンド行へ渡すときと同じ)
    _raw=$(make -s -C "$work/gcc-gen/gcc" -f Makefile -f "$work/print.mk" \
               "print-CFLAGS-$2.o" 2> /dev/null) || _raw=""
    [ -n "$_raw" ] || return 0
    eval "set -- $_raw"
    for _a in "$@"; do
        case $_a in -D*|-I*) printf '%s\n' "$_a" ;; esac
    done
}

# 単位の -I (lib_dirs の後ろに足す)。経路に空白は無い
unit_incs() {
    unit_flags "$1" "$2" | grep '^-I' || true
}

# 単位の -D を前処理の指令にして $3 へ書く。**-D をコマンド行に並べない。**
# 値に空白を含むものがある (version.o の -DPKGVERSION="(GCC) ") ので，
# 並べると語に割れる。host の cpp には -include で，我々の pp には
# 駆動の file の先頭として同じ内容を与える
unit_defs_file() {
    unit_flags "$1" "$2" | grep '^-D' | sed 's/^-D//' \
        | while IFS= read -r _d; do
              case $_d in
              *=*) printf '#define %s %s\n' "${_d%%=*}" "${_d#*=}" ;;
              *)   printf '#define %s 1\n' "$_d" ;;
              esac
          done > "$3"
}

# **我々の libc が定義する関数** の名前を $work/libc.funcs に 1 行ずつ置く。
# libc の .o の記号表から取り，リンカの前置部が持つもの (getc / putc / exit) を足す
libc_funcs() {
    # shellcheck disable=SC2086
    set -- $libc_objs
    [ -s "$1" ] || die "libc の .o が無い ($libc_objs。sh tools/build.sh stage017)"
    { sh tools/env.sh run riscv64-unknown-elf-nm --defined-only "$@" < /dev/null \
          | awk '$2 == "T" { print $3 }'
      printf '%s\n' getc putc exit
    } | sort -u > "$work/libc.funcs"
    [ -s "$work/libc.funcs" ] || die "libc の関数の一覧が作れない"
}

# configure スクリプト $1 が調べる関数について，**我々の libc の答**を
# cache 変数 (ac_cv_func_<名前>=yes|no) で 1 行ずつ出す。
#
# autoconf の AC_CHECK_FUNCS は host の cc で試験を**リンク**して決めるので，
# host の libc (glibc) にある関数は全部「有る」になる。我々の libc に無い
# 関数を有ると書いた config.h で訳すと，リンクで名前が足りなくなる
# (docs/stage017-gcc.md 8.15)。答を我々の libc の記号表から与える。
#
# 関数そのものではなく振舞いを調べる変数 (alloca_works / mmap_fixed_mapped /
# malloc_0_nonnull など) は与えない。名前で引いても意味が無い
func_cache() {
    [ -s "$work/libc.funcs" ] || libc_funcs
    # 名前は 4 通りの書き方で現れる。cache 変数の名前そのもの，
    # ac_fn_c_check_func の第 2 引数，`for ac_func in ...` の並び (行を
    # 継いで do まで)，libiberty の funcs= / checkfuncs= の並びである。
    # 調べない名前に cache 変数を与えても使われないだけなので，多めに拾ってよい
    awk '
        function words(t,   n, i, a) {
            n = split(t, a, /[ \t"\\]+/)
            for (i = 1; i <= n; i++)
                if (a[i] ~ /^[A-Za-z_][A-Za-z0-9_]*$/) print a[i]
        }
        inlist { t = $0; if (sub(/(^|[ ;])do( .*)?$/, "", t)) inlist = 0; words(t); next }
        /for ac_func in / { t = $0; sub(/.*for ac_func in /, "", t)
                            if (!sub(/(^|[ ;])do( .*)?$/, "", t)) inlist = 1; words(t); next }
        /^ *(funcs|checkfuncs)="/ { t = $0; sub(/^[^"]*"/, "", t); sub(/".*$/, "", t)
                                    gsub(/\$[a-z]+/, "", t); words(t) }
        { while (match($0, /ac_cv_func_[A-Za-z0-9_]+/)) {
              print substr($0, RSTART + 11, RLENGTH - 11)
              $0 = substr($0, RSTART + RLENGTH) } }
        /ac_fn_c_check_func "\$LINENO" "[A-Za-z_]/ {
              t = $0; sub(/.*ac_fn_c_check_func "\$LINENO" "/, "", t); sub(/".*$/, "", t); print t }
    ' "$1" | sort -u \
        | grep -vE '_(works|working|nonnull|fixed_mapped|broken|dev_zero|anon|file|decl|r)$|^(ac_func|as_ac_var|do|done)$' \
        | while IFS= read -r fn; do
            if grep -qxF "$fn" "$work/libc.funcs"; then
                echo "ac_cv_func_$fn=yes"
            else
                echo "ac_cv_func_$fn=no"
            fi
        done
}

# config.h を host で作る。
#
# **configure を stone の OS で実行するのは 4.2 の別件である。** ここで要るのは
# 単位を読むための config.h だけなので，host の autoconf に作らせる。
# ただし host の header と語長で作ると，我々に無い header を「ある」と
# 書いた config.h になる。2 つ対策する。
#
#   1. CPPFLAGS で header の探索経路を我々の libc だけにする。autoconf の
#      AC_CHECK_HEADERS は「その header を含む試験を訳せるか」で決めるので，
#      HAVE_*_H が我々の header の有無を反映する
#   2. 語長は autoconf の cache 変数で RV32 の値を与える。host は 64 bit
#      なので，放っておくと SIZEOF_LONG が 8 になる
#
#      **sizeof を使う翻訳試験は cache 変数を通らない。** host の cc で
#      訳すので host の語長で答える。libiberty の「64 bit の型」の検査は
#      stdint.h が無いと `sizeof(long) * CHAR_BIT >= 64` を訳せるかで決め，
#      host では unsigned long になる。RV32 の long は 32 bit なので，
#      hashtab.c の `((unsigned long) x * inv) >> 32` が 0 にならず不定の
#      添字を作り，cc1 が起動してすぐ落ちた (docs/stage017-gcc.md 8.15)。
#      この検査の答 (liberty_cv_uint64) も与える
#
#      **走らせて決める検査も host の答になる。** libiberty の
#      「スタックの伸びる向き」(ac_cv_c_stack_direction) は host で 1
#      (上向き) と答えた。我々の cc は __GNUC__ を定義しないので，
#      libiberty.h が alloca を libiberty の C_alloca にする。C_alloca は
#      向きを見て「既に戻った深い呼出しの領域」を返すので，向きを
#      逆に持つと生きている領域を返す。cc1 が -O2 の PRE で，退避した
#      式の写しを別の領域に上書きされて落ちた。RV32 の我々の
#      スタックは下向き (-1) である
#
#   3. 関数の有無 (HAVE_STRERROR など) は我々の libc の記号表から与える
#      (func_cache)。host の link 試験に任せると glibc の答になる。libiberty
#      は「無い」と言われた関数の代わりを LIBOBJS に入れる (unit_list)
configure() {
    [ -d "$src" ] || die "GCC 4.7.4 が無い: $src (sh tools/fetch.sh gcc47)"
    libc_funcs
    for lib in libiberty libcpp; do
        mkdir -p "$work/$lib"
        # shellcheck disable=SC2046
        (cd "$work/$lib" \
         && env CPPFLAGS="-nostdinc -isystem $ours" \
            ac_cv_sizeof_short=2 ac_cv_sizeof_int=4 ac_cv_sizeof_long=4 \
            ac_cv_sizeof_long_long=8 ac_cv_sizeof_void_p=4 ac_cv_c_bigendian=no \
            liberty_cv_uint64='unsigned long long' ac_cv_c_stack_direction=-1 \
            $(func_cache "$src/$lib/configure") \
            sh "$src/$lib/configure" --srcdir="$src/$lib" > configure.log 2>&1) \
            || die "$lib の configure が落ちた ($work/$lib/configure.log)"
        [ -s "$work/$lib/config.h" ] || die "$lib の config.h ができていない"
        echo "configured $lib ($work/$lib/config.h)"
    done
    # libcpp/init.c が読む localedir.h は libc の header ではなく，make が
    # Makefile の localedir から作る (libcpp/Makefile.in 144 行)。make は
    # 実行しないので，同じ 1 行をここで作る。無いと「libc に無い header」に
    # 数えられてしまう
    echo '#define LOCALEDIR "/usr/local/share/locale"' > "$work/libcpp/localedir.h"
}

# gcc/ を測る準備 (docs/stage017-gcc.md 8.11)。
#
# gcc/ の単位は configure が作る header (auto-host.h / tm.h) と，gen*
# プログラムが .md から作る header と .c (insn-*.h / insn-*.c /
# gtype-desc.* / options.*) を読む。後者を作るには gen* を host で組んで
# 走らせるしかない。そこで 2 段に分ける。
#
#   1. $work/gcc-gen  host 向けに普通に configure し，生成物を作る。gen* は
#                     host の build 用 libiberty と host の gmp.h で組む
#   2. $work/gcc      測る階層。1 の生成物を写し，auto-host.h だけを
#                     **我々の libc と RV32 の語長で configure し直したもの**
#                     に差し替える (libiberty の configure と同じ方法)。
#                     libdecnumber と gmp.h も同じ条件で作る
#
# 対象は GCC17_TARGET (i686-pc-linux-gnu) である。GCC 4.7.4 に RISC-V の
# backend は無い。我々の処理系と同じ ILP32 (int / long / pointer が 4
# バイト) の対象を選んだ。対象ごとの単位 (config/i386/i386.c など) は
# 測る単位に入るので，**どの対象を選んだかは表と一緒に記録する**
GCC17_TARGET=i686-pc-linux-gnu

configure_gcc() {
    [ -d "$src" ] || die "GCC 4.7.4 が無い: $src (sh tools/fetch.sh gcc47)"
    for d in gmp mpfr mpc; do
        [ -d "$ext/$d" ] || die "$d が無い: $ext/$d (sh tools/fetch.sh $d)"
    done
    build=$(sh "$src/config.guess")
    g="$work/gcc-gen"
    mkdir -p "$g/gcc" "$g/build-$build/libiberty" "$g/gmp" "$work/gcc" \
             "$work/gcc-cfg" "$work/libdecnumber" "$work/gmp"
    # make の変数を展開させるための補助。$(info) はシェルを通さずに出す
    printf 'print-%%:\n\t$(info $($*))@:\n' > "$work/print.mk"

    # 古い C で書かれた gen* を今の host の cc で組むための指定。
    # -fcommon: 4.7.4 は宣言だけの大域変数を複数の単位に置く (gcc 10 から既定が変わった)
    hostcflags='-O0 -std=gnu89 -fcommon -w'

    # 1-a. gen* が読む gmp.h (host の語長)
    (cd "$g/gmp" && sh "$ext/gmp/configure" --disable-assembly \
        --disable-shared > configure.log 2>&1) \
        || die "host 向けの gmp の configure が落ちた ($g/gmp/configure.log)"
    # 1-b. gen* が繋ぐ build 用 libiberty
    (cd "$g/build-$build/libiberty" \
        && CFLAGS="$hostcflags" sh "$src/libiberty/configure" \
            --srcdir="$src/libiberty" > configure.log 2>&1 \
        && make > make.log 2>&1) \
        || die "build 用 libiberty が組めない ($g/build-$build/libiberty)"
    # 1-c. gcc/ を host 向けに configure し，生成物を作る
    (cd "$g/gcc" && CFLAGS="$hostcflags" sh "$src/gcc/configure" \
        --srcdir="$src/gcc" --build="$build" --host="$build" \
        --target="$GCC17_TARGET" --enable-languages=c --disable-plugin \
        > configure.log 2>&1) \
        || die "gcc/ の configure (host 向け) が落ちた ($g/gcc/configure.log)"
    gmpinc="-I$g/gmp -I$ext/mpfr/src -I$ext/mpc/src"
    (cd "$g/gcc" && make GMPINC="$gmpinc" \
        config.h tm.h tm_p.h multilib.h specs.h tree-check.h genrtl.h \
        insn-modes.h tm-preds.h tm-constrs.h gtype-desc.h gcov-iov.h \
        insn-config.h insn-flags.h insn-codes.h insn-attr.h \
        insn-constants.h options.h all-tree.def target-hooks-def.h \
        insn-attr-common.h i386-builtin-types.inc \
        c-family/c-target-hooks-def.h common/common-target-hooks-def.h \
        insn-attrtab.c insn-automata.c insn-emit.c insn-extract.c \
        insn-modes.c insn-opinit.c insn-output.c insn-peep.c insn-preds.c \
        insn-recog.c insn-enums.c gtype-desc.c options-save.c options.c \
        > gen.log 2>&1) \
        || die "gcc/ の生成物が作れない ($g/gcc/gen.log)"
    echo "generated ($g/gcc)"

    # 2-a. 我々の libc と RV32 の語長で configure し直した auto-host.h
    # **関数の有無も我々の libc に合わせる。** configure の関数の検査は host の
    # libc へリンクして決まるので，我々の libc に無い getrlimit / setrlimit /
    # mmap も「有る」になり，ggc-common が struct rlimit を使う形になっていた
    # (docs/stage017-gcc.md 8.11 の decl)。無いものは cache 変数で無いと言う
    # (8.15 から全関数を func_cache で与える。getrlimit / setrlimit / mmap も
    # その中で no になる)
    libc_funcs
    rv32='ac_cv_sizeof_short=2 ac_cv_sizeof_int=4 ac_cv_sizeof_long=4
          ac_cv_sizeof_long_long=8 ac_cv_sizeof_void_p=4 ac_cv_c_bigendian=no
          ac_cv_func_getrlimit=no ac_cv_func_setrlimit=no ac_cv_func_mmap=no'
    # shellcheck disable=SC2046,SC2086
    (cd "$work/gcc-cfg" && env CPPFLAGS="-nostdinc -isystem $ours" $rv32 \
        $(func_cache "$src/gcc/configure") \
        CFLAGS='-O0 -w' sh "$src/gcc/configure" --srcdir="$src/gcc" \
        --build="$build" --host="$build" --target="$GCC17_TARGET" \
        --enable-languages=c --disable-plugin > configure.log 2>&1) \
        || die "gcc/ の configure (我々の libc) が落ちた ($work/gcc-cfg/configure.log)"
    # 2-b. libdecnumber (gcc/ の単位が config.h と gstdint.h を読む)
    # shellcheck disable=SC2046,SC2086
    (cd "$work/libdecnumber" && env CPPFLAGS="-nostdinc -isystem $ours" $rv32 \
        $(func_cache "$src/libdecnumber/configure") \
        sh "$src/libdecnumber/configure" --srcdir="$src/libdecnumber" \
        --target="$GCC17_TARGET" > configure.log 2>&1) \
        || die "libdecnumber の configure が落ちた ($work/libdecnumber/configure.log)"
    # 2-c. gmp.h。**limb を 32 bit にする。** gmp.h の型は configure が
    # 決める (GMP_LIMB_BITS)。host を "none" にすると GMP は機械語の実装を
    # 使わず C だけで書かれた実装を選ぶ (我々が将来組むのもこちらになる)。
    # host と build が違うので試験プログラムは走らず，語長は cache 変数で与える
    #
    # **GMP の本体も我々が訳す** (cc1 は GMP / MPFR / MPC にリンクする。8.15)。
    # そのため header は我々の libc から探させ，関数の有無は func_cache で与え，
    # 試験の cc (host の gcc) の __attribute__ を「無い」と言う —— 我々の cc は
    # __attribute__ を読まない。一時領域は malloc で取る (alloca を使わない)
    rm -rf "$work/gmp"
    mkdir -p "$work/gmp"
    # shellcheck disable=SC2046
    (cd "$work/gmp" && env CPPFLAGS="-nostdinc -isystem $ours" \
        ac_cv_sizeof_unsigned_long=4 ac_cv_sizeof_mp_limb_t=4 \
        ac_cv_sizeof_unsigned=4 ac_cv_sizeof_unsigned_short=2 \
        ac_cv_sizeof_void_p=4 \
        gmp_cv_c_attribute_const=no gmp_cv_c_attribute_malloc=no \
        gmp_cv_c_attribute_mode=no gmp_cv_c_attribute_noreturn=no \
        gmp_cv_c_hidden_alias=no \
        $(func_cache "$ext/gmp/configure") \
        sh "$ext/gmp/configure" --host=none-unknown-elf --build="$build" \
        --disable-assembly --disable-shared --enable-alloca=malloc-reentrant \
        CC="$HOSTCC" CC_FOR_BUILD="$HOSTCC" \
        > configure.log 2>&1) \
        || die "gmp の configure (32 bit limb) が落ちた ($work/gmp/configure.log)"
    grep -q 'define GMP_LIMB_BITS *32$' "$work/gmp/gmp.h" \
        || die "gmp.h の limb が 32 bit になっていない ($work/gmp/gmp.h)"
    # 表の生成物。gen-* を host (CC_FOR_BUILD) で組んで走らせる。limb の
    # 幅は Makefile が configure の値 (32) を渡す
    make -C "$work/gmp" fac_table.h sieve_table.h fib_table.h mpn/fib_table.c \
        mp_bases.h mpn/mp_bases.c trialdivtab.h mpn/jacobitab.h mpn/perfsqr.h \
        > "$work/gmp/gen.log" 2>&1 \
        || die "gmp の表が作れない ($work/gmp/gen.log)"

    # 2-e. MPFR と MPC。configure は GMP (MPC は MPFR も) に**リンクできるか**を
    # 試すので，host の語長で組んだ GMP / MPFR を $g に置いて試験だけに使う。
    # 訳すときの gmp.h は 2-c の 32 bit のものである。host を none にするので
    # 試験プログラムは走らず，結果は header と関数の有無だけで決まる
    (cd "$g/gmp" && make > make.log 2>&1) \
        || die "host 向けの gmp が組めない ($g/gmp/make.log)"
    mkdir -p "$g/mpfr" "$work/mpfr" "$work/mpc"
    (cd "$g/mpfr" && sh "$ext/mpfr/configure" --disable-shared \
        --with-gmp-include="$g/gmp" --with-gmp-lib="$g/gmp/.libs" \
        > configure.log 2>&1 && make > make.log 2>&1) \
        || die "host 向けの mpfr が組めない ($g/mpfr)"
    # shellcheck disable=SC2046
    (cd "$work/mpfr" && env CPPFLAGS="-nostdinc -isystem $ours -I$work/gmp" \
        LDFLAGS="-L$g/gmp/.libs" ac_cv_sizeof_long=4 ac_cv_sizeof_int=4 \
        $(func_cache "$ext/mpfr/configure") \
        sh "$ext/mpfr/configure" --host=none-unknown-elf --build="$build" \
        --disable-shared --with-gmp-include="$work/gmp" \
        --with-gmp-lib="$g/gmp/.libs" CC="$HOSTCC" \
        > configure.log 2>&1) \
        || die "mpfr の configure が落ちた ($work/mpfr/configure.log)"
    # mparam.h は configure が選んだ機種の値への繋ぎである (get_patches.c は
    # 配布物に含まれている)
    make -C "$work/mpfr/src" mparam.h > "$work/mpfr/gen.log" 2>&1 \
        || die "mpfr の生成物が作れない ($work/mpfr/gen.log)"
    # shellcheck disable=SC2046
    (cd "$work/mpc" && env CPPFLAGS="-nostdinc -isystem $ours -I$work/gmp -I$ext/mpfr/src" \
        LDFLAGS="-L$g/gmp/.libs -L$g/mpfr/src/.libs" \
        $(func_cache "$ext/mpc/configure") \
        sh "$ext/mpc/configure" --host=none-unknown-elf --build="$build" \
        --disable-shared --with-gmp-include="$work/gmp" \
        --with-gmp-lib="$g/gmp/.libs" --with-mpfr-include="$ext/mpfr/src" \
        --with-mpfr-lib="$g/mpfr/src/.libs" CC="$HOSTCC" \
        > configure.log 2>&1) \
        || die "mpc の configure が落ちた ($work/mpc/configure.log)"

    # 2-d. 測る階層を組む。1 の header と生成した .c を写し，auto-host.h を
    # 2-a のものに差し替える。**差し替えるのはこの 1 本だけ**である ——
    # 他の生成物は対象 (i686) と .md で決まり，host の語長に依らない
    rm -rf "$work/gcc"
    mkdir -p "$work/gcc"
    cp "$g/gcc"/*.h "$g/gcc"/all-tree.def "$g/gcc"/*.inc "$work/gcc/"
    cp "$g/gcc"/insn-*.c "$g/gcc"/gtype-desc.c "$g/gcc"/options.c \
       "$g/gcc"/options-save.c "$work/gcc/"
    # 階層の下に作られる生成物 (c-family/ と common/ の target hooks)
    for d in c-family common; do
        mkdir -p "$work/gcc/$d"
        cp "$g/gcc/$d"/*.h "$work/gcc/$d/"
    done
    cp "$work/gcc-cfg/auto-host.h" "$work/gcc/auto-host.h"
    echo "configured gcc ($work/gcc。対象 $GCC17_TARGET)"
}

# 書庫が -c する翻訳単位の一覧。Makefile.in の変数から取る (自分で選ばない)
# gcc/ の Makefile の変数 ($1。空白区切り) に並ぶ単位と，$2 以降の単位を
# 重ねずに出す (unit_list gcc と link が使う)
gcc_units() {
    _vars=$1; shift
    {
        for v in $_vars; do
            make -s -C "$work/gcc-gen/gcc" -f Makefile -f "$work/print.mk" \
                "print-$v" 2> /dev/null
        done
        for u in "$@"; do echo "$u.o"; done
    } | tr -s ' ' '\n' | grep -E '\.o$' | sed 's|\.o$||' \
        | sed 's|^host-linux$|host-default|' | awk '!seen[$0]++'
}

unit_list() {
    case $1 in
    libiberty)
        # **configure 済みの Makefile から読む。** Makefile.in の
        # REQUIRED_OFILES は @pexecute@ を含み，configure が OS ごとの実装
        # (pex-unix など) に置き換える。以前は Makefile.in から読んで
        # 置き換え先を探しており，見つからずに空の単位になっていた
        # (pex-unix が抜けていた)。LIBOBJS は configure が「host に無い」と
        # 判じた関数の代わり (setproctitle など) である
        for v in REQUIRED_OFILES LIBOBJS; do
            awk -v v="$v" '$1 == v && $2 == "=" { f = 1 } f { print } f && !/\\$/ { exit }' \
                "$work/libiberty/Makefile"
        done | tr -s ' \t\\' '\n' | grep -E '\.(\$\(objext\)|o)$' \
            | sed 's|^\${LIBOBJDIR}||; s|^\./||; s|\$U||; s|\.\$(objext)$||; s|\.o$||' \
            | awk '!seen[$0]++'
        ;;
    libcpp)
        awk '/^libcpp_a_OBJS *=/ { f = 1 } f { print } f && !/\\$/ { exit }' \
            "$src/libcpp/Makefile.in" \
            | tr -s ' \t\\' '\n' | grep -E '\.o$' | sed 's|\.o$||'
        ;;
    libdecnumber)
        # configure 済みの Makefile から (ADDITIONAL_OBJS が bid の単位を足す)
        [ -s "$work/libdecnumber/Makefile" ] \
            || die "libdecnumber が configure されていない (sh tools/gcc17.sh configure-gcc)"
        for v in libdecnumber_a_OBJS bid_OBJS; do
            awk -v v="$v" '$1 == v && $2 == "=" { f = 1 } f { print } f && !/\\$/ { exit }' \
                "$work/libdecnumber/Makefile"
        done | tr -s ' \t\\' '\n' | grep -E '\.\$\(objext\)$' \
            | sed 's|\.\$(objext)$||' | awk '!seen[$0]++'
        ;;
    gmp)
        # libgmp を作る単位 (Makefile の libgmp_la_SOURCES と *_OBJECTS，
        # mpn/Makefile の OFILES)。tal-reent は一時領域を malloc で取る実装
        # (--enable-alloca=malloc-reentrant)
        [ -s "$work/gmp/Makefile" ] \
            || die "gmp が configure されていない (sh tools/gcc17.sh configure-gcc)"
        {
            for v in libgmp_la_SOURCES MPF_OBJECTS MPZ_OBJECTS MPQ_OBJECTS \
                     MPN_OBJECTS PRINTF_OBJECTS SCANF_OBJECTS RANDOM_OBJECTS; do
                awk -v v="$v" '$1 == v && $2 == "=" { f = 1 } f { print } f && !/\\$/ { exit }' \
                    "$work/gmp/Makefile"
            done | tr -s ' \t\\' '\n' | grep -E '\.(c|lo)$' \
                | sed 's|\$U||; s|\.lo$||; s|\.c$||'
            echo tal-reent
            awk '$1 == "OFILES" && $2 == "=" { f = 1 } f { print } f && !/\\$/ { exit }' \
                "$work/gmp/mpn/Makefile" | tr -s ' \t\\' '\n' | grep -E '\.lo$' \
                | sed 's|\$U||; s|\.lo$||; s|^|mpn/|'
        } | awk '!seen[$0]++'
        ;;
    mpfr)
        [ -s "$work/mpfr/src/Makefile" ] \
            || die "mpfr が configure されていない (sh tools/gcc17.sh configure-gcc)"
        awk '$1 == "libmpfr_la_SOURCES" && $2 == "=" { f = 1 } f { print } f && !/\\$/ { exit }' \
            "$work/mpfr/src/Makefile" | tr -s ' \t\\' '\n' | grep -E '\.c$' \
            | sed 's|\.c$||' | awk '!seen[$0]++'
        ;;
    mpc)
        [ -s "$work/mpc/src/Makefile" ] \
            || die "mpc が configure されていない (sh tools/gcc17.sh configure-gcc)"
        awk '$1 == "libmpc_la_SOURCES" && $2 == "=" { f = 1 } f { print } f && !/\\$/ { exit }' \
            "$work/mpc/src/Makefile" | tr -s ' \t\\' '\n' | grep -E '\.c$' \
            | sed 's|\.c$||' | awk '!seen[$0]++'
        ;;
    zlib)
        awk '/^ZLIB_SOURCES *=/ { f = 1 } f { print } f && !/\\$/ { exit }' \
            "$src/zlib/Makefile.in" \
            | tr -s ' \t\\' '\n' | grep -E '\.c$' | sed 's|\.c$||'
        ;;
    gcc)
        # **C コンパイラ (cc1) を作る単位。** cc1 は C_OBJS と BACKEND
        # (main.o と libbackend / libcommon-target / libcommon) から繋がる
        # (gcc/Makefile.in 1818 行)。cc1-checksum.o は含めない —— 他の
        # .o を繋いだ後にその checksum から生成する単位で，他が全部通るまで
        # 作れない。対象ごとの単位 (i386.o など) は
        # configure が OBJS へ足している。変数の値は configure 済みの
        # Makefile から make 自身に展開させる (Makefile.in の @...@ は
        # configure が置き換えるので，Makefile.in からは読めない)。
        # 同じ単位が 2 つの変数に入ることがある (i386-c.o) ので 1 つにする
        [ -s "$work/gcc-gen/gcc/Makefile" ] \
            || die "gcc/ が configure されていない (sh tools/gcc17.sh configure-gcc)"
        gcc_units "C_OBJS C_TARGET_OBJS OBJS OBJS-libcommon-target OBJS-libcommon" main
        # **host hook は host-default にする。** config.host は host の 3 つ組が
        # *-linux* のとき host-linux.o を選ぶ。configure は build と同じ
        # host (x86_64-linux) で走らせているのでそちらになるが，cc1 が走るのは
        # stone の OS で，Linux ではない。host-linux は PCH のために mmap を
        # 呼ぶ。知らない host に config.host が選ぶ既定は host-default.o である
        ;;
    esac
}

# header の閉包を host の cpp に出させる。成功なら経路を 1 行ずつ，
# 失敗なら無い header の名前を標準エラーへ出して 1 を返す。
#
#   -M     -MM ではない。-MM は system 扱いの header を省くが，我々の
#          libc の header もバンドルに要る
#   -undef host の既定 macro (__GNUC__ / __linux__ / __x86_64__ …) を消す。
#          残すのは我々の pp が定義する __STONE__ だけである (__STDC__ は
#          消せない)。これで #if の分岐が我々の pp と揃い，host だけが辿る
#          分岐の header を取り込まず，我々だけが辿る分岐の header を落とさない
#   -std=c89
#          __STDC_VERSION__ を消す。我々の pp は定義しない
closure() {
    lib=${1%%/*}; u=${1#*/}
    # zlib は configure しない。MPFR は config.h を作らず DEFS で渡す
    case $lib in zlib|mpfr) ;; *)
        [ -s "$work/$lib/config.h" ] || die "config.h が無い (sh tools/gcc17.sh configure)" ;;
    esac
    mkdir -p "$(dirname "$work/out/$lib.$u")"   # c-family/ の単位は階層を持つ
    m="$work/out/$lib.$u.M"
    # STONE_GCC17_STUB は headers が置く空の代役の階層。我々の libc の後ろ
    stubdir=""
    [ -n "${STONE_GCC17_STUB:-}" ] && stubdir="-isystem $STONE_GCC17_STUB"
    # **我々の libc は -isystem で書庫の -I より後に探す** (本物の build で
    # system の header が -I の後に探されるのと同じ)。gcc/ は build の階層に
    # config.h などを持ち，それが先に見つからなければならない
    unit_defs_file "$lib" "$u" "$work/out/$lib.$u.defs.h"
    # shellcheck disable=SC2046,SC2086
    if ! "$HOSTCC" -M -std=c89 -undef -D__STONE__=1 -nostdinc \
            $(lib_dirs "$lib" "$u") $(unit_incs "$lib" "$u") \
            -isystem "$ours" $stubdir \
            -include "$work/out/$lib.$u.defs.h" "$(unit_src "$lib" "$u")" \
            > "$m" 2> "$m.err"; then
        grep -m1 -oE 'fatal error: [^:]+: No such file' "$m.err" \
            | sed 's/fatal error: //; s/: No such file//' >&2
        return 1
    fi
    # 単位自身のソースは除く。**経路で比べる** —— 名前の末尾で比べると，
    # libdecnumber の bid/decimal32.c が取り込む dpd/decimal32.c まで除いていた
    tr -s ' \\\n' '\n' < "$m" | grep -vE ':$|^$' \
        | grep -vxF "$(unit_src "$lib" "$u")" | sort -u
}

# 閉包を，無い header を埋めながら閉じさせる。
#
# **cpp は最初に無かった header で止まる。** その先に何が無いかは判らない
# ので，無い header を**空の代役** (tmp/g17u/stub) で埋めながら閉じるまで
# 繰り返す。代役は我々の libc の後ろに置くので，在るものは本物が読まれる。
#
# 代役は単位をまたいで共有する (一度置けば次の単位は止まらない)。その単位に
# 無い header は，**閉じた閉包のうち代役の階層にある経路**として読み取る。
# 共有しても単位ごとに正確に出る。名前は $work/out/<単位>.missing に置く
# (この関数は $( ) の中で呼ばれるので，変数では返せない)。
#
# 閉じた閉包 (代役を含む) を標準出力に出す。代役を含めるのは，そのまま
# バンドルして pp に通すためである —— 空の代役でも型が在れば先へ進めるし，
# 無ければ host 側の検査が decl として名指しする
stub="$work/stub"
closure_all() {
    lib=${1%%/*}; u=${1#*/}
    mkdir -p "$stub" "$work/out"
    mf="$work/out/$lib.$u.missing"
    mkdir -p "$(dirname "$mf")"
    i=0
    while [ "$i" -lt 32 ]; do
        if out=$(STONE_GCC17_STUB="$stub" closure "$1" 2> "$mf.err"); then
            printf '%s\n' "$out" | grep "^$stub/" | sed "s|^$stub/||" | tr '\n' ' ' \
                | sed 's/ $//' > "$mf"
            printf '%s\n' "$out"
            return 0
        fi
        h=$(cat "$mf.err")
        # 名前が取れない失敗 (cpp の別の誤り) は "?" で残す
        [ -n "$h" ] || { echo "?" > "$mf"; return 1; }
        mkdir -p "$stub/$(dirname "$h")"
        : > "$stub/$h"
        i=$((i + 1))
    done
    echo "?" > "$mf"
    return 1
}

# 単位ごとに閉包を取り，我々の libc に無い header を名指しで数える。
# ビルドチェーンも QEMU も要らない。
#
# **無い header の数ではなく単位の数で数える** —— 1 つの header が何単位を
# 妨げているかが，対応する順番を決める
headers() {
    [ -s "$work/libiberty/config.h" ] || die "config.h が無い (sh tools/gcc17.sh configure)"
    t="$work/headers.txt"
    rm -rf "$stub"
    : > "$t"
    for lib in ${1:-libiberty libcpp}; do
        for u in $(unit_list "$lib"); do
            out=$(closure_all "$lib/$u") || true
            missing=$(cat "$work/out/$lib.$u.missing")
            if [ -z "$missing" ]; then
                printf '%s/%s\tok\t%s\n' "$lib" "$u" \
                    "$(printf '%s\n' "$out" | grep -vc "^$stub/")"
            else
                printf '%s/%s\thdr\t%s\n' "$lib" "$u" "$missing"
            fi
        done
    done | tee "$t"
    echo
    echo "headers: $(grep -c "$(printf '\tok\t')" "$t") 単位は閉包が閉じる / $(grep -c "$(printf '\thdr\t')" "$t") 単位は header が無い"
    echo "無い header (妨げている単位の数):"
    grep "$(printf '\thdr\t')" "$t" | cut -f3 | tr ' ' '\n' | sort | uniq -c | sort -rn | sed 's/^/  /'
}

# 我々の header そのものが host の C89 検査で出す診断を，先に控えて
# おく。単位の診断からこれを引き，**単位の側の ISO C 違反だけ**を残す
# (我々の inttypes.h の long long を GCC のせいにしない)
baseline_iso() {
    b="$work/out/baseline.iso"
    [ -s "$b" ] && return 0
    mkdir -p "$work/out"
    for h in "$ours"/*.h "$ours"/sys/*.h; do
        printf '#include <%s>\n' "${h#"$ours"/}"
    done > "$work/out/baseline.c"
    # 診断が 1 つも無ければ grep が 1 を返し，空の baseline が正しい答である。
    # 末尾の空白は落として揃える (単位側は read が落とすので，こちらも落とす)
    "$HOSTCC" -fsyntax-only -std=c89 -pedantic-errors -nostdinc -I"$ours" \
        -include "$shim" "$work/out/baseline.c" 2>&1 \
        | grep -oE 'error: ISO C[^[]*' | sed 's/ *$//' | sort -u > "$b" || true
    return 0
}

# 1 単位を通す。結果は "書庫/単位 <状態> <詳細>" の 1 行 (TAB 区切り)。
#
#   ok    .o ができた (詳細は大きさ)
#   hdr   我々の libc に header が無い (詳細は名前)。**空の代役で埋めて先へ
#         進め，その結果を "-> <状態> <詳細>" として後ろに足す。** 型が
#         既に在れば通るし，無ければ decl として名指しされる。1 行で
#         「何が無いか」と「それを埋めたら何が起きるか」の両方が読める
#   cap   容量の上限 (pp16 のバンドル 64 メンバ / cc の 6)
#   pp    我々の pp が落ち，host の cpp は C89 として通す。**我々の pp の不足**
#   ppext 我々の pp が落ち，host の cpp も C89 として拒む。規格の外の形
#         (詳細は host の診断と我々の終了コード)
#   decl  我々の .i を host が GNU C としても通さない。宣言か型が我々の
#         libc に無いことがほとんどである (詳細は host の最初の診断)
#   ext   我々が拒み，host も C89 として拒む。GNU / C99 の拡張である
#         (詳細は host の ISO C 診断)。Stage 18 の対象
#
#         **限界: 同じものを拒んでいるとは限らない。** 我々の cc は終了
#         コードしか言わないので，host の ISO C 診断が我々の拒む理由だと
#         いう保証は無い。実際に libcpp/identifiers は，我々が cast の型名
#         (8.3 の 9) で拒み，host は別の行の offsetof を ISO C 違反と言って
#         いた。9 を通したら ok になり，offsetof の方は**我々が元から
#         受けていた**ことが判った (docs/stage017-gcc.md 8.6)。
#         理由を名指しするには where で 1 単位ずつ絞るしかない
#   gap   我々だけが拒む。**我々の C89 適合の不足** (詳細は cc の終了コード)
#   run   OS 側の pp で，実行そのものが立ち上がらなかった。適合の話ではない
#
# 拒んだ理由を我々の cc は終了コードでしか言わないので，**同じ .i を host
# に読ませて**分類する (tools/diff17.sh と同じ方法)。.i は我々の pp が我々の
# header で作ったものなので，host に含めさせる header は無い
unit() {
    lib=${1%%/*}; u=${1#*/}
    case "$PP_ENGINE" in
    os) [ -s "$ppos" ] || die "OS 側のイメージが無い: $ppos (sh tools/build.sh stage017)" ;;
    *)  [ -s "$pp16" ] || die "ビルドチェーンのイメージが無い: $pp16 (sh tools/build.sh all)" ;;
    esac
    [ -s "$cc15" ] || die "ビルドチェーンのイメージが無い: $cc15 (sh tools/build.sh all)"
    mkdir -p "$(dirname "$work/out/$lib.$u")"
    o="$work/out/$lib.$u"
    hdrs=$(closure_all "$1") || true
    missing=$(cat "$work/out/$lib.$u.missing")
    if [ "$missing" = "?" ]; then
        printf '%s\thdr\t?\n' "$1"
        return 0
    fi
    # 無い header があれば，行の頭はそれで，先の結果を "->" で連結する
    lead=""
    [ -n "$missing" ] && lead="hdr	$missing -> "
    printf '%s\t%s' "$1" "$lead"
    unit_run "$1" "$hdrs" "$o"
}

# 閉包 (代役を含む) をバンドルして pp16 -> cc15v に通し，状態と詳細を出す
unit_run() {
    lib=${1%%/*}; u=${1#*/}
    hdrs=$2; o=$3
    # バンドルのメンバ。我々の libc の header は include からの相対経路を名前にする
    # (<sys/time.h> は "sys/time.h" で探される)。代役も同じ。それ以外は
    # basename —— libiberty / libcpp / include の間に同名の header は無い
    members=""; n=1
    for h in $hdrs; do
        case $h in
        "$ours"/*) name=${h#"$ours"/} ;;
        "$stub"/*) name=${h#"$stub"/} ;;
        *)         name=$(basename "$h") ;;
        esac
        members="$members $name=$h"; n=$((n + 1))
        # **gcc/ は階層つきの名前でも含める** ("config/i386/i386.h" や
        # "c-family/c-common.h")。pp18 / pp19 は #include の綴りとメンバ名を
        # そのまま比べるので，綴りの数だけ名前が要る。綴りは探索パス
        # (-I) から見た相対経路である。同じ階層からの "c-common.def" の
        # ような綴りは basename の方が受ける
        # libdecnumber の bid/ の単位も "dpd/decimal32.c" の綴りで取り込む
        # GMP の mpn/generic/hgcd2.c は "mpn/generic/hgcd2-div.h" と書く
        case $lib in gcc|libdecnumber|gmp|mpfr|mpc) ;; *) continue ;; esac
        for _i in $(lib_dirs "$lib" "$u"); do
            _dir=${_i#-I}
            case $h in
            "$_dir"/*/*)
                _rel=${h#"$_dir"/}
                case " $members " in *" $_rel="*) ;; *)
                    members="$members $_rel=$h"; n=$((n + 1)) ;;
                esac
                ;;
            esac
        done
    done
    max=$(pp_members_max)
    if [ "$n" -gt "$max" ]; then
        printf 'cap\tpp members=%s > %s\n' "$n" "$max"
        return 0
    fi

    # **落ちるのが本題である。** この script は set -e で走るので，拒む
    # ことを期待する呼び出しは if で受けて終了コードを取る。if なしで置くと
    # rc=$? に届く前に script ごと終わり，units では tee の手前が消えて
    # 表が途中で切れる
    # **HAVE_CONFIG_H を与える。** libiberty の単位は #ifdef HAVE_CONFIG_H の
    # 下で config.h を読む。GCC の build は -DHAVE_CONFIG_H でビルドするが，pp16 に
    # -D は無い。同じ意味の駆動 file を本体にし，単位そのものはバンドルのメンバと
    # して 1 文字も変えずに含める。config.h が読まれないと HAVE_STRING_H
    # などが定義されず，<string.h> が読み飛ばされて size_t が無い .i になる
    # gcc/ はさらに IN_GCC などを与える (unit_flags)。定義は Makefile から読む
    unit_defs_file "$lib" "$u" "$o.defs.h"
    { cat "$o.defs.h"; printf '#include "%s.c"\n' "$u"; } > "$o.drv.c"
    # **バンドルは file に書き出してから渡す。** OS 側の pp はイメージへ詰めるので
    # 実体が要る。ベアメタル実行の pp16 も同じ file を読ませる —— 両方の系に同じ
    # バイト列を与えないと，違いが pp の世代のものだと言えない
    # shellcheck disable=SC2086
    sh tools/bundle.sh $members "$u.c=$(unit_src "$lib" "$u")" "$o.drv.c" > "$o.b"
    if pp_run "$o.b" "$o.i" "$o.pp.err"; then
        rc=0
    else
        rc=$?
    fi
    if [ "$rc" -eq 125 ]; then
        # OS 側の実行そのものが立ち上がらなかった。pp の終了コードでは
        # ないので，通った・拒んだのどちらにも数えない
        printf 'run\tOS が rc を出さなかった (%s)\n' "$o.pp.err"
        return 0
    fi
    if [ "$rc" -eq 6 ]; then
        # 容量超過。cc の 6 と同じで，適合の話ではなくバッファ容量の話である
        printf 'cap\tpp 6\n'
        return 0
    fi
    if [ "$rc" -ne 0 ]; then
        # pp も終了コードしか言わない。cc と同じ方法で，**同じ入力を host の
        # cpp に C89 として読ませて**分類する。host も拒めば規格の外の形
        # (ppext。たとえば macro 展開で defined が現れる形は 6.10.1 の
        # 未定義動作で，GCC は受けるが我々は 4 で拒む)，host が通せば
        # 我々の pp の不足 (pp) である
        # shellcheck disable=SC2046
        if "$HOSTCC" -E -std=c89 -pedantic-errors -undef -D__STONE__=1 -nostdinc \
                $(lib_dirs "$lib" "$u") $(unit_incs "$lib" "$u") \
                -isystem "$ours" -isystem "$stub" -include "$o.defs.h" \
                "$(unit_src "$lib" "$u")" > /dev/null 2> "$o.hpp.log"; then
            printf 'pp\t%s\n' "$rc"
        else
            printf 'ppext\t%s (pp %s)\n' \
                "$(grep -m1 -oE 'error: .*' "$o.hpp.log" | cut -c1-90)" "$rc"
        fi
        return 0
    fi

    if sh tools/env.sh qemu "$cc15" < "$o.i" > "$o.o" 2> "$o.cc.err"; then
        rc=0
    else
        rc=$?
    fi
    if [ "$rc" -eq 0 ]; then
        printf 'ok\t%s\n' "$(wc -c < "$o.o" | tr -d ' ')"
        return 0
    fi
    if [ "$rc" -eq 6 ]; then
        printf 'cap\tcc 6\n'
        return 0
    fi

    # ここから host に訊く。-x c で前処理から通す (.i のままだと -include
    # が有効にならない)。我々の .i に指令は残っていないので，通し直しても変わらない。
    #
    # **末尾の EOT (0x04) を落とす。** pp16 は出力の終わりにバンドルの終端記号を
    # 付け，cc15v はそれを終端として読む。host には "stray '\4'" になり，
    # それだけで gnu89 の検査が落ちて，本当は通る単位まで decl に見えた
    tr -d '\004' < "$o.i" > "$o.host.c"
    # **gcc/ は host にも ILP32 で読ませる。** gcc/ は RV32 の語長で configure
    # してあり (configure_gcc)，real.h などが翻訳時に語長を表明する
    # (extern char test_real_width[...])。64 bit の host で読むと，我々の
    # .i が正しくても表明が負の大きさになって decl に見える。-fsyntax-only
    # なので 32 bit の libc は要らない
    hostw=""
    [ "$lib" = gcc ] && hostw="-m32"
    # shellcheck disable=SC2086
    if ! "$HOSTCC" $hostw -fsyntax-only -std=gnu89 -w -include "$shim" -x c "$o.host.c" \
            > "$o.h1.log" 2>&1; then
        printf 'decl\t%s\n' "$(grep -m1 -oE 'error: .*' "$o.h1.log")"
        return 0
    fi
    baseline_iso
    # shellcheck disable=SC2086
    "$HOSTCC" $hostw -fsyntax-only -std=c89 -pedantic-errors -include "$shim" -x c "$o.host.c" \
        > "$o.h2.log" 2>&1 || true
    # ISO C の診断が 1 つも無ければ grep が 1 を返す。それも答である。
    #
    # **限界。** 引くのは診断の文面なので，単位自身が long long を使って
    # いても我々の header と同じ文面なら隠れる。long long は C99 / GNU の
    # 形で Stage 18 の側の話なので，ここでは受け入れる
    iso=$(grep -oE 'error: ISO C[^[]*' "$o.h2.log" | sed 's/ *$//' | sort | uniq -c \
        | sort -rn | while read -r _ msg; do
              grep -qxF "$msg" "$work/out/baseline.iso" || { echo "$msg"; break; }
          done) || true
    if [ -n "$iso" ]; then
        printf 'ext\t%s\n' "$iso"
    else
        printf 'gap\t%s\n' "$rc"
    fi
}

# gap の位置を絞る。cc は終了コードしか言わないので，.i を関数の境界
# (行頭の "}") で頭から切り詰めながら与え，**最初に同じ終了コードで
# 落ちる塊**を出す。切り詰めた先で未解決の前方参照が残ると 2 になるが，
# それは探している誤りではないので先へ進む。
#
#   gcc17.sh where <lib>/<unit>   (先に unit を通して .i を作っておく)
where() {
    lib=${1%%/*}; u=${1#*/}
    o="$work/out/$lib.$u"
    [ -s "$o.i" ] || die ".i が無い (sh tools/gcc17.sh unit $1)"
    if sh tools/env.sh qemu "$cc15" < "$o.i" > /dev/null 2>&1; then
        echo "$1: cc は通す (gap ではない)"
        return 0
    else
        want=$?
    fi
    total=$(wc -l < "$o.i" | tr -d ' ')
    prev=0
    for end in $(grep -n '^}' "$o.i" | cut -d: -f1) "$total"; do
        # **終端記号 (0x04) を付け直す。** 切り詰めると pp16 が末尾に置いた
        # EOT が消え，cc15v は入力の終わりを待ったまま QEMU の打ち切り
        # (既定 900 秒) まで止まる
        { head -n "$end" "$o.i"; printf '\004'; } > "$o.cut.i"
        if sh tools/env.sh qemu "$cc15" < "$o.cut.i" > /dev/null 2>&1; then
            rc=0
        else
            rc=$?
        fi
        if [ "$rc" -eq "$want" ]; then
            echo "$1: cc が $want で落ちる最初の塊は .i の $((prev + 1))〜$end 行"
            sed -n "$((prev + 1)),${end}p" "$o.i" | grep -vE '^\s*$' | tail -40 \
                | sed 's/^/  | /'
            return 0
        fi
        prev=$end
    done
    echo "$1: 塊ごとには落ちない (誤りが塊をまたぐ)"
}

units() {
    t="$work/units.txt"
    m="$work/units.meta"
    : > "$t"
    # **その表が何に対する表かを先に言う。** どの libc の header で閉包を
    # 取ったか，pp をどちらの系で実行したかで同じ単位の状態が変わる。
    # 8 章は一度これを言わずに測って，ベアメタル実行側の libc の表を OS 側の
    # 表として読んだ (docs/stage017-gcc.md 8.1)。表とは別の file にも
    # 残すので，後から表だけを見ても基準を辿れる
    {
        printf 'source=%s\n' "$src_name"
        # **リポジトリからの相対で書く。** 絶対経路を書くと，測った
        # 機械の名前が記録に混じる (誰のホームディレクトリの下にあったかは基準ではない)
        printf 'libc=%s\n' "$(echo "$ours" | sed "s|^$repo_root/||")"
        printf 'pp-engine=%s\n' "$PP_ENGINE"
        printf 'pp=%s\n' "$(case "$PP_ENGINE" in os) echo "$ppos (OS)" ;; *) echo "$pp16" ;; esac)"
        printf 'cc=%s\n' "$cc15"
    } | tee "$m"
    echo
    # 通すべき単位の数を先に数えておく。表と突き合わせるためである
    want=0
    for lib in ${1:-libiberty libcpp}; do
        want=$((want + $(unit_list "$lib" | grep -c . || true)))
    done
    # STONE_GCC17_JOBS で単位を並列に通す (gcc/ は 1 単位が数 MB あり，
    # 1 本ずつでは数時間かかる)。各単位は結果を自分の .row へ書き，
    # **表は単位の一覧の順に並べ直す** —— 終わった順に並べると，同じ測定の
    # 表が実行ごとに違って見える
    jobs=${STONE_GCC17_JOBS:-1}
    for lib in ${1:-libiberty libcpp}; do
        unit_list "$lib" | grep . | sed "s|^|$lib/|"
    done > "$work/units.list"
    # 共有する控え (host の ISO C 診断の基準) は並列にする前に 1 度だけ作る
    baseline_iso
    # **再開** (STONE_GCC17_RESUME=1)。gcc/ の全単位は数時間かかり，途中で
    # 止まると最初からやり直しになる。測る基準 (表の頭と cc の SHA-256) が
    # 前回と同じときだけ，書き終えた .row を残して欠けた単位だけを通す。
    # 書き終えた .row は「単位名 タブ 状態」の 1 行だけである。unit は名前を
    # 先に書くので，途中で止まった .row は名前だけで終わっている。
    # 基準が違えば別の cc の結果が混ざるので，すべて消す
    stamp="$work/out/units.stamp"
    cur=$( { cat "$m"; sha256sum < "$cc15"; } )
    todo="$work/units.todo"
    if [ "${STONE_GCC17_RESUME:-0}" = 1 ] && [ -f "$stamp" ] \
        && [ "$(cat "$stamp")" = "$cur" ]; then
        while IFS= read -r lu; do
            r="$work/out/${lu%%/*}.${lu#*/}.row"
            # 1 行だけで，1 列目がこの単位名，2 列目が状態 (ok / gap …)。
            # 打ち切られた単位は「単位名 タブ」だけで終わっている
            if [ -f "$r" ] && awk -F '\t' -v u="$lu" \
                'NR == 1 && $1 == u && $2 ~ /^[a-z]+$/ { ok = 1 }
                 END { exit !(ok && NR == 1) }' "$r"; then
                continue
            fi
            echo "$lu"
        done < "$work/units.list" > "$todo"
        echo "再開: 残り $(wc -l < "$todo" | tr -d ' ') 単位"
    else
        find "$work/out" -name "*.row" -exec rm -f {} +
        printf '%s\n' "$cur" > "$stamp"
        cp "$work/units.list" "$todo"
    fi
    # 1 単位が die で落ちても他は続ける。欠けた行は下の長さの検査が捕まえる
    xargs -P "$jobs" -n 1 sh "$0" unit-row < "$todo" || true
    while IFS= read -r lu; do
        cat "$work/out/${lu%%/*}.${lu#*/}.row" 2> /dev/null || true
    done < "$work/units.list" | tee "$t"
    echo
    got=$(wc -l < "$t" | tr -d ' ')
    echo "units: $got 単位"
    cut -f2 "$t" | sort | uniq -c | sort -rn | sed 's/^/  /'
    # **短い表を成功として返さない。** 左辺が die で終了しても pipeline の
    # 終了コードは tee のものなので，途中で切れた表がそのまま残り，
    # 呼んだ側は 0 を受け取る。実際に実行中の tmp/build/pp18 を消して
    # しまい，17 行の表が rc 0 で出た。**表の長さは数えれば判る**
    [ "$got" -eq "$want" ] \
        || die "表が途中で切れている (単位 $want / 表 $got 行。$t を見る)"
}

# ---- cc1 をリンクする材料 (docs/stage017-gcc.md 8.15) ----
#
# units が作った .i を，**遠距離呼出し** (`#pragma stone far_call`。cc15am) で
# 訳し直して $work/obj に置く。units の .o は分類のためのもので，呼出しが
# jal (前後 1 MiB) なので 128 MB を超える cc1 には組めない。
#
# 出来た .o は ELF の大きさの整合を見る。節表は cc15am の .o の末尾にあり，
# 「節表の位置 + 個数 × 大きさ」がファイルの長さに一致しなければ壊れている
# (QEMU の UART が出力の途中を捨てたことがある。tools/run-qemu.sh)

# ELF の 32 bit 語 / 16 bit 語を読む (リトルエンディアン)
elf_u32() {
    od -An -tu4 -j "$2" -N 4 "$1" | tr -d ' '
}
elf_u16() {
    od -An -tu2 -j "$2" -N 2 "$1" | tr -d ' '
}

# $1 の .o が節表で終わっているか
elf_whole() {
    [ -s "$1" ] || return 1
    [ "$(od -An -c -N 4 "$1" | tr -d ' ')" = '177ELF' ] || return 1
    _shoff=$(elf_u32 "$1" 32)
    _shes=$(elf_u16 "$1" 46)
    _shn=$(elf_u16 "$1" 48)
    [ $((_shoff + _shes * _shn)) -eq "$(wc -c < "$1" | tr -d ' ')" ]
}

# .o を作った入力の鍵。cc と .i のどちらが変わっても違う値になる
obj_key() {
    { sha256sum < "$cc15"; sha256sum < "$1"; } | sha256sum | cut -d' ' -f1
}

# 1 単位を遠距離呼出しで訳す。結果を 1 行で出す
object1() {
    lu=$1
    i="$work/out/${lu%%/*}.${lu#*/}.i"
    o="$work/obj/${lu%%/*}.${lu#*/}.o"
    [ -s "$i" ] || { printf '%s\tnoi\n' "$lu"; return 0; }
    mkdir -p "$(dirname "$o")"
    if { printf '#pragma stone far_call\n'; cat "$i"; } \
            | sh tools/env.sh qemu "$cc15" > "$o.tmp" 2> /dev/null; then
        if elf_whole "$o.tmp"; then
            mv "$o.tmp" "$o"
            obj_key "$i" > "$o.key"
            printf '%s\tok\t%s\n' "$lu" "$(wc -c < "$o" | tr -d ' ')"
        else
            printf '%s\tbroken\n' "$lu"
        fi
    else
        printf '%s\tcc\t%s\n' "$lu" "$?"
    fi
}

objects() {
    [ -s "$cc15" ] || die "ビルドチェーンのイメージが無い: $cc15 (sh tools/build.sh all)"
    mkdir -p "$work/obj"
    jobs=${STONE_GCC17_JOBS:-1}
    # 既に出来ていて壊れておらず，**鍵 (cc と .i の SHA-256) が今と同じ** .o は
    # 飛ばす。cc だけで判じると，configure や header を変えて units を通し
    # 直した後も古い .o を使い続ける (自動レビューの指摘)
    for lib in ${1:-libiberty libcpp gcc}; do
        unit_list "$lib" | grep . | sed "s|^|$lib/|"
    done | while IFS= read -r lu; do
        _o="$work/obj/${lu%%/*}.${lu#*/}.o"
        _i="$work/out/${lu%%/*}.${lu#*/}.i"
        if elf_whole "$_o" && [ -s "$_i" ] && [ -f "$_o.key" ] \
                && [ "$(cat "$_o.key")" = "$(obj_key "$_i")" ]; then
            continue
        fi
        echo "$lu"
    done > "$work/obj.todo"
    echo "objects: $(wc -l < "$work/obj.todo" | tr -d ' ') 単位を訳す"
    # -r: 訳すものが無ければ object1 を呼ばない (GNU xargs は空の入力でも
    # 1 度は呼ぶので，単位名の無い行が誤りとして残っていた)
    xargs -r -P "$jobs" -n 1 sh "$0" object1 < "$work/obj.todo" | tee "$work/obj.log"
    bad=$(awk -F '\t' '$2 != "ok"' "$work/obj.log" | wc -l | tr -d ' ')
    [ "$bad" -eq 0 ] || die "$bad 単位が .o にならなかった ($work/obj.log)"
}

# cc1 を組む (docs/stage017-gcc.md 8.15)。本物の build と同じく，C の
# 前処理系 (C_OBJS / C_TARGET_OBJS) と main と cc1-checksum を必ず組み，
# 残り (OBJS = libbackend.a，libcommon-target.a，libcommon.a，libiberty /
# libcpp / libdecnumber / zlib / GMP / MPFR / MPC) は**ライブラリの部品**
# として未定義の名前を定義するものだけを組む。OBJS には tree-mudflap と
# 同じ名前を定義する tree-nomudflap (C 以外の前処理系のための代役) が
# あり，全部を必ず組むと名前が重なる。
#
# 並びは libc26 と実行時ルーチンが先である。libc の部品は前置部の syscall
# スタブを jal で呼ぶので，前置部から 1 MiB 以内に要る (stage015/ld18.md)。
#
# cc1-checksum.c は本物の build では genchecksum が実行ファイルの MD5 を
# 書く。cc1 はこれを PCH の照合にだけ使う。我々は PCH を使わないので
# 0 の 16 バイトに固定する (同じ入力から同じ cc1 ができる)
link_libs="libiberty libcpp libdecnumber zlib gmp mpfr mpc"
link_cc1() {
    objects "gcc $link_libs"
    c=$work/obj/cc1-checksum
    { printf '%s\n' '#pragma stone far_call' \
        'const unsigned char executable_checksum[16] = { 0 };'; printf '\004'; } \
        | sh tools/env.sh qemu "$cc15" > "$c.o" \
        || die "cc1-checksum.c を訳せない"
    set -- -L tmp/build/l26_*.o tmp/build/rt64.o tmp/build/rtfp.o -N
    forced=$(gcc_units "C_OBJS C_TARGET_OBJS" main)
    for u in $forced; do
        set -- "$@" "$work/obj/gcc.$u.o"
    done
    set -- "$@" "$c.o" -L
    for u in $(gcc_units "OBJS OBJS-libcommon-target OBJS-libcommon"); do
        case " $(echo $forced) " in *" $u "*) continue ;; esac
        set -- "$@" "$work/obj/gcc.$u.o"
    done
    for lib in $link_libs; do
        for u in $(unit_list "$lib"); do
            set -- "$@" "$work/obj/$lib.$u.o"
        done
    done
    # データスタックは 8 MiB。cc1 は木を再帰で辿る (fold / expand / gimplify)
    sh tools/ld18.sh -s "${STONE_GCC17_DSTK:-8388608}" -o "$work/cc1" "$@"
    echo "cc1: $(wc -c < "$work/cc1" | tr -d ' ') バイト ($work/cc1)"
}

# cc1 を stone の OS (kernel29) の上で走らせる (docs/stage017-gcc.md 8.15)。
# 根に cc1 / sh2 / 入力を置いて sfs4 に詰め，sh2 が go.sh を実行する。
# 出力は「rc <終了コード>」の行と，訳した .s (あれば) である。
# .s は端末を通さず，走らせた後の根から取り出す。sh2 の cat は中身を文字列の
# 置き場 (256 KiB) に読むので，gcc/c-decl の .s で「out of string space」に
# なった。根は $work/run/out，STONE_GCC17_KEEP=<dir> ならそこへ取り出す
# (-fdump-* の突き合わせ)。
# 根の項目の上限は STONE_GCC17_MAXENT (既定 128。多いと sfs4 の引きが遅くなる)。
#
# 窓は 512 MiB (kernel27 以降)。cc1 は 100 MiB を超えるので，イメージは
# 256 MiB 取る。RAM ファイルの組み方は tests/stage017 の runroot7 と同じ。
#
# kernel29 は RAM 2 GiB を使い，sfs の窓は 0xe000_0000 にある (RAM ファイルの
# 0x6000_0000 から先)。kernel28 のユーザ領域 256 MiB では cc1 (142 MB) の
# ヒープが約 115 MB しか残らず，gcc/insn-recog の -O2 で記憶域が尽きた
run_ram=2147483648
run_win=1610612736
run_cc1() {
    [ -s "$work/cc1" ] || die "cc1 が無い (sh tools/gcc17.sh link)"
    f=$1; shift
    [ -s "$f" ] || die "入力が無い: $f"
    r=$work/run
    rm -rf "$r" "$work/run.img" "$work/run.ram"
    mkdir -p "$r/root"
    cp "$work/cc1" "$r/root/cc1"
    cp tmp/build/sh2.bin "$r/root/sh2"
    cp "$f" "$r/root/t.c"
    printf 'cc1 %s t.c -o t.s\necho "rc $?"\n' "${*:--quiet}" > "$r/root/go.sh"
    printf 'sh2 go.sh\n' > "$r/root/boot"
    sh tools/sfs4.sh pack "$r/root" "$work/run.img" 268435456 "${STONE_GCC17_MAXENT:-128}" > /dev/null \
        || die "sfs4 に詰められない"
    dd if=/dev/null of="$work/run.ram" bs=1 seek="$run_ram" 2> /dev/null
    dd if="$work/run.img" of="$work/run.ram" bs=64K oflag=seek_bytes \
        seek="$run_win" conv=notrunc 2> /dev/null
    # RAM ファイルはリポジトリからの相対で渡す。コンテナの中の QEMU は
    # ホストの絶対経路を見られない (tools/env.sh はリポジトリだけを渡す)
    STONE_QEMU_RAMFILE="${work#"$repo_root"/}/run.ram" STONE_QEMU_RAM=2G \
        sh tools/env.sh qemu tmp/build/kernel29.bin < /dev/null
    # 走らせた後の根 (t.s，cc1 が書いた -fdump-* のファイルなど) を取り出す。
    # RAM ファイルの窓の位置からイメージを切り出す
    o=${STONE_GCC17_KEEP:-$r/out}
    dd if="$work/run.ram" of="$work/run.out.img" bs=64K iflag=skip_bytes,count_bytes \
        skip="$run_win" count=268435456 2> /dev/null
    rm -rf "$o"
    sh tools/sfs4.sh unpack "$work/run.out.img" "$o" > /dev/null \
        || die "走らせた後の根を取り出せない"
    rm -f "$work/run.out.img"
    if [ -f "$o/t.s" ]; then cat "$o/t.s"; fi
}

# 突き合わせの基準になる cc1 を host で組む (docs/stage017-gcc.md 8.15)。
# 同じ GCC 4.7.4 の同じ構成 (target = $GCC17_TARGET，C だけ) を host の cc で
# 組む。GCC は host に依らず同じ .s を出すことを目指しているので，我々の
# cc1 の出力はこれとバイト単位で一致するはずである。食い違えば我々の側
# (cc / libc / 構成) を疑う
#
# configure-gcc が作った gcc-gen (gen* の生成物・host の gmp / mpfr) に，
# cc1 がリンクする libcpp / libdecnumber / zlib / mpc を足す。libiberty は
# build = host なので build 用のものをそのまま使う
host_cc1() {
    [ -s "$work/gcc-gen/gcc/Makefile" ] \
        || die "gcc/ が configure されていない (sh tools/gcc17.sh configure-gcc)"
    build=$(sh "$src/config.guess")
    g="$work/gcc-gen"
    hostcflags='-O0 -std=gnu89 -fcommon -w'
    [ -e "$g/libiberty" ] || ln -s "build-$build/libiberty" "$g/libiberty"
    for lib in libcpp libdecnumber zlib; do
        [ -s "$g/$lib/Makefile" ] && continue
        mkdir -p "$g/$lib"
        (cd "$g/$lib" && CFLAGS="$hostcflags" sh "$src/$lib/configure" \
            --srcdir="$src/$lib" --target="$GCC17_TARGET" > configure.log 2>&1 \
            && make > make.log 2>&1) \
            || die "host の $lib が組めない ($g/$lib)"
    done
    if [ ! -s "$g/mpc/src/.libs/libmpc.a" ]; then
        mkdir -p "$g/mpc"
        (cd "$g/mpc" && sh "$ext/mpc/configure" --disable-shared \
            --with-gmp-include="$g/gmp" --with-gmp-lib="$g/gmp/.libs" \
            --with-mpfr-include="$ext/mpfr/src" --with-mpfr-lib="$g/mpfr/src/.libs" \
            > configure.log 2>&1 && make > make.log 2>&1) \
            || die "host の mpc が組めない ($g/mpc)"
    fi
    (cd "$g/gcc" && make GMPINC="-I$g/gmp -I$ext/mpfr/src -I$ext/mpc/src" \
        GMPLIBS="-L$g/mpc/src/.libs -lmpc -L$g/mpfr/src/.libs -lmpfr -L$g/gmp/.libs -lgmp" \
        cc1 > cc1.log 2>&1) \
        || die "host の cc1 が組めない ($g/gcc/cc1.log)"
    echo "host cc1: $g/gcc/cc1"
}

# 単位の .i (我々の pp と libc の header で前処理したもの) を，stone の OS の
# 上の cc1 と host の cc1 で訳し，.s を突き合わせる (docs/stage017-gcc.md 8.15)。
# 結果を 1 行で出す: 単位名 / 選択肢 / identical か diff か / 行数 / OS の上の秒数。
# 食い違いは $work/cmp/<単位>.diff に残す。
#
# **`.long` の値は 32 bit の符号なしに揃えてから比べる。** GCC は浮動小数点の
# 定数を host の long の配列 (real_to_target) から出す。host の long が
# 64 bit なら 0..2^32-1 の値が CONST_INT になって正で出，32 bit なら同じ
# ビット列が負で出る (0x9999999a が 2576980378 と -1717986918)。GCC 自身の
# host 依存で，アセンブラが作るバイト列は同じである
norm_long() {
    awk '$1 == ".long" && $2 ~ /^-[0-9]+$/ { printf "\t.long\t%.0f\n", $2 + 4294967296; next } { print }' "$1"
}

cmp_cc1() {
    lu=$1; shift
    [ -x "$work/gcc-gen/gcc/cc1" ] || die "host の cc1 が無い (sh tools/gcc17.sh host-cc1)"
    i="$work/out/${lu%%/*}.${lu#*/}.i"
    [ -s "$i" ] || die ".i が無い (sh tools/gcc17.sh unit $lu)"
    c=$work/cmp
    n=$(echo "$lu" | tr '/' '.')
    mkdir -p "$c/ref"
    # pp が末尾に置く終端記号 (0x04) は cc1 の入力ではない。
    # 我々の stdarg.h の va_start は cc の組込みの __va_ptr を読むが，GCC には
    # 無いので，使う単位は両方の cc1 が 5 で拒んでいた (gcc/ の可変長の関数を
    # 定義する単位)。突き合わせの入力として両方が受ける C にするため，宣言を
    # 1 行足し，行番号を行の目印 (# 1) で元に戻す
    if grep -q __va_ptr "$i"; then
        { printf 'extern char *__va_ptr;\n# 1 "t.c"\n'; tr -d '\004' < "$i"; } > "$c/$n.c"
    else
        tr -d '\004' < "$i" > "$c/$n.c"
    fi
    cp "$c/$n.c" "$c/ref/t.c"
    t0=$(date +%s)
    run_cc1 "$c/$n.c" -quiet -fpreprocessed "$@" > "$c/$n.out" 2>&1
    t1=$(date +%s)
    # host の cc1 が拒む入力は突き合わせられないので ref-error として行を出す
    rrc=0
    (cd "$c/ref" && "$work/gcc-gen/gcc/cc1" -quiet -fpreprocessed "$@" t.c -o ref.s 2> ref.err) || rrc=$?
    if [ "$rrc" -ne 0 ]; then
        printf '%s\t%s\tref-error (host rc %s; %s)\t-\t%ss\n' "$lu" "$*" "$rrc" \
            "$(grep -E '^!|^rc' "$c/$n.out" | tr '\n' ' ')" "$((t1 - t0))"
        return 0
    fi
    awk 'f { print } /^rc / { f = 1 }' "$c/$n.out" > "$c/$n.raw.s"
    norm_long "$c/$n.raw.s" > "$c/$n.s"
    norm_long "$c/ref/ref.s" > "$c/ref/ref.norm.s"
    mv "$c/ref/ref.norm.s" "$c/ref/ref.s"
    if cmp -s "$c/ref/ref.s" "$c/$n.s"; then
        r=identical
        rm -f "$c/$n.diff"
    else
        r="diff ($(grep -E '^!|^rc' "$c/$n.out" | tr '\n' ' '))"
        diff "$c/ref/ref.s" "$c/$n.s" > "$c/$n.diff" || true
    fi
    printf '%s\t%s\t%s\t%s\t%ss\n' "$lu" "$*" "$r" "$(wc -l < "$c/ref/ref.s" | tr -d ' ')" "$((t1 - t0))"
}

# ライブラリの全単位を cmp-cc1 する (docs/stage017-gcc.md 8.15)。
#
#   gcc17.sh cmp-all gcc libiberty -- -O2
#
# 結果は $work/cmp/all<選択肢>.tsv に 1 単位 1 行で足していく。gcc/ の全単位は
# QEMU の上で十数時間かかるので，**表に既にある単位は飛ばす** —— 止まっても
# 同じ命令で続きから再開できる。最初からやり直すときは表を消す。
# cmp-cc1 は RAM ファイルを共有するので並列にはしない
cmp_all() {
    libs=""
    while [ $# -gt 0 ] && [ "$1" != "--" ]; do libs="$libs $1"; shift; done
    [ "${1:-}" = "--" ] && shift
    [ -n "$libs" ] || die "cmp-all <lib...> -- [opt...]"
    slug=$(printf '%s' "$*" | tr -c 'A-Za-z0-9' '_')
    t="$work/cmp/all$slug.tsv"
    mkdir -p "$work/cmp"
    touch "$t"
    total=0
    for lib in $libs; do
        for u in $(unit_list "$lib"); do
            total=$((total + 1))
            if awk -F '\t' -v u="$lib/$u" '$1 == u { f = 1 } END { exit !f }' "$t"; then
                continue
            fi
            cmp_cc1 "$lib/$u" "$@" < /dev/null >> "$t"
            printf '%s/%s 件目: %s\n' "$(wc -l < "$t" | tr -d ' ')" "$total" "$(tail -n 1 "$t")" >&2
        done
    done
    echo "cmp-all: $(wc -l < "$t" | tr -d ' ') 単位 ($t)"
    cut -f 3 "$t" | sed 's/ (.*//' | sort | uniq -c
}

cmd=${1:-}
case "$cmd" in
measure) measure ;;
pack) pack ;;
configure) configure ;;
configure-gcc) configure_gcc ;;
headers) headers "${2:-}" ;;
closure) [ -n "${2:-}" ] || die "closure <lib>/<unit>"; closure_all "$2"; cat "$work/out/${2%%/*}.${2#*/}.missing" >&2 ;;
unit) [ -n "${2:-}" ] || die "unit <lib>/<unit>"; unit "$2" ;;
unit-row)
    # units の並列実行から呼ばれる。1 単位の結果を .row へ書く (表は units が並べる)
    [ -n "${2:-}" ] || die "unit-row <lib>/<unit>"
    mkdir -p "$(dirname "$work/out/${2%%/*}.${2#*/}")"
    unit "$2" > "$work/out/${2%%/*}.${2#*/}.row"
    ;;
units) units "${2:-}" ;;
objects) objects "${2:-}" ;;
link) link_cc1 ;;
host-cc1) host_cc1 ;;
cmp-all) shift; cmp_all "$@" ;;
cmp-cc1) [ -n "${2:-}" ] || die "cmp-cc1 <lib>/<unit> [opt...]"; shift; cmp_cc1 "$@" ;;
run-cc1) [ -n "${2:-}" ] || die "run-cc1 <file> [opt...]"; shift; run_cc1 "$@" ;;
list) [ -n "${2:-}" ] || die "list <lib>"; unit_list "$2" ;;
func-cache)
    # 別の libc で同じ答を作る (tools/gen20.sh)。$2 は関数の一覧 libc.funcs を
    # 置いた作業の置き場，$3 は configure スクリプト
    [ $# -eq 3 ] && [ -s "$2/libc.funcs" ] || die "func-cache <libc.funcs の置き場> <configure>"
    work=$2
    func_cache "$3"
    ;;
object1) [ -n "${2:-}" ] || die "object1 <lib>/<unit>"; object1 "$2" ;;
where) [ -n "${2:-}" ] || die "where <lib>/<unit>"; where "$2" ;;
*)
    echo "usage: gcc17.sh {measure | pack | configure | configure-gcc | headers [lib] | closure <lib>/<unit> | unit <lib>/<unit> | units [lib] | where <lib>/<unit> | objects [lib] | link | run-cc1 <file> [opt...] | host-cc1 | cmp-cc1 <lib>/<unit> [opt...] | cmp-all <lib...> -- [opt...]}" >&2
    exit 2
    ;;
esac
