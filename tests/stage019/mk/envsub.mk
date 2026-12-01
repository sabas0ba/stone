# env.mk から呼ばれる。環境から来た変数を出す
all:
	@echo FOO=$(FOO) BAR=$(BAR) MAKELEVEL=$(MAKELEVEL)
