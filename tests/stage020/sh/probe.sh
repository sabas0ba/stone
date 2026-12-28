# configure がプログラムを探す形と，fd 3 以上の付け替え
mkdir -p d1 d2
: > d2/perl
chmod 755 d2/perl
c=/dev/null
if test -r "$c"; then
  if test /dev/null != "$c" && test -f "$c"; then echo load; fi
else echo create
fi
PATH_SEPARATOR=:
as_dummy=d1:d2:d3
as_save_IFS=$IFS; IFS=$PATH_SEPARATOR
for as_dir in $as_dummy
do
  IFS=$as_save_IFS
  test -z "$as_dir" && as_dir=.
  for e in '' .exe; do
    echo "$as_dir/perl$e"
  if { test -f "$as_dir/perl$e" && test -x "$as_dir/perl$e"; }; then
    echo "found $as_dir"
    break 2
  fi
done
  done
IFS=$as_save_IFS
as_test_x='test -x'
as_executable_p=$as_test_x
if { test -f d2/perl && $as_test_x d2/perl; }; then echo y; fi
if test -x / >/dev/null 2>&1; then
  if ls -dL / >/dev/null 2>&1; then echo a; else echo b; fi
fi
exec 5>>k.log
echo log >&5
cat <<_ACEOF >&5
here
_ACEOF
{ (eval echo hi) 2>&5; } >&5
cat k.log; rm k.log
exec 7<&0 </dev/null 6>&1
echo six >&6
exec 7<&-
rm -rf d1 d2
# 作った台本に +x を付け，名前で走らせる (gcc/genmultilib の形)
cat > again <<\EOF
#!/bin/sh
echo "again $1"
if [ "$1" != 3 ]; then ./again `expr $1 + 1`; fi
EOF
chmod +x again
x=`./again 1`
echo "[$x]"
