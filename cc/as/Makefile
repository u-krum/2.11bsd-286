# Host (cross) build of as, the 286 assembler.
#
# The assembler is K&R C with the declarations at the head of each block,
# so the 286 can build it with the port's own compiler later; the flags
# here are only what a modern host compiler needs to accept the dialect.
#
# CC=cc CFLAGS=... make		the assembler, ./as
# make test			the differential test against nasm

CC	= cc
CFLAGS	= -O2 -g -std=gnu89 -fwrapv -fsigned-char \
	  -Wno-parentheses -Wno-dangling-else -Wno-implicit-int \
	  -Wno-implicit-function-declaration -Wno-return-type -Wno-deprecated-non-prototype

OBJS	= as.o ins.o obj.o

as: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS)

$(OBJS): as.h

test: as
	python3 -I test/asmtest.py

clean:
	rm -f as $(OBJS)

.PHONY: test clean
