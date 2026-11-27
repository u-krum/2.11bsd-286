# Host (cross) build of c0, the first pass of the 2.11BSD C compiler.
#
# c0 is K&R C written for a 16-bit machine.  CCHOST selects host.h, which
# keeps target-width arithmetic and stdarg varargs; the flags below let a
# modern compiler accept the old dialect without changing its meaning:
#
#   -fwrapv       signed overflow wraps, as it does on the target
#   -fsigned-char char is signed, as it is on the PDP-11 and the 286
#   -fcommon      c0.h defines its globals in every file that includes it
#
# The -Wno-* flags silence diagnostics that are about the dialect (implicit
# int, missing returns), not about behaviour.  -Wno-constant-conversion is
# for cvtab in c05.c, whose entries overflow a signed char on every machine
# alike and are only ever used through &017.  Anything else still warns.

CC	= cc
CFLAGS	= -O2 -g -std=gnu89 -DCCHOST -fwrapv -fsigned-char -fcommon \
	  -Wno-implicit-int -Wno-implicit-function-declaration \
	  -Wno-return-mismatch -Wno-return-type -Wno-deprecated-non-prototype \
	  -Wno-parentheses -Wno-dangling-else -Wno-tentative-definition-array \
	  -Wno-constant-conversion

OBJS	= c00.o c01.o c02.o c03.o c04.o c05.o host.o

c0: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS)

$(OBJS): c0.h host.h

test: c0
	./tests/fold.sh ./c0

clean:
	rm -f c0 $(OBJS)

.PHONY: clean test
