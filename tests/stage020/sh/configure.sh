# autoconf の名前の変換 (eval sed) と，並びと管
as_cr_letters='abcdefghijklmnopqrstuvwxyz'
as_cr_LETTERS='ABCDEFGHIJKLMNOPQRSTUVWXYZ'
as_cr_Letters=$as_cr_letters$as_cr_LETTERS
as_cr_digits='0123456789'
as_cr_alnum=$as_cr_Letters$as_cr_digits
as_tr_cpp="eval sed 'y%*$as_cr_letters%P$as_cr_LETTERS%;s%[^_$as_cr_alnum]%_%g'"
as_tr_sh="eval sed 'y%*+%pp%;s%[^_$as_cr_alnum]%_%g'"
echo "sys/stat.h" | $as_tr_sh
echo "HAVE_sys/stat.h" | $as_tr_cpp
x=`echo "ac_cv_header_sys/stat.h" | $as_tr_sh`; echo $x
v=ac_cv; eval "$v=yes"; eval "test \"\${$v+set}\"" = set && echo set; eval as_val=\$$v; echo $as_val
eval "echo 'a  b'" ; eval echo "'a  b'"; eval 'echo "x  $v"'
ac_cv_prog_cc_c89=
case "x$ac_cv_prog_cc_c89" in
  x)
    echo none ;;
  xno)
    echo uns ;;
  *) echo other ;;
esac
for ac_arg in '' -qlanglvl=extc89 -std "-Aa -D_HPUX_SOURCE" "a
b"
do
  echo "[$ac_arg]"
done
echo "a b" | while read p q; do echo "$q $p"; done
f() { echo in; }; f | cat
echo x | f
{ echo 1; echo 2; } | sed 's/1/one/'
if echo abc | grep b >/dev/null; then echo yes; fi
