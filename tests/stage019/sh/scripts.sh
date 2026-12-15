# Kbuild の scripts/*.sh とレシピが使う道具と組込み (docs/stage019-linux.md 11.9)。
# $1 に試すシェルの経路を受ける
SH=$1
# 節の見出しは "-- " で始める (tools/sh6.sh は stone の出力を "== " の行で切り分ける)
export SH
mkdir -p w
cd w

echo "-- head"
# Kbuild: $(CC) --version | head -n 1
printf 'cc 1.0\nsecond\nthird\n' > v.txt
head -n 1 v.txt
head -n1 v.txt
head -2 v.txt
cat v.txt | head -n 1
head -n 0 v.txt; echo "n0 st=$?"
head -n x v.txt 2>/dev/null; echo "bad st=$?"

echo "-- cat"
# gen_initramfs_list.sh: cat X | cat - > Y
cat v.txt | cat - > c.txt
cat c.txt
echo in | cat -- v.txt - v.txt | wc -l

echo "-- expr"
# Kbuild: expr $(VERSION) \* 65536 + 0$(PATCHLEVEL) \* 256 + 0$(SUBLEVEL)
expr 5 \* 65536 + 04 \* 256 + 0255
# link-vmlinux.sh: expr 0$(cat .version) + 1
echo 7 > .version
expr 0$(cat .version) + 1
expr 7 / 2; expr 7 % 3; expr -7 / 2; expr 2 - 5
expr \( 1 + 2 \) \* 3
expr 3 \< 10; expr a \< b; expr 10 \> 9; expr 1 = 1; expr 1 != 1
expr 0 \| 5; expr 3 \| 5; expr 0 \& 5; expr 3 \& 5; expr "" \| ""
expr abcdef : 'abc'; expr abcdef : 'b'; expr abcdef : 'a\(.*\)e'; expr abc : 'x\(.*\)'
expr 1 + 1 > /dev/null; echo "st=$?"
expr 0 > /dev/null; echo "zero st=$?"
expr a + 1 > /dev/null 2>&1; echo "nonint st=$?"
expr 1 / 0 > /dev/null 2>&1; echo "div0 st=$?"

echo "-- rm"
mkdir -p a/b/c d
echo x > a/f; echo y > a/b/g; echo z > a/b/c/h
rm a 2>/dev/null; echo "rm dir st=$?"
[ -d a ] && echo "a stays"
rm -rf a; echo "rm -rf st=$?"
[ -d a ] || echo "a gone"
rm -r d; echo "rm -r empty st=$?"
[ -d d ] || echo "d gone"
rm -f nosuch; echo "rm -f nosuch st=$?"
rm nosuch 2>/dev/null; echo "rm nosuch st=$?"
echo q > -e; rm -- -e; [ -f ./-e ] || echo "-e gone"
# scripts/Kbuild.include の try-run
$SH -c 'mkdir -p .tmp_k/tmp; trap "rm -rf .tmp_k" EXIT; echo t > .tmp_k/tmp/o; [ -f .tmp_k/tmp/o ] && echo made'
[ -d .tmp_k ] || echo "try-run cleaned"

echo "-- ln"
# 記号リンクをディレクトリへ向ける形 (Kbuild の ln -fsn $(srctree) source) は
# ホストと stone で振舞いが違うので ln-stone.sh と test.sh の Kbuild の節で見る
mkdir -p ld; echo one > lf
ln lf lg; echo "hard st=$?"; cat lg
ln lf lg 2>/dev/null; echo "again st=$?"
echo two > lf2; ln -f lf2 lg; echo "force st=$?"; cat lg
ln lf ld; echo "into dir st=$?"; cat ld/lf
ln -s lf2 lh; echo "sym file st=$?"; cat lh
ln -fs lf lh; echo "sym force st=$?"; cat lh
ln only 2>/dev/null; echo "one arg st=$?"

echo "-- read"
printf '3\ti386\tread\tsys_read\n1 i386 exit sys_exit\n2 i386  fork   sys_fork\nx comment\n' > tbl
# checksyscalls.sh: grep | sort -n | while read nr abi name entry
grep '^[0-9]' tbl | sort -n | while read nr abi name entry; do
    echo "#warning syscall $name ($nr $entry)"
done
while read a b; do echo "[$a][$b]"; done < tbl
{ read l1; read l2; echo "l1=$l1"; echo "l2=$l2"; } < tbl
read x < tbl; read y < tbl; echo "x=$x y=$y"
printf 'a\\ b c\\\nd e\n' | { read p q; echo "p=$p q=$q"; }
printf 'a\\ b c\n' | { read -r p q; echo "p=$p q=$q"; }
printf '  lead  mid  trail  \n' | { read one; echo "one=[$one]"; }
printf 'a:b::c:\n' | { IFS=: read u v w; echo "u=[$u] v=[$v] w=[$w]"; }
printf 'only\n' | { read m n; echo "m=[$m] n=[$n]"; }
printf 'noeol' | { read z; echo "st=$? z=[$z]"; }
: | { read e; echo "st=$? e=[$e]"; }

echo "-- sort"
printf '10 x\n-3 a\n2.50 b\n2.5 a\nabc\n 7 q\n-0 z\n0 y\n10 x\n' > ns
for o in -n -rn -u -nu -r; do echo "sort $o"; sort $o ns; done
sort ns

echo "-- xtrace"
# link-vmlinux.sh: V=1 では set -x
$SH -c 'set -x; A=1; [ "$A" = 1 ] && echo yes; f() { echo in-f; }; f arg 2>/dev/null; set +x; echo quiet' 2>&1
$SH -c 'set -o xtrace; : one; set +o xtrace; : two' 2>&1
