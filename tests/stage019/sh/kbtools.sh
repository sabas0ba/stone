# Kbuild の台本が呼ぶ cut・sha1sum・date・find (docs/stage019-linux.md 12.9)。
# $1 に試すシェルの経路を受ける。誤りの文言は道具ごとに違うので状態だけを見る
SH=$1
# 節の見出しは "-- " で始める (tools/sh6.sh は stone の出力を "== " の行で切り分ける)
mkdir -p kt
cd kt

echo "-- cut"
# scripts/mkcompile_h の UTS_TRUNCATE
UTS_TRUNCATE="cut -b -64"
s=abcdefghijklmnopqrstuvwxyz0123456789abcdefghijklmnopqrstuvwxyz0123456789XYZ
echo "#define UTS_VERSION \"$(echo "$s" | $UTS_TRUNCATE)\""
echo "short" | cut -b -64
printf 'hello\nworld\n' | cut -c 2-3,5
printf 'hello\nworld' | cut -b 4-
echo 'a:b:c:d' | cut -d: -f2,4
echo 'a:b:c:d' | cut -d : -f 3-
echo 'a:b:c:d' | cut -d: -f-2
printf 'nodelim\nx:y\n' | cut -d: -f2
printf 'nodelim\nx:y\n' | cut -s -d: -f2
printf 'one\ttwo\tthree\n' > tabs
cut -f2 tabs
cut -f1,3 - < tabs
cut -b 0 tabs 2> /dev/null; echo "bad list st=$?"
cut tabs 2> /dev/null; echo "no list st=$?"

echo "-- sha1sum"
# scripts/atomic/check-atomics.sh の 2 つの形
echo '' | sha1sum - > /dev/null 2>&1; echo "probe st=$?"
echo '' | sha1sum -
printf 'abc' | sha1sum
printf '' | sha1sum
# 55・56・64 バイト (詰め物が次の区画にまたがる境目) と 1000 バイト
printf '%55s' '' | sha1sum
printf '%56s' '' | sha1sum
printf '%64s' '' | sha1sum
printf '%1000s' '' | tr ' ' x > big
sha1sum big
printf 'line 1\nline 2\n// 0123\n' > hdr
NEWSUM="$(sed '$d' hdr | sha1sum)"
NEWSUM="${NEWSUM%% *}"
echo "[$NEWSUM]"
OLDSUM="$(tail -n 1 hdr)"
echo "[${OLDSUM#// }]"
sha1sum hdr big
sha1sum nonexist 2> /dev/null; echo "missing st=$?"

echo "-- date"
# usr/gen_initramfs_list.sh が KBUILD_BUILD_TIMESTAMP を秒にする形
KBUILD_BUILD_TIMESTAMP='Thu Jan  1 00:00:00 UTC 1970'
timestamp="$(date -d"$KBUILD_BUILD_TIMESTAMP" +%s || :)"
echo "timestamp=[$timestamp]"
date -d "Sat Dec 19 12:34:56 UTC 2026" +%s
date -d "Thu Feb 29 23:59:59 UTC 2024" +%s
date -d @1766147696
date -d @0 '+%Y-%m-%d %H:%M:%S'
date -d @-1 +%F_%T
date -d "2024-02-29 23:59:59" "+%F %T %a %b %e %j %u %w %y"
date -d "2000-03-01" +%s
date -d "1969-07-20 20:17:40" +%s
# stone の long は 32 ビットなので 2038-01-19 03:14:07 までを受ける
date -d "2038-01-19 03:14:07" +%s
date --date="2021-01-01 00:00" "+%% %s"
timestamp="$(date -d"not a date" +%s 2> /dev/null || :)"
echo "bad=[$timestamp]"

echo "-- find"
mkdir -p d/x/y d/z
: > d/a.gen.S
: > d/x/b.gen.S
: > d/x/c.S
: > d/z/gen.S
# drivers/base/firmware_loader/builtin/Makefile の clean-files
find d -name \*.gen.S 2> /dev/null | sort
find d -name '*.S' | sort
find d -type d | sort
find d -type f -name 'c*' | sort
find d/x | sort
find d -maxdepth 1 | sort
find d -mindepth 2 -type f | sort
find d -name '*.gen.S' -print | sort
(cd d && find . -name 'b*' | sort)
(cd d && find -type d | sort)
find nonexist -name x 2> /dev/null; echo "missing st=$?"
