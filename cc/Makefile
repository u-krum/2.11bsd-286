# The 286 cross toolchain.
#
# cpp, c0 and c1 are 2.11BSD's C preprocessor and compiler, retargeted;
# as and ld are the port's own assembler and linker (docs/OBJECT.md).
# Each directory has its own Makefile and its own test:
#
#   make		build them all
#   make test		run every test, including float.s against the host's
#			IEEE arithmetic and the 286 tests through the port's
#			own as and ld in QEMU
#
# The 286 tests also run through nasm and GNU ld, which is the reference
# path c1's own test uses: two independent ways to build the same image,
# and they must print what the PDP-11 printed.

TOOLS	= cpp c0 c1 as ld

all:
	@for d in $(TOOLS); do \
		echo "	$$d"; \
		$(MAKE) -C $$d || exit 1; \
	done

test: all
	@for d in cpp as ld c0; do \
		echo "	test $$d"; \
		$(MAKE) -C $$d test || exit 1; \
	done
	@echo "	test lib286 floating point against the host's IEEE"
	@python3 -I lib286/test/fptest.py
	@echo "	test tests286 through as and ld"
	@AS=$(CURDIR)/as/as LD=$(CURDIR)/ld/ld tests286/run.sh
	@echo "	test tests286 through nasm and GNU ld"
	@tests286/run.sh

clean:
	@for d in $(TOOLS); do $(MAKE) -C $$d clean; done

.PHONY: all test clean
