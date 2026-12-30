# grep の選択肢と ls
printf 'abc\nABC\nxyz\nab\n' > g1
printf 'abc\n' > g2
grep abc g1; grep -c b g1; grep -i abc g1; grep -v b g1; grep -n b g1; grep -l abc g1 g2
grep -c abc g1 g2; grep -h abc g1 g2; grep abc g1 g2; grep -x ab g1; grep -F 'a.c' g1; echo $?
grep -e xyz -e 'b$' g1; grep -E 'x|A' g1; grep -q abc g1 && echo q; grep nothere g1; echo $?
grep -s x nofile; echo $?; grep -c '$' < g1; echo ab | grep -c a
sleep 1 2>/dev/null
mkdir -p l; : > l/b; : > l/a; : > l/.h
ls l; ls -a l | grep h; ls -d l; ls l/a l/b; ls nofile 2>/dev/null; echo $?
test "`ls -di l`" = "`ls -di ./l | sed 's,\./,,'`" && echo same
rm -rf l g1 g2
