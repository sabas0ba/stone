# -n でも読み込む記述は作り直して読み直す (tests/stage019/test.sh)
include out/inc.mk
all:
	@echo all V=$(V)
out/inc.mk:
	echo 'V := 1' > out/inc.mk
