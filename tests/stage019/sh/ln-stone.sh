# stone の上だけで走らせる台本 (docs/stage019-linux.md 11.9)。sfs2 に記号リンクが
# 無いので，ディレクトリへ向けた ln -s は作れないと言って状態 1 で終わる。
# 期待 (ln-stone.expect) は手で書いた (dash とホストは記号リンクを作るので比べない)。
# $1 に試すシェルの経路を受ける
mkdir -p lw/src
cd lw
echo inner > src/x
ln -fsn /t/lw/src source 2>/dev/null; echo "sym dir st=$?"
[ -f source ] || [ -d source ] || echo "source not made"
ln -s src source2 2>&1
