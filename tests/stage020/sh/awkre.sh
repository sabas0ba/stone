# awk の [ ] の中の逃がしと，動的な正規表現を多く使う台本，空の文字列の分割
printf 'trigraphs x\n\tindent\n;note\n\\back\nplain\n' > f
awk '/^[^ \t]/ { print "name " $0 } /^[ \t]*(;|$)/ { print "skip " $0 } /[\\]/ { print "bs " $0 }' f
awk 'BEGIN { s = "a/b]c-d^e\"f"; n = split("[\\/] [\\]] [\\-] [\\^] [a\\-c] [^a-z\\/\\]] [\\\"] [\\]a] [^\\]]", p, " ")
  for (i = 1; i <= n; i++) { t = s; k = gsub(p[i], "#", t); print p[i], k, t } }'
awk 'BEGIN { print match("x\ty", /[\t]/), match("ab12", /[[:digit:]\t]+/), RLENGTH, match("a\\t", /[^a\\]/) }'
awk 'function flag(re, s) { return match(s, "[ \t]" re "[ \t(]") }
  BEGIN { for (i = 0; i < 600; i++) { r = "Set" i "By[A-Z][a-z]+"; if (flag(r, "x Set" i "ByCombined y")) n++ }
    for (i = 0; i < 600; i++) if (flag("Set" i "By[A-Z][a-z]+", "x Set" i + 1 "ByCombined y")) m++
    print n, m + 0 }'
awk 'BEGIN { p[1] = "old"; print split("", p, " \\|\\| "), split("", q, ":"), split("a || b", p, " \\|\\| "), p[2], (1 in q)
  print match("a^b", /[\^]/), match("a-^", /[\^\-]/), match("^-x", /[^\^\-]/) }'
printf 'a:b\n\nc\n' | awk -F: '{ print NF }'
rm f
