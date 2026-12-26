#!/bin/sh
# GCC 7.5.0 を Stage 17 の案 A (C++ の部分集合) の測定対象として扱う
# (docs/stage017-gcc7.md)。
# SPDX-License-Identifier: Apache-2.0
#
#   gcc7.sh build      host の g++ で GMP・MPFR・MPC と all-gcc を組み，命令行を記録する
#   gcc7.sh units      記録とリンクの map から，実行形式ごとの翻訳単位の表を作る
#   gcc7.sh features   C++ の単位を clang で読み，使う C++ の形を数える
#   gcc7.sh symbols    実行形式ごとに，外から解決する記号 (C++ の実行時と libc) を数える
#   gcc7.sh std        GCC のソースが名指しする std:: の名前と，読む C++ の header を数える
#   gcc7.sh report     表をまとめて tmp/g7/report に置く
#
# ソースは tools/fetch.sh gcc7 / gmp / mpfr / mpc で docs/external に取る。
# 作業の置き場は tmp/g7。組むのも読むのも host の処理系であり，stone の
# 処理系は使わない (要るものを数えるための静的な測定である)。
#
# STONE_GCC7_JOBS で並列の数を与える (既定は nproc)。
set -eu

repo_root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
ext="$repo_root/docs/external"
src="$ext/gcc7"
work="$repo_root/tmp/g7"
obj="$work/obj"
pre="$work/pre"
jobs=${STONE_GCC7_JOBS:-$(nproc)}

# 対象と構成。stone の処理系と同じ RV32 を対象にする。C++ の前処理系も
# 組んで (c,c++)，C だけの構成で要るもの (cc1) と分けて数える
TARGET=riscv32-unknown-elf
# GCC 7 自身が 1 段目に使う C++ の版 (最上位の configure.ac)
STD=-std=gnu++98

# 数える実行形式。gen* は build/ の下から自動で拾う
PROGRAMS='cc1 cc1plus lto1 xgcc xg++ cpp Tcollect2 Tlto-wrapper gcov gcov-dump gcov-tool gcc-ar gcc-nm gcc-ranlib'

die() {
    echo "gcc7.sh: $*" >&2
    exit 1
}

