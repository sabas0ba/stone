# $(MAKE) は起動した名前のまま (PATH から探した make)。子の make も
# その名前で PATH から起動する (tests/stage019/test.sh)
all:
	@echo 'MAKE=$(MAKE)'
	@$(MAKE) -s -f name.mk sub
sub:
	@echo 'sub MAKELEVEL=$(MAKELEVEL)'
