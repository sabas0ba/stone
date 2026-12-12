# sh6 の環境と export (docs/stage019-linux.md 11.3)。$1 に試すシェルの経路を受ける
SH=$1
export SH
export A=1
$SH -c 'echo "A=[$A]"'
B=2 $SH -c 'echo "B=[$B]"'
echo "B after=[$B]"
C=3
$SH -c 'echo "C before export=[$C]"'
export C
$SH -c 'echo "C=[$C]"'
unset A
$SH -c 'echo "A after unset=[$A]"'
export D
$SH -c 'echo "D=[${D:-none}]"'
D=4
$SH -c 'echo "D=[$D]"'
E=5 F=6 $SH -c 'echo "E=[$E] F=[$F]"'
echo "E after=[$E] F after=[$F]"
G=g1
G=g2 true
echo "G=$G"
H=h1
H=h2 :
echo "H=$H"
X=x1
X=x2 echo "X in arg=$X"
f() { echo "in f K=$K"; K=changed; }
K=k0
K=k1 f
echo "K=$K"
export N=deep
$SH -c '"$SH" -c "echo N=\$N"'
O=temp $SH -c '"$SH" -c "echo O=\$O"'
export M="a b  'c'"
$SH -c 'echo "M=[$M]"'
saved=$(export -p | grep "^export M=")
unset M
echo "M unset=[$M]"
eval "$saved"
$SH -c 'echo "M again=[$M]"'
