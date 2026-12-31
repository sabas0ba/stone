# ${V#...} と case のパターンの引用，算術展開
d="a/b/c"
echo "[${d##*/}]" "[${d%/*}]" [${d%"$d"}] "[${d%"$d"}]" [${d#"a/"}] [${d%'/c'}] "${d%"/c"}x"
e=; echo [${e:-"a b"}] "[${e:-"a b"}]"
p='*'; f='a*b'; echo ${f%"$p"b} ${f%$p} "${f#a"$p"}"
f() { echo $#; }
f "${d##*/},${d%/*},"${d%"$d"}, x
test "${d##*/},${d%/*},"${d%"$d"}, \
   = c,a/b,, \
 && echo ok
(set foo; test "${#d}" -eq 5) && echo len
q='a*'; case abc in "$q") echo bad;; $q) echo star;; esac; case 'a*' in "$q") echo lit;; esac
case x in [!a-c]) echo neg;; esac; case 'a b' in a\ b) echo sp;; esac; case '\' in \\) echo bs;; esac
case a/b in */*) echo sl;; esac; case "" in "") echo emp;; esac; case '[' in \[) echo br;; esac
v=x.tar.gz; echo ${v%.*} ${v%%.*} ${v#*.} ${v##*.}; g=/a/b; echo ${g%/*}
i=0; while test $i -lt 3; do i=$((i+1)); done; echo $i $((i*=2)) $i $((1?2:3)) $((0x10)) $((1&&0||1))
echo $( (echo sub) ) `echo $((2+3))`
