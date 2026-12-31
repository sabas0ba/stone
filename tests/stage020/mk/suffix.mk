# 接尾辞規則・vpath・中間のファイル・明示の規則での $*・wordlist・組込みの変数・
# 子の make の知らせ (tests/stage020/test.sh)
.SUFFIXES:
.SUFFIXES: .q .w .z .t .x
L := a   b  c d
vpath %.x d1:d2
vpath v2.x d1
vpath v2.x
vpath %.k d2
all: s1.t s2.t o.a.t o.b.t o.p.t o.n.z o.v1.t o.v2.t hand.t child
	@echo "all: $^"
	@echo "[$(wordlist 1,3,$(L))] [$(wordlist 3,9,$(L))] [$(wordlist 3,2,$(L))]"
	@echo "$(AR) $(CC) $(AS) $(RM) $(CPP) $(origin CC) $(MY)"
.q.t:
	@echo "suffix $< $@ $*"
	@cat $< > $@
.x.t:
	@echo "suffix-x $< $@ $*"
	@cat $< > $@
o.%.t: %.q
	@echo "pattern $< $@ $*"
	@cat $< > $@
o.v%.t: v%.x
	@echo "vpath $< $@ $*"
	@cat $< > $@
%.z: %.w
	@echo "z $< $@"
	@cat $< > $@
o.%.w: %.q
	@echo "w $< $@"
	@cat $< > $@
hand.t: a.q
	@echo "explicit $@ [$*]"
	@cat $< > $@
child:
	@$(MAKE) -f suffix.mk none sub.t
	@$(MAKE) -f suffix.mk sub.t
none:
sub.t: b.q
	@echo "sub $*"
	@cat $< > $@
.PHONY: all child
