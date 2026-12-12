# sh6 の -c (docs/stage019-linux.md 11.3)。$1 に試すシェルの経路を受ける
SH=$1
$SH -c 'echo one; echo two'
$SH -c 'echo "0=$0 1=$1 2=$2 #=$#"' nm a b
$SH -c 'echo "#=$# all=$@"' nm x y z
$SH -c 'echo "1=$1"' nm 'a  b'
$SH -c "echo 'quoted ; semi'"
$SH -c 'exit 3'
echo "exit=$?"
$SH -c 'false'
echo "false=$?"
$SH -c 'for i in 1 2 3; do echo "i=$i"; done'
$SH -c 'f() { echo "f:$1"; }; f arg'
$SH -c 'if [ "$1" = yes ]; then echo then; else echo else; fi' nm yes
$SH -e -c 'echo flag-e-skipped'
$SH -c "$SH -c 'echo nested'"
