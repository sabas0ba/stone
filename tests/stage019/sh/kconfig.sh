# Kconfig の $(shell ...) と scripts の下の台本が使う形 (docs/stage019-linux.md 12.2)。
# kconf1 は $(shell) を popen で `/bin/sh -c` に渡す。$1 に試すシェルの経路を受ける
SH=$1
# 節の見出しは "-- " で始める (tools/sh6.sh は stone の出力を "== " の行で切り分ける)
export SH
mkdir -p k
cd k
d=$(pwd)

# 台本。#! の無いものと #!/bin/sh -e のもの
cat > run1 <<'END'
echo "run1 n=$# [$1] [$2] CC=[${CC-unset}]"
END
cat > run2 <<'END'
#!/bin/sh -e
x=$(echo inner | tr a-z A-Z)
echo "run2 $x $(echo deep | head -n 1)"
false
echo "run2 not reached"
END
cat > run3 <<'END'
v=$(cat <<EOS
line $1
EOS
)
echo "run3 [$v]"
END
chmod 755 run1 run2 run3

echo "-- command"
# init/Kconfig: $(success,command -v $(CC)) の形
{ command -v "$d/run1"; } >/dev/null 2>&1 && echo "n" || echo "y"
{ command -v "$d/none"; } >/dev/null 2>&1 && echo "n" || echo "y"
command -v "$d/none"; echo "st=$?"
command -v echo
command -v test
f() { echo "in f"; }
command -v f
command echo "plain"
command f 2>/dev/null; echo "command f st=$?"
command -p echo "with -p"

echo "-- script"
./run1 a b
"$d/run1" x
CC=gcc ./run1 y
./run2; echo "run2 st=$?"
./run2 | tr A-Z a-z
y=$(./run2 | head -n 1)
echo "y=[$y]"
./run3 arg
{ "$d/run1" q; } >/dev/null 2>&1 && echo "y" || echo "n"

echo "-- env"
export Z=z
env | grep '^Z='
env X=1 ./run1 e
env "CC=a b" ./run1 e2
env -i Y=2 "$SH" -c 'echo "[$Y][${Z-unset}]"'
env -u Z "$SH" -c 'echo "Z=[${Z-unset}]"'
echo "Z still=$Z"
env W=w true; echo "W=[${W-unset}]"
env ./none 2>/dev/null; echo "env none st=$?"
{ env "CC=./run1" "$SH" -c '$CC z'; } 2>&1

echo "-- tail"
printf 'a\nb\nc\nd' > t.txt
tail -n 1 t.txt; echo
tail -n 2 t.txt; echo
tail -2 t.txt; echo
tail -n +3 t.txt; echo
tail -n 0 t.txt; echo "n0"
printf 'p\nq\n' | tail -n 1
printf 'one\ntwo\n' > u.txt
tail u.txt
tail -n1 u.txt
cat u.txt | tail -n 5
echo __GNUC__ | tr G g | tail -n 1

echo "-- mktemp"
m=$(TMPDIR=$d mktemp)
case $m in "$d"/tmp.??????????) echo "default form" ;; *) echo "bad [$m]" ;; esac
[ -f "$m" ] && echo "file made"
m2=$(mktemp "$d/x.XXXX")
case $m2 in "$d"/x.????) echo "template form" ;; *) echo "bad [$m2]" ;; esac
[ "$m" != "$m2" ] && echo "differ"
m3=$(mktemp -d "$d/dir.XXXXXX")
[ -d "$m3" ] && echo "dir made"
mktemp "$d/few.XX" 2>/dev/null; echo "few st=$?"
m4=$(mktemp)
[ -f "$m4" ] && echo "tmp made"
rm -rf "$m" "$m2" "$m3" "$m4"
# tools-support-relr.sh の形
t=$(mktemp)
trap "rm -f $t.o $t" EXIT
echo "x" > "$t.o"
[ -f "$t.o" ] && echo "trap set"
