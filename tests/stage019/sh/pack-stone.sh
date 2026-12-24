# kernel32 の詰め直し (docs/stage019-linux.md 12.12)。16 MiB の像の上で，
# 合わせて 80 MiB ほどを書いては消し，伸ばしては引っ越させる。残した
# ファイルの中身を sha1sum で出す。$1 は試すシェルの経路 (使わない)
cat seed > keep1
i=0
while [ "$i" -lt 32 ]; do
    cat seed seed seed seed > t
    cat seed >> grow
    rm t
    if [ "$i" = 12 ]; then
        cat seed seed > keep2
    fi
    i=$(expr "$i" + 1)
done
sha1sum keep1 keep2 grow
