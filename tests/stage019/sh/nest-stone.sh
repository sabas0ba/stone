# kernel32 の spawn の入れ子 (docs/stage019-linux.md 12.12)。sh6 が自分を
# 入れ子に起動し，一番下で印を出し，戻る途中で各段の終了状態を出す。
# 引数が 1 つ ($1 は試すシェルの経路) なら，go.sh (深さ 1) から 30 段 (一番
# 下が深さ 32。kernel32 の上限) と 31 段 (一番下の起動が上限を超えて 127)
# を試す
if [ $# -eq 1 ]; then
    echo "-- 30"
    "$1" /t/nest-stone.sh "$1" 30
    echo "-- 31"
    "$1" /t/nest-stone.sh "$1" 31 2>&1
    exit 0
fi
n=$2
if [ "$n" -gt 0 ]; then
    "$1" /t/nest-stone.sh "$1" "$(expr "$n" - 1)"
    echo "back $n $?"
else
    echo bottom
fi
