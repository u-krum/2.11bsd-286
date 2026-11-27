# Host (cross) build of ld, the 286 linker.
#
# K&R C like the assembler, so the port can build it itself later.

CC	= cc
CFLAGS	= -O2 -g -std=gnu89 -fwrapv -fsigned-char \
	  -Wno-parentheses -Wno-dangling-else -Wno-implicit-int \
	  -Wno-implicit-function-declaration -Wno-return-type \
	  -Wno-deprecated-non-prototype

ld: ld.c
	$(CC) $(CFLAGS) -o $@ ld.c

test: ld
	python3 -I test/ldtest.py

clean:
	rm -f ld

.PHONY: test clean
