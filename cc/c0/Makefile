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

SRCS	= c00.c c01.c c02.c c03.c c04.c c05.c host.c
OBJS	= $(SRCS:.c=.o)

# c0 is the 286 compiler (docs/ABI.md).  c0-pdp11 is the same source
# built for the PDP-11, whose output tools/c0compare.py checks against
# the PDP-11's own c0; it is built from objects in pdp11/.
all: c0 c0-pdp11

c0: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS)

c0-pdp11: $(SRCS:%.c=pdp11/%.o)
	$(CC) $(CFLAGS) -o $@ $(SRCS:%.c=pdp11/%.o)

pdp11/%.o: %.c c0.h host.h
	@mkdir -p pdp11
	$(CC) $(CFLAGS) -DTARGET_PDP11 -c $< -o $@

$(OBJS): c0.h host.h

test: c0 c0-pdp11
	./tests/fold.sh ./c0
	./tests/fold.sh ./c0-pdp11

clean:
	rm -rf c0 c0-pdp11 $(OBJS) pdp11

.PHONY: all clean test
