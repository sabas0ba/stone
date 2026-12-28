# tr と，${} の中の引用と，算術展開
case `printf '%s\n' "this is the am__doit target"` in #(
*the\ am__doit\ target*) echo GNU ;; *) echo none;;
esac
d="a/b/c"
test "${d##*/},${d%/*},"${d%"$d"}, = c,a/b,, && echo x1
eval 'test $(( 1 + 1 )) -eq 2 && test "${#d}" -eq 5' && echo x2
echo "aab  bcc" | tr -s ' ' ; echo "abc123" | tr -cd '0-9'; echo; echo "a.b" | tr -c 'a-z\n' '_'; echo abc | tr '[a-z]' '[A-Z]'; echo abC | tr '[:lower:]' '[:upper:]'; echo "x  y" | tr -s '[:space:]' '\n'
echo $((3*(2+1))) $((7/2)) $((7%4)) $((1<2)) $((-3+1))
x=5; echo $((x+1)) $(($x*2))
