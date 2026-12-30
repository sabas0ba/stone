# here-doc の本文と ` ... ` の中の \
x=v
cat <<A
'\x00' "\$x" \\ \` "a\"b" \
joined `echo "q $x" | sed 's/q/Q/'` 'keep $x'
A
cat <<'A'
'\x00' "\$x" \\ `echo`
A
printf "%s\n" `printf %s \\\\a` "`echo \"in $x\"`" "`echo \$x \`echo n\``" `echo 'a\$b' "\\$x"`
printf "%s\n" "\x \" \$x \\ '"
y=`cat <<B
h $x
B
`
printf "%s\n" "$y"
printf "%s\n" `expr "X/a/b" : 'X\(.*[^/]\)//*[^/][^/]*/*$' \| "Xa" : 'X\(.\)'`
printf "%s\n" a\\b 'a\b' "a\b"
