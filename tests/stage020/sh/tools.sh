# cp・mv・rmdir・uniq・od と awk の 8 進の逃がし
# 正規表現の中の 8 進の逃がしが表す . を文字とみるかは awk の実装で割れるので，見ない
mkdir -p d/e; echo a > f; echo b > g; cp f d; cp f g d/e; ls d d/e; cat d/f d/e/g
cp -r d d2; cat d2/e/g; mv g d2; ls d2; mv f h; cat h; mv d2 d3; ls d3
cp d x 2>/dev/null; echo $?; cp f h nodir 2>/dev/null; echo $?
rmdir d 2>/dev/null; echo $?; mkdir z; rmdir z; echo $?
printf 'a\na\nb\na\n' | uniq; printf 'a\na\nb\n' | uniq -c; printf 'a\na\nb\n' | uniq -d; printf 'a\na\nb\n' | uniq -u
printf 'AB\001\377\n' | od -b; printf 'AB\n' | od -An -t x1
printf '0123456789abcdef0123456789abcdef0123456789abcdefz' | od -b
printf '\177ELF\002x\n' | awk '/\177ELF\002/ { print "elf64" } /\177ELF\001/ { print "elf32" }'
awk 'BEGIN { print "\101\102" ; if ("a.b" ~ /a\56b/) print "dot" }'
rm -rf d d3 h x
