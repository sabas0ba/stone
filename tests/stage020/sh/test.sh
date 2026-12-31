# test の式
echo x > f
mkdir -p d
t() { test "$@"; echo "$* => $?"; }
t; t a; t ""; t -f; t -z ""; t -n ""; t ! a; t ! ""; t a = a; t a != a; t -f = -f; t = = =; t "(" = "("; t -d d -a -f f; t -f d -o -d d; t ! -d d; t ! a = b; t 3 -lt 10; t 10 -le 3; t -x d; t -f /dev/null; t -e /dev/null; t -s /dev/null; t -s f; t "(" a ")" ; t "(" -f d -o a ")" -a b; t -r /nothere
[ a = a ] && echo b; [ a = a -a b = b ] && echo c
test abc -gt 1 2>/dev/null; echo $?
for i in 1 2 3; do for j in 1 2 3; do test $j = 2 && continue 2; test $i = 3 && break 2; echo $i$j; done; echo no; done
while :; do echo w; break; done; until false; do echo u; case x in x) break;; esac; echo bad; done; echo $?
f() { for i in a b; do return 3; done; }; f; echo $?
echo "$IFS" | wc -c
rm -rf d f
