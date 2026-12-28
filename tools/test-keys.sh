#!/bin/bash
# 検査のスタンプの鍵 (docs/dev-notes.md 1.5)。tools/test.sh が読み込んで使う。
#
#   test-keys.sh             Stage ごとに「名前 鍵 使う道具...」を出す。ビルドも検査も
#                            走らせないので，2 つの版の鍵を比べて，どの Stage の検査が
#                            走ることになるかを先に調べられる
set -u

# "stage016" -> 16，"stage015a" -> 15。10# を付けるのは 008 / 009 を 8 進数と
# 読ませないためである。結果は num に置く (多く呼ぶので，子のシェルを作らない)
stage_num() {
    _n=${1##*/}
    _n=${_n#stage}
    num=$((10#${_n%%[!0-9]*}))
}

# Stage $1 が使う道具を並べる。検査を走らせる仕組みと，$1 以下の段のビルド手順から
# 始めて，**名前が書かれている道具をたどる**。注釈に書かれているだけでも入るので，多めに
# なることはあっても落とすことは無い。名前は拡張子を除いた形で探す
# (tools/diff17.sh の "tools/$ospack.sh" のように組み立てる所があるため)
stage_tools() {
    stage_num "$1"
    _num=$num
    _set=(tools/test.sh tools/test-keys.sh tools/env.sh tools/run-qemu.sh tools/build.sh)
    _rest=()
    for _t in tools/* tools/build/*; do
        [ -f "$_t" ] || continue
        case "$_t" in
        *.license | tools/test.sh | tools/test-keys.sh | tools/env.sh | tools/run-qemu.sh | tools/build.sh) ;;
        tools/build/stage[0-9]*)
            stage_num "$_t"
            [ "$num" -le "$_num" ] && _set+=("$_t") ;;
        *) _rest+=("$_t") ;;
        esac
    done
    _new=("${_set[@]}" tests/lib.sh)
    while IFS= read -r _t; do _new+=("$_t"); done < <(find "tests/$1" -name '*.sh' -type f)
    while [ "${#_new[@]}" -gt 0 ] && [ "${#_rest[@]}" -gt 0 ]; do
        # _new に語として現れる名前を 1 度に拾う
        _names=()
        for _t in "${_rest[@]}"; do
            _b=${_t##*/}
            _names+=("${_b%.*}")
        done
        _hit=" $(sed '/^[[:space:]]*#/d' "${_new[@]}" | LC_ALL=C grep -oE '[A-Za-z0-9_-]+' \
            | LC_ALL=C grep -xF -f <(printf '%s\n' "${_names[@]}") | LC_ALL=C sort -u | tr '\n' ' ')"
        _new=()
        _keep=()
        for _t in "${_rest[@]}"; do
            _b=${_t##*/}
            case "$_hit" in
            *" ${_b%.*} "*) _new+=("$_t") ;;
            *) _keep+=("$_t") ;;
            esac
        done
        _set+=("${_new[@]}")
        _rest=("${_keep[@]}")
    done
    printf '%s\n' "${_set[@]}" | LC_ALL=C sort
}

teststamp_key() {
    stage_num "$1"
    _max=$num
    _dirs=(env "tests/$1")
    _stamps=()
    for _d in stage[0-9]* tests/stage[0-9]*; do
        [ -d "$_d" ] || continue
        stage_num "$_d"
        [ "$num" -le "$_max" ] && _dirs+=("$_d")
    done
    for _d in tmp/build/stage[0-9]*.stamp; do
        [ -f "$_d" ] || continue
        stage_num "$_d"
        [ "$num" -le "$_max" ] && _stamps+=("$_d")
    done
    # **検査を走らせる仕組みそのものもキーに入れる** (stage_tools が必ず含める)。
    # 入れていなかったせいで，tools/run-qemu.sh に上限を足した回の CI が
    # 全 Stage を「cached」で省略し，1 秒で result: all passed と出した。
    # 走らせ方を変えたのに，実行されずに成功になる。仕組みが壊れていても
    # 同じことが起きるので，これはエラーなしに通る形である
    { { find "${_dirs[@]}" -type f; echo tests/lib.sh; stage_tools "$1"; } \
        | LC_ALL=C sort -u | tr '\n' '\0' | xargs -0 sha256sum
      [ "${#_stamps[@]}" -eq 0 ] || cat "${_stamps[@]}"
    } | sha256sum | cut -d' ' -f1
}

if [ "${BASH_SOURCE[0]}" = "$0" ]; then
    cd "$(dirname -- "$0")/.." || exit 1
    for t in tests/stage*/test.sh; do
        s=$(basename "$(dirname "$t")")
        echo "$s $(teststamp_key "$s") $(stage_tools "$s" | tr '\n' ' ')"
    done
fi