build() {
    for d in gcc7 gmp mpfr mpc; do
        [ -d "$ext/$d" ] || die "$d が無い: $ext/$d (sh tools/fetch.sh $d)"
    done
    rm -rf "$work"
    mkdir -p "$work/bin" "$work/log" "$obj" "$work/gmp" "$work/mpfr" "$work/mpc"
    # 命令行 (種類・作業 directory・引用符つきの引数) を記録してから本物を呼ぶ。
    # make は並列に走るので，記録は呼出しごとに別のファイルへ書く
    for c in cc:gcc "cxx:g++ $STD"; do
        cat > "$work/bin/${c%%:*}" <<WRAP
#!/usr/bin/env bash
printf '%s\t%s\t%s\n' '${c%%:*}' "\$PWD" "\${*@Q}" > "$work/log/\$\$.\$RANDOM"
exec ${c#*:} "\$@"
WRAP
        chmod +x "$work/bin/${c%%:*}"
    done
    lib() {
        _n=$1; shift
        (cd "$work/$_n" && sh "$ext/$_n/configure" --disable-shared --prefix="$pre" "$@" \
            > configure.log 2>&1 && make -j"$jobs" > make.log 2>&1 \
            && make install > install.log 2>&1) || die "$_n が組めない ($work/$_n)"
        echo "built $_n" >&2
    }
    lib gmp
    lib mpfr --with-gmp="$pre"
    lib mpc --with-gmp="$pre" --with-mpfr="$pre"
    # -O0: 使う inline 関数と具体化を .o に残し，記号を数えられるようにする
    (cd "$obj" && sh "$src/configure" --target="$TARGET" --with-arch=rv32imac \
        --with-abi=ilp32 --enable-languages=c,c++ --disable-bootstrap \
        --disable-multilib --disable-nls --disable-shared --disable-plugin \
        --without-isl --with-gmp="$pre" --with-mpfr="$pre" --with-mpc="$pre" \
        CC="$work/bin/cc" CXX="$work/bin/cxx" CFLAGS='-O0 -g0 -w' \
        CXXFLAGS='-O0 -g0 -w' > configure.log 2>&1) \
        || die "configure が落ちた ($obj/configure.log)"
    (cd "$obj" && make -j"$jobs" MAKEINFO=true all-gcc > make.log 2>&1) \
        || die "all-gcc が組めない ($obj/make.log)"
    find "$work/log" -type f -exec cat {} + | grep -v conftest | sort > "$work/cmds.txt"
    echo "built all-gcc ($(wc -l < "$work/cmds.txt") 個の命令)" >&2
}

# 命令行のうち翻訳 (-c) を「種類 obj source 行番号」で出す。obj は $obj からの相対
compiles() {
    awk -F'\t' -v root="$obj/" -v src="$src/" '
        {
            n = split($3, a, " "); o = ""; s = ""; c = 0
            for (i = 1; i <= n; i++) {
                gsub(/\047/, "", a[i])
                if (a[i] == "-c") c = 1
                if (a[i] == "-o") o = a[++i]
                else if (a[i] ~ /\.(c|cc)$/ && a[i - 1] !~ /^-(MT|MF|include)$/) s = a[i]
            }
            gsub(/\047/, "", o)
            if (!c || s == "") next
            if (o == "") { o = s; sub(/.*\//, "", o); sub(/\.cc?$/, ".o", o) }
            d = $2 "/"; sub(root, "", d); if (index(s, src) == 1) s = substr(s, length(src) + 1)
            print $1, d o, s, NR
        }' "$work/cmds.txt" | sort -u
}

units() {
    [ -s "$work/cmds.txt" ] || die "記録が無い (gcc7.sh build)"
    mkdir -p "$work/map"
    compiles > "$work/compiles.txt"
    # リンクし直して map を取り，書庫から引き込まれた部品を知る
    gens=$(cd "$obj/gcc/build" && find . -name 'gen*' -type f -perm -u+x ! -name '*.o' | sed 's|^\./|build/|' | sort)
    : > "$work/members.txt"
    for p in $PROGRAMS $gens; do
        line=$(awk -F'\t' -v root="$obj/gcc" -v p="'$p'" '
            $2 == root { n = split($3, a, " "); for (i = 1; i < n; i++) if (a[i] == "\047-o\047" && a[i + 1] == p) { print $3; exit } }' "$work/cmds.txt")
        [ -n "$line" ] || die "$p のリンクの命令が記録に無い"
        m="$work/map/$(echo "$p" | tr / _)"
        (cd "$obj/gcc" && eval "set -- $line" && g++ $STD "$@" -o "$m.out" -Wl,-Map="$m.map") \
            || die "$p のリンクをやり直せない"
        rm -f "$m.out"
        # LOAD 行には命令行の .o と引き込まれた部品がすべて並ぶ
        awk -v p="$p" '
            /^Linker script and memory map/ { on = 1 }
            /^Archive member included/ { ar = 1; next }
            # thin archive (libbackend.a) の部品は「書庫(部品)」ではなく部品の経路で載る
            ar && !on && $1 ~ /^[^\/].*(\.a\(.*\.o\)|\.o)$/ { print p, $1 }
            on && /^LOAD / && $2 ~ /\.o$/ && $2 !~ /^\// { print p, $2 }' "$m.map"
    done | sort -u > "$work/members.txt"
    # 部品の名前を obj の経路に直し，C++ の単位だけを選ぶ
    awk '
        FNR == NR { kind[$2] = $1; srcof[$2] = $3; next }
        {
            f = $2
            sub(/^\.\/\.\.\//, "../", f)
            if (f ~ /\(/) {
                a = f; sub(/\(.*/, "", a); m = f; sub(/.*\(/, "", m); sub(/\)$/, "", m)
                if (a ~ /^lib(backend|common|common-target)\.a$/) {
                    # 書庫は経路を落とした名前を持つ。common/ の下の単位だけがここに当たる
                    o = "gcc/" m; if (!(o in kind)) o = "gcc/common/" m
                }
                else { sub(/^\.\.\//, "", a); sub(/\.libs\//, "", a); sub(/[^\/]*$/, "", a); o = a m }
            } else o = "gcc/" f
            if (!(o in kind)) { print "unknown", $1, o > "/dev/stderr"; bad = 1; next }
            print $1, kind[o], o, srcof[o]
        }
        END { exit bad }' "$work/compiles.txt" "$work/members.txt" > "$work/units.txt" \
        || die "出どころの判らない部品がある"
    # 訳されるが，どの実行形式にも引き込まれない単位 (書庫の中で使われないもの)。
    # make はこれも訳すので，数える対象に入れる
    awk 'FNR == NR { seen[$3] = 1; next } !($2 in seen) { print "unlinked", $1, $2, $3 }' \
        "$work/units.txt" "$work/compiles.txt" > "$work/unlinked.txt"
    cat "$work/unlinked.txt" >> "$work/units.txt"
    echo "programs: $(grep -v "^unlinked" "$work/units.txt" | cut -d' ' -f1 | sort -u | wc -l), units: $(cut -d' ' -f2,3 "$work/units.txt" | sort -u | awk '{ n[$1]++ } END { print n["cxx"] " C++, " n["cc"] " C" }')"
}

# C++ の 1 単位を clang に読ませ，形の表を $work/feat に置く。引数は obj の経路
feature1() {
    o=$1
    f="$work/feat/$(echo "$o" | tr / _)"
    nr=$(awk -v o="$o" '$1 == "cxx" && $2 == o { print $4; exit }' "$work/compiles.txt")
    [ -n "$nr" ] || die "$o の命令が記録に無い"
    sed -n "${nr}p" "$work/cmds.txt" > "$f.cmd"
    dir=$(cut -f2 "$f.cmd"); args=$(cut -f3 "$f.cmd")
    eval "set -- $args"
    keep=
    s=
    prev=
    for x in "$@"; do
        case "$prev" in -MT|-MF|-MQ|-o) prev=; continue ;; esac
        case "$x" in
        -D*|-I*) keep="$keep '$x'" ;;
        *.c|*.cc) s=$x ;;
        esac
        prev=$x
    done
    eval "set -- $keep"
    cd "$dir"
    clang++ $STD -x c++ -fno-exceptions -fno-rtti -w "$@" -E "$s" 2> /dev/null | wc -c > "$f.size"
    { clang++ $STD -x c++ -fno-exceptions -fno-rtti -w -fsyntax-only -fno-color-diagnostics \
        -Xclang -ast-dump "$@" "$s" 2> "$f.err" || echo "clang が拒んだ: $o" >> "$work/feat.fail"; } \
        | LC_ALL=C awk -v src="$src" -v inc="$pre/include" -f "$repo_root/tools/gcc7-ast.awk" > "$f.f"
}

features() {
    [ -s "$work/units.txt" ] || die "単位の表が無い (gcc7.sh units)"
    rm -rf "$work/feat" "$work/feat.fail"
    mkdir -p "$work/feat"
    awk '$2 == "cxx" { print $3 }' "$work/units.txt" | sort -u \
        | xargs -P "$jobs" -n 1 sh "$repo_root/tools/gcc7.sh" feature1
    if [ -s "$work/feat.fail" ]; then cat "$work/feat.fail" >&2; die "読めない単位がある"; fi
    echo "read $(find "$work/feat" -name '*.f' | wc -l) units"
}

# 実行形式を組に分ける。cc1 は C だけの構成で要る本体，gen は生成器，
# tools は駆動ほか，cxx は C++ と LTO の前処理系。どこにも引き込まれない単位は，
# build/ の下なら gen，ほか (libbackend.a の中) なら cc1 に入れる
group() {
    awk '{ g = ($1 ~ /^build\// || ($1 == "unlinked" && $3 ~ /(^|\/)build[-\/]/)) ? "gen" : ($1 == "unlinked") ? "cc1" : ($1 == "cc1") ? "cc1" : ($1 ~ /^(cc1plus|lto1)$/) ? "cxx" : "tools"; print g, $2, $3 }' \
        "$work/units.txt" | sort -u
}

symbols() {
    [ -s "$work/members.txt" ] || die "部品の表が無い (gcc7.sh units)"
    mkdir -p "$work/sym"
    (cd "$obj/gcc" && for a in $(awk '{ sub(/\(.*/, "", $2); print $2 }' "$work/members.txt" | sort -u) \
            "$pre"/lib/*.a ../zlib/libz.a; do
        # 書庫の部品は「書庫(部品)」の名前に揃える
        nm "$a" 2> /dev/null | awk -v a="$a" '
            /^[^ ]*:$/ { m = $1; sub(/:$/, "", m); sub(/.*\//, "", m); next }
            NF { print (a ~ /\.a$/ ? a "(" m ")" : a), (NF == 2 ? "- " $1 " " $2 : "+ " $2 " " $3) }'
    done) > "$work/sym/all.txt"
    awk '
        FILENAME ~ /members/ { use[$2] = use[$2] " " $1; progs[$1] = 1; next }
        $2 == "+" { def[$4] = 1; next }
        { und[$1 SUBSEP $4] = 1 }
        END {
            for (k in und) { split(k, a, SUBSEP); if (a[2] in def) continue
                n = split(use[a[1]], p, " "); for (i = 1; i <= n; i++) print p[i], a[2] }
        }' "$work/members.txt" "$work/sym/all.txt" | sort -u > "$work/sym/undef.txt"
    # libstdc++ の header から .o に具体化されたもの (弱い記号)
    awk 'FNR == NR { m[$2] = 1; next } ($1 in m) && $3 ~ /^[WVu]$/ && $4 ~ /^_Z/ { print $1, $4 }' \
        "$work/members.txt" "$work/sym/all.txt" | sort -u > "$work/sym/weak.txt"
    # 重ねずに置いた時の弱い関数の大きさ (COMDAT を持たないリンカの出力の増え方)
    (cd "$obj/gcc" && for p in cc1 cc1plus; do
        awk -v p="$p" '$1 == p { f = $2; sub(/\(.*/, "", f); print f }' "$work/members.txt" | sort -u \
            | xargs nm -S 2> /dev/null | awk -v p="$p" '
                NF == 4 && $3 == "T" { t += strtonum_($2) }
                NF == 4 && $3 == "W" { z = strtonum_($2); all += z; n++; if (!($4 in s)) { s[$4] = 1; u += z; m++ } }
                function strtonum_(h,   i, v) { v = 0; for (i = 1; i <= length(h); i++) v = v * 16 + index("0123456789abcdef", substr(h, i, 1)) - 1; return v }
                END { printf "%s\t%d\t%d\t%d\t%d\t%d\n", p, t, n, all, m, u }'
    done) > "$work/sym/vague.txt"
    echo "undefined: $(cut -d' ' -f2 "$work/sym/undef.txt" | sort -u | wc -l), weak: $(cut -d' ' -f2 "$work/sym/weak.txt" | sort -u | wc -l)"
}

# 注釈と文字列を除いたソースから，std:: の名前と，AST に印が出ない explicit を拾う
stdnames() {
    [ -d "$work/feat" ] || die "形の表が無い (gcc7.sh features)"
    : > "$work/std.txt"
    group | awk '$2 == "cxx" { print $1, $3 }' | while read -r g o; do
        f="$work/feat/$(echo "$o" | tr / _).f"
        awk -v g="$g" '$1 == "@file" { print g, $2 }' "$f"
    done | sort -u > "$work/files.txt"
    cut -d' ' -f2 "$work/files.txt" | sort -u | while read -r f; do
        p="$src/$f"; [ -f "$p" ] || p="$obj/gcc/$f"; [ -f "$p" ] || continue
        awk -v f="$f" '
            { s = $0
              while (1) {
                if (inc) { i = index(s, "*/"); if (!i) next; s = substr(s, i + 2); inc = 0 }
                gsub(/"([^"\\]|\\.)*"/, "\"\"", s)
                i = index(s, "/*"); j = index(s, "//")
                if (j && (!i || j < i)) s = substr(s, 1, j - 1)
                else if (i) { t = substr(s, i + 2); e = index(t, "*/")
                    if (e) { s = substr(s, 1, i - 1) " " substr(t, e + 2); continue }
                    s = substr(s, 1, i - 1); inc = 1; hold = 1 }
                break }
              if (s ~ /(^|[^A-Za-z0-9_])explicit +[A-Za-z_]+ *\(/) print "explicit", f
              if (s ~ /using +namespace +std/) print "using-namespace-std", f
              while (match(s, /(^|[^A-Za-z0-9_])std::[A-Za-z_0-9]+/)) { n = substr(s, RSTART, RLENGTH); sub(/^[^s]/, "", n); print n, f; s = substr(s, RSTART + RLENGTH) }
              if (hold) { hold = 0; inc = 1 }
            }' "$p"
    done | sort -u > "$work/std.txt"
    cut -d' ' -f1 "$work/std.txt" | sort | uniq -c
}

report() {
    r="$work/report"
    mkdir -p "$r"
    head_() {
        echo "# source=gcc-7.5.0 target=$TARGET languages=c,c++ (tools/gcc7.sh)"
        echo "# host=$(g++ --version | head -n 1)"
        echo "# reader=$(clang++ --version | head -n 1) $STD"
    }
    # 1. 単位の数
    { head_
      echo "# program	C++ units	C units"
      awk '{ p = ($1 ~ /^build\//) ? "build/gen*" : $1; k = p SUBSEP $3; if (!(k in s)) { s[k] = 1; n[p, $2]++; q[p] = 1 } if (!($3 in t)) { t[$3] = 1; n["all", $2]++ } }
           END { q["all"] = 1; for (p in q) printf "%s\t%d\t%d\n", p, n[p, "cxx"], n[p, "cc"] }' "$work/units.txt" | LC_ALL=C sort
    } > "$r/gcc7-programs.txt"
    # 2. 形の表。違う場所の数と，組ごとの単位の数
    group | awk '$2 == "cxx" { print $1, $3 }' > "$work/groups.txt"
    { head_
      echo "# places = 違う場所の数 (file:line:col)。cc1 / gen / tools / cxx = その形を読む単位の数"
      echo "# feature	places	cc1	gen	tools	cxx"
      while read -r g o; do
          sed "s|^|$g	|" "$work/feat/$(echo "$o" | tr / _).f"
          echo "$g	@end"
      done < "$work/groups.txt" | awk -F'\t' '
          $2 == "@end" { for (k in u) n[k, $1]++; split("", u); tot[$1]++; next }
          $2 ~ /^@/ { next }
          { u[$2] = 1; f[$2] = 1; if (!(($2, $3) in p)) { p[$2, $3] = 1; c[$2]++ } }
          END { for (k in f) printf "%s\t%d\t%d\t%d\t%d\t%d\n", k, c[k], n[k, "cc1"], n[k, "gen"], n[k, "tools"], n[k, "cxx"]
                printf "(units)\t-\t%d\t%d\t%d\t%d\n", tot["cc1"], tot["gen"], tot["tools"], tot["cxx"] }' | LC_ALL=C sort
    } > "$r/gcc7-features.txt"
    # AST の節の種類と，それを読む単位の数
    { head_
      echo "# node kind	units"
      cat "$work"/feat/*.f | awk -F'\t' '$1 == "@kind" { n[$2]++ } END { for (k in n) print k "\t" n[k] }' | LC_ALL=C sort
    } > "$r/gcc7-nodes.txt"
    # 3. C++ の実行時の記号。どの組が要るか
    { head_
      echo "# symbol	demangled	programs (gen* は 1 つに数える)"
      awk '{ p = ($1 ~ /^build\//) ? "gen" : $1; print $2, p }' "$work/sym/undef.txt" | sort -u \
        | awk '$1 ~ /^(_Z|__cxa|__gxx|_Unwind)/ { s[$1] = s[$1] " " $2 } END { for (k in s) print k, s[k] }' \
        | LC_ALL=C sort | while read -r s ps; do printf '%s\t%s\t%s\n' "$s" "$(echo "$s" | c++filt)" "$ps"; done
    } > "$r/gcc7-cxxrt.txt"
    # 4. それ以外の外部の記号 (libc / libm / libgcc)
    { head_
      echo "# symbol	programs"
      awk '{ p = ($1 ~ /^build\//) ? "gen" : $1; print $2, p }' "$work/sym/undef.txt" | sort -u \
        | awk '$1 !~ /^(_Z|__cxa|__gxx|_Unwind)/ { s[$1] = s[$1] " " $2 } END { for (k in s) print k "\t" substr(s[k], 2) }' | LC_ALL=C sort
    } > "$r/gcc7-libc.txt"
    # 5. std:: の名前
    { head_
      echo "# name	files"
      awk '{ s[$1] = s[$1] " " $2 } END { for (k in s) print k "\t" substr(s[k], 2) }' "$work/std.txt" | LC_ALL=C sort
    } > "$r/gcc7-std.txt"
    # 6. 弱い関数の重なり
    { head_
      echo "# program	strong text	weak functions	weak bytes	distinct	distinct bytes  (host の x86-64，-O0)"
      cat "$work/sym/vague.txt"
    } > "$r/gcc7-vague.txt"
    # 7. 容量
    { head_
      echo "# unit	preprocessed bytes	class instantiations	function instantiations"
      awk '$2 == "cxx" { print $3 }' "$work/units.txt" | sort -u | while read -r o; do
          f="$work/feat/$(echo "$o" | tr / _)"
          printf '%s\t%s\t%s\n' "$o" "$(tr -d ' ' < "$f.size")" \
              "$(awk -F'\t' '/^@(class|func)-inst/ { v[$1] = $2 } END { print v["@class-inst"] "\t" v["@func-inst"] }' "$f.f")"
      done | LC_ALL=C sort
    } > "$r/gcc7-capacity.txt"
    wc -l "$r"/*.txt
}

case "${1:-}" in
build) build ;;
units) units ;;
features) features ;;
feature1) feature1 "$2" ;;
symbols) symbols ;;
std) stdnames ;;
report) report ;;
*) echo "usage: gcc7.sh {build|units|features|symbols|std|report}" >&2; exit 2 ;;
esac
