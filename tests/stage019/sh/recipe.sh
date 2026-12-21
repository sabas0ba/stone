# sh6 のレシピの構文 (docs/stage019-linux.md 11.7)。$1 に試すシェルの経路を受ける
SH=$1
# 節の見出しは "-- " で始める (tools/sh6.sh は stone の出力を "== " の行で切り分ける)
export SH

echo "-- pid"
a=$$
b=$$
[ "$a" = "$b" ] && echo "pid stable"
case $a in *[!0-9]*|'') echo "pid bad" ;; *) echo "pid numeric" ;; esac
[ "$a" -gt 0 ] && echo "pid positive"
c=$($SH -c 'echo $$')
[ "$c" != "$a" ] && echo "child pid differs"

echo "-- exit trap"
$SH -c 'trap "echo bye \$?" EXIT; echo body; exit 3'; echo "st=$?"
$SH -c 'trap "echo in trap; exit 5" EXIT; exit 1'; echo "st=$?"
$SH -c 'trap "echo fell off" EXIT; false'; echo "st=$?"
$SH -c 'trap "echo set" EXIT; trap - EXIT; echo none'; echo "st=$?"
$SH -c 'trap "echo first" EXIT; trap "echo second" 0'

echo "-- trap list"
$SH -c 'trap "echo x" EXIT; trap "" INT; trap "rm -f t" HUP TERM; trap'
$SH -c 'trap "echo x" INT; trap - INT; trap; echo empty'

echo "-- kill"
# 信号で終わった子についてホストのシェルが出す知らせ (Terminated 等) を
# 比べないように，子と状態の表示を ( ) に入れてその標準エラーを捨てる
ks() { ($SH -c "$1"; echo "st=$?") 2>/dev/null; }
ks 'kill $$; echo not reached'
ks 'kill -s HUP $$; echo not reached'
ks 'kill -INT $$; echo not reached'
ks 'kill -9 $$; echo not reached'
rm -f tmpkb
: > tmpkb
ks 'trap "rm -f tmpkb; trap - HUP; kill -s HUP \$\$" HUP; kill -s HUP $$; echo not reached'
[ -f tmpkb ] && echo "tmpkb left" || echo "tmpkb removed"
ks 'trap "echo caught" USR1; kill -s USR1 $$; echo continued'
ks 'trap "" TERM; kill $$; echo ignored'
ks 'trap "echo caught" TERM; trap 15; kill $$; echo not reached'
ks 'trap "echo t" TERM; trap - TERM; kill $$; echo not reached'
kill -l 9
kill -l 15
kill -l 143

echo "-- set -e"
$SH -e -c 'echo a; false; echo b'; echo "st=$?"
$SH -ec 'echo a; false; echo b'; echo "st=$?"
$SH -c 'set -e; echo a; false; echo b'; echo "st=$?"
$SH -c 'set -e; if false; then echo t; else echo e; fi; echo after'; echo "st=$?"
$SH -c 'set -e; false || echo or; echo after'; echo "st=$?"
$SH -c 'set -e; false && echo and; echo after'; echo "st=$?"
$SH -c 'set -e; ! true; echo after'; echo "st=$?"
$SH -c 'set -e; while false; do :; done; echo after'; echo "st=$?"
$SH -c 'set -e; f() { false; echo in f; }; f; echo after'; echo "st=$?"
$SH -c 'set -e; f() { false; echo in f; }; f || echo or; echo after'; echo "st=$?"
$SH -c 'set -e; (false); echo after'; echo "st=$?"
$SH -c 'set -e; false | true; echo after'; echo "st=$?"
$SH -c 'set -e; true | false; echo after'; echo "st=$?"
$SH -c 'set -e; x=$(false); echo after'; echo "st=$?"
$SH -c 'set -e; set +e; false; echo after'; echo "st=$?"
$SH -c 'set -e; trap "echo trap \$?" EXIT; false'; echo "st=$?"
$SH -c 'set -e; { false; echo in; }; echo after'; echo "st=$?"
$SH -c 'set -e; cat /no/such 2>/dev/null; echo after'; echo "st=$?"
$SH -c 'set -e; true 2>/dev/null < /no/such; echo after'; echo "st=$?"
$SH -c ': 2>/dev/null < /no/such; echo after'; echo "st=$?"
$SH -c 'true 2>/dev/null < /no/such; echo "after $?"'
$SH -c 'set -e
try_run() {
	if "$@" > /dev/null 2>&1; then echo y; else echo n; fi
}
r=$(try_run false)
s=$(try_run true)
echo "$r $s"'
echo "st=$?"
$SH -c 'set -o errexit; false; echo after'; echo "st=$?"
$SH -c 'set -e; set -o; echo listed' > /dev/null; echo "st=$?"

echo "-- return"
f() { echo f1; return 4; echo f2; }
f; echo "f st=$?"
g() { for i in 1 2 3; do [ $i = 2 ] && return; echo g$i; done; }
g; echo "g st=$?"
h() { false; return; }
h; echo "h st=$?"
k() { (return 6); echo "sub st=$?"; }
k
$SH -c 'echo before; return 3; echo after'; echo "st=$?"

echo "-- dot"
cat > dot1 <<'X'
dv=from_dot
dfn() { echo "dfn $1"; }
echo "in dot $# args"
return 7
echo not reached
X
. ./dot1
echo "st=$? dv=$dv"
dfn arg
$SH -c '. ./no_such_file 2>/dev/null; echo not reached'; echo "st=$?"
printf 'set -- p q r\necho "dot args $#"\n' > dot2
set -- a b
. ./dot2
echo "after dot $# $1"
rm -f dot1 dot2

