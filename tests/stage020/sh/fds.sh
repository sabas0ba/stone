# fd 3 以上の付け替えが残る範囲と，trap の中
exec 5>>k8.log
f() { exec 6>&5; }
f
trap 'x=$?; { echo trap $x; } >&5; cat k8.log; rm -f k8.log; exit $x' 0
echo a >&6
exec 5>/dev/null
exec 5>>k8.log
{ echo b; } >&5
if test 1 = 1; then exec 7>&5; echo c >&7; fi
echo d >&7
exec 7>&-
(exec 5>/dev/null; echo hidden >&5)
echo e >&5
exit 3
