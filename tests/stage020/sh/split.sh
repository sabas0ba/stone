# IFS による語の分割と $* と $@
f() { echo "$#:$1|$2|$3|"; }
set -- a "" "c d"
f "$@"; f $@; f "$*"; f $*; f "x$@y"
IFS=:; f "$*"; x=a:b::c; f $x; x=:a; f $x; x="a b"; f $x; f "$x"; f p:$x:q
IFS=' :'; x=" a : b  c"; f $x
IFS=; x="a b"; f $x
unset IFS; x="a  b"; f $x; f "" ; f '' ""
set --; f "$@"; f "$*"; f "a$@"
set -- ""; f "$@"
y=; f $y; f ${y:-"p q"} ; f ${y:-p q}; f ${y:-'*'}
for i in "$@"; do echo "[$i]"; done
: > ga; : > gb
echo g[ab] 'g[ab]' "g*"; z='g*'; echo $z "$z"
rm -f ga gb