echo "-- exec"
$SH -c 'exec echo replaced; echo not reached'; echo "st=$?"
$SH -c 'exec false; echo not reached'; echo "st=$?"
$SH -c 'trap "echo trap" EXIT; exec echo ex'; echo "st=$?"
$SH -c 'exec > exout; echo one; echo two'; echo "st=$?"
cat exout
$SH -c 'exec 2> exerr; echo e >&2; echo o'
cat exerr
rm -f exout exerr
$SH -c 'XV=1 exec $SH -c "echo \"[\$XV]\""'
$SH -c 'XV=2 exec 3>/dev/null; $SH -c "echo \"[\$XV]\""; echo "[$XV]"'

echo "-- subshell"
v=outer
(v=inner; echo "in $v")
echo "out $v"
d=$(pwd)
(cd /; pwd)
[ "$(pwd)" = "$d" ] && echo "cwd kept"
(exit 9); echo "st=$?"
(trap "echo sub exit" EXIT; echo sub body)
echo "after sub"
(f() { echo sub f; }; f)
f
x=$(v=cmd; echo "$v")
echo "x=$x v=$v"
y=$(exit 4); echo "st=$?"
z=$(cd /; pwd); echo "z=$z"
[ "$(pwd)" = "$d" ] && echo "cwd kept again"
(set -- s1 s2; echo "sub $#")
echo "out $#"
( (echo nested) )
(echo a; echo b) | cat
echo "st=$?"
(set -e; false; echo not reached); echo "st=$?"
w=$( (echo deep) ); echo "w=$w"

echo "-- printf"
printf '%s\n' hello
printf '%s-%s\n' a b c d e
printf '[%5s][%-5s][%.2s]\n' ab cd efgh
printf '[%d][%5d][%-5d][%05d][%+d]\n' 42 42 42 42 42
printf '[%x][%X][%o][%u]\n' 255 255 8 7
printf '[%c][%c]\n' xyz q
printf '%b|%s\n' 'a\tb' 'a\tb'
printf 'no newline'
printf '\n'
printf '%%|%s|\n'
printf '%d\n' 0x1f 010 -3
printf '[%*d][%-*s]\n' 4 7 3 z
printf '%s\n'
printf 'e\101\n'
printf '%b\n' 'stop\chere'
printf '%.3d|%3.1s|\n' 5 abc

echo "-- cmp"
printf 'abc\n' > c1
printf 'abc\n' > c2
printf 'abd\nx\n' > c3
cmp -s c1 c2; echo "same st=$?"
cmp -s c1 c3; echo "diff st=$?"
cmp c1 c3; echo "st=$?"
cmp c1 c2; echo "st=$?"
cmp -s c1 /no/such 2>/dev/null; echo "missing st=$?"
printf 'abc\nmore\n' > c4
cmp c1 c4 2>/dev/null; echo "short st=$?"
rm -f c1 c2 c3 c4

echo "-- getconf"
getconf LFS_CFLAGS
getconf LFS_LDFLAGS
getconf LFS_LIBS
getconf NO_SUCH_VAR 2>/dev/null; echo "st=$?"

echo "-- expansions"
unset u
e=
s=val
echo "[${u-d}][${e-d}][${s-d}]"
echo "[${u:-d}][${e:-d}][${s:-d}]"
echo "[${u+a}][${e+a}][${s+a}]"
echo "[${u:+a}][${e:+a}][${s:+a}]"
echo "[${u=as}][$u]"
echo "[${e:=as2}][$e]"
echo "[${#s}][${#nope}][${#}]"
set -- 1 2 3 4 5 6 7 8 9 10 11
echo "[${10}][${11}][$#]"
$SH -c 'echo ${nope?gone}; echo not reached' 2>/dev/null; echo "st=$?"
$SH -c 'n=""; echo ${n:?empty}; echo not reached' 2>/dev/null; echo "st=$?"
$SH -c 'n=1; echo ${n?x} ${n:?y}'
set --
echo "[${1-none}][${#}]"
CC=${CC-gcc}
echo "CC=$CC"
: ${PFX:=pre}
echo "PFX=$PFX"

echo "-- here-doc"
hv=val
cat <<'X'
q $hv `x` \$
X
cat <<"X"
dq $hv
X
cat <<\X
bs $hv
X
cat <<X
u $hv \$hv
X
cat <<X > hd1; cat hd1
after $hv
X
cat <<A; cat <<B
a1
A
b1
B
cat <<-X
	tab $hv
	X
rm -f hd1

echo "-- tables"
# 数は $(( )) を使わずに文字列の長さで数える (算術展開は第 4 段で扱う)
set --
i=
while [ ${#i} -lt 300 ]; do set -- "$@" "w${#i}"; i=$i.; done
echo "args $# ${300}"
big=x
i=
while [ ${#i} -lt 14 ]; do big="$big$big"; i=$i.; done
echo "big ${#big}"
i=
while [ ${#i} -lt 100 ]; do eval "fn${#i}() { echo fn${#i}; }"; i=$i.; done
fn0
fn99
rd() { echo old; }
rd() { echo new; }
rd
i=
while [ ${#i} -lt 600 ]; do eval "var${#i}=v${#i}"; i=$i.; done
echo "$var0 $var599"
cat <<'X' > hd
q $big
X
cat hd
rm -f hd
echo "done"
