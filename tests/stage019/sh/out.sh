# sh6 の出力のつなぎ替えと引継ぎ (docs/stage019-linux.md 11.5)。
# $1 に試すシェルの経路を受ける。結果のファイルは作業の置き場に作って消す
SH=$1
export SH
rm -f o1 o2 o3 o4 o5 o6 o7 o8 o9 o10 o11 o12 o13 o14 o15 o16
echo "-- 1 継いだ標準出力に子と孫が続けて書く"
$SH -c 'echo a; $SH -c "echo b"; echo c' > o1
cat o1
echo "-- 2 { } > の中で組込み・外部・組込み"
{ echo a; $SH -c 'echo b'; echo c; } > o2
cat o2
echo "-- 3 { } > の中で外部が先"
{ $SH -c 'echo a'; echo b; $SH -c 'echo c'; } > o3
cat o3
echo "-- 4 >> で外部が足す"
echo x > o4
$SH -c 'echo y' >> o4
echo z >> o4
cat o4
echo "-- 5 > file 2>&1"
$SH -c 'echo out; echo err >&2; echo out2' > o5 2>&1
cat o5
echo "-- 6 組込みの >&2"
{ echo e1 >&2; echo o1; } 2> o6 > o7
echo "err:"; cat o6
echo "out:"; cat o7
echo "-- 7 継いだ標準エラーに子と孫が続けて書く"
$SH -c 'echo x >&2; $SH -c "echo y >&2"; echo z >&2' 2> o8
cat o8
echo "-- 8 コマンド置換の中の子"
v=$($SH -c 'echo in'; echo after)
echo "v=[$v]"
echo "-- 9 レシピの形 (timeconst.h)"
$SH -c 'set -e; { echo "#define A 1"; $SH -c "echo \"#define B 2\""; echo "#define C 3"; } > o9'
cat o9
echo "-- 10 2>&1 を継ぐ"
{ $SH -c 'echo p; echo q >&2; echo r'; } > o10 2>&1
cat o10
echo "-- 11 2>/dev/null"
$SH -c 'echo shown; echo hidden >&2' 2>/dev/null > o11
cat o11
echo "-- 12 : > で空のファイルを作る"
echo old > o12
: > o12
: > o13
echo "o12=[$(cat o12)]"
cat o13 && echo "o13 ある"
echo "-- 13 2>>"
echo e0 > o14
$SH -c 'echo e1 >&2' 2>> o14
{ echo e2 >&2; } 2>> o14
cat o14
echo "-- 14 関数と if に付けたつなぎ替え"
f() { echo "f out"; echo "f err" >&2; }
f > o15 2>&1
if true; then echo "if out"; $SH -c 'echo "if err" >&2'; fi >> o15 2>&1
cat o15
echo "-- 15 外部コマンドの >&2 と，継いだ標準エラーへの 2>&1"
{ $SH -c 'echo to-err' >&2; echo to-out; } > o16 2> o5
echo "out:"; cat o16
echo "err:"; cat o5
echo "-- 16 2>&1 >file は標準エラーを元の標準出力に残す"
{ $SH -c 'echo p1; echo p2 >&2' 2>&1 > o16; } > o4
echo "file:"; cat o16
echo "stdout:"; cat o4
rm -f o1 o2 o3 o4 o5 o6 o7 o8 o9 o10 o11 o12 o13 o14 o15 o16
echo "-- end"
