# Host (cross) build of cpp, 2.11BSD's C preprocessor.
#
# The sources are 2.11BSD's lib/cpp, imported verbatim except for three
# things the host needs and the PDP-11 did not:
#
#   cpy.y	the grammar's action marker "={...}" is not accepted by a
#		modern yacc; it is written "{...}", and %term and %binary
#		are spelled %token and %left.  cpy.c is generated from it
#		and kept here, as c1 keeps its table.c from cvopt.
#   cpp.c	"STATIC FILE *fout = stdout;" and "-1 / 0" style constants
#		do not initialise on the host, so fout is set in main.
#		the WARN marker is 0xFE; on a host with signed char its
#		use as a table index is undefined, so it is cast to
#		unsigned char before indexing the tables.
#		the side buffer is enlarged on the host, whose stdio.h
#		uses BUFSIZ 8192 as the reserve for refilling.
#		pperror and friends declare their arguments pointer-sized;
#		as K&R functions they truncated %s arguments on a 64-bit
#		host.
#   CFLAGS	-Wno-int-conversion: pperror is called with fewer, and
#		differently typed, arguments than its K&R definition names,
#		which a modern compiler rejects and 2.11BSD's cpp never
#		minded.  It reaches fprintf, which ignores the extras.
#
# Our own compiler will accept the sources as they were.

CC	= cc
CFLAGS	= -O2 -g -std=gnu89 -Dunix=1 -DFLEXNAMES \
	  -Wno-comment -Wno-deprecated-non-prototype -Wno-implicit-int \
	  -Wno-implicit-function-declaration -Wno-return-type \
	  -Wno-parentheses -Wno-int-conversion -Wno-empty-body \
	  -Wno-extra-tokens

OBJS	= cpp.o cpy.o

cpp: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS)

cpp.o: cpp.c
	$(CC) $(CFLAGS) -c -o $@ cpp.c

cpy.o: cpy.c
	$(CC) $(CFLAGS) -c -o $@ cpy.c

# cpy.c is generated and committed; regenerate it with this.
cpy.c: cpy.y
	yacc -o cpy.c cpy.y

test: cpp
	python3 -I test/cpptest.py

clean:
	rm -f cpp $(OBJS)

.PHONY: test clean
