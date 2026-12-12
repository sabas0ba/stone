# 輸出した変数が環境として子の make へ渡る (tests/stage019/test.sh)。
# stone では mk21 -> sh6 (/bin/sh -c) -> mk21 の順に渡る
export FOO = from-parent
BAR = not-exported
all:
	@$(MAKE) -s -f envsub.mk
