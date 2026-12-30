#!/bin/sh
# verify 層: nas2 が遠い条件分岐を直した結果を逆アセンブルし，分岐と跳躍の命令と
# 行き先を出す (docs/stage020-cxx.md 5 章)。読取り専用の検証であり，ビルド成果物
# には影響しない (docs/plan.md 2.2)。
#
# 使用法: nas2far.sh <repo 相対パスの .o>
set -eu

repo_root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
sh "$repo_root/tools/env.sh" run riscv64-unknown-elf-objdump -d \
    -M no-aliases,numeric -j .text "$1" \
    | awk -F '\t' '/^ *[0-9a-f]+:\t/ && $3 ~ /^(b|jal$)/ {
          sub(/^ */, "", $1); sub(/ *<.*/, "", $4); print $1, $3, $4 }'
