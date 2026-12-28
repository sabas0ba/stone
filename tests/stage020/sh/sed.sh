# sed の t T h H g G x a i c と空の正規表現
printf 'a\nb\nc\nxay\n' > se.in
for c in 's/a/A/;t;s/$/!/' ':a;s/^.\{1,4\}$/&#/;ta' 'h;s/./X/g;G' 'x;$G' '1!G;h;$!d' '/b/a\
after\
two' '/b/i\
bef' '2,3c\
chg' 'N;P;D' '$!{h;d;};H;x' 's/a/1/;T;s/$/ok/' '/a/{s//Z/;t end
s/$/no/
:end
}' ; do echo "== $c"; sed "$c" se.in; done
sed -n '/a/{=;p;}' se.in
rm -f se.in
