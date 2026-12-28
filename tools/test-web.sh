#!/bin/bash
# Web 層のエミュレータの検査 (web/test-emu.mjs) を走らせる。入力が前回と一致し，前回
# 通っていれば省略する (docs/dev-notes.md 1.5)。STONE_FORCE_TEST=1 で無視する。
#
# 入力は web/ の全ファイル，node の版と，検査が読む最も後ろの Stage までのソース・検査・
# 生成物である。最後のものは，その Stage の検査の鍵 (tools/test-keys.sh) がそのまま表す。
# どの Stage まで読むかは，検査に書かれた番号から取る
set -eu

cd "$(dirname -- "$0")/.."
. tools/test-keys.sh
set -eu

last=$(grep -oE 'stage0[0-9]+' web/test-emu.mjs | LC_ALL=C sort | tail -n 1)
[ -n "$last" ] || { echo "error: web/test-emu.mjs に Stage の番号が無い" >&2; exit 1; }
key=$({ find web -type f | LC_ALL=C sort | tr '\n' '\0' | xargs -0 sha256sum
        sha256sum tools/test-web.sh
        node --version
        teststamp_key "$last"; } | sha256sum | cut -d' ' -f1)
if [ -z "${STONE_FORCE_TEST:-}" ] && [ "$(cat tmp/test/web.stamp 2> /dev/null)" = "$key" ]; then
    echo "cached web/test-emu.mjs (前回と同じ入力で通っている。STONE_FORCE_TEST=1 で無視)"
    exit 0
fi
node web/test-emu.mjs
mkdir -p tmp/test
echo "$key" > tmp/test/web.stamp
