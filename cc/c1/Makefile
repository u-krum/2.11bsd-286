# Host (cross) build of c1, the code generator of the 2.11BSD C compiler.
#
# Same dialect flags as ../c0/Makefile, which says what each is for.
# The code tables come from optable through cvopt, as upstream; upstream
# then compiled them with -S and edited .data to .text so the tables sat
# in the PDP-11's text space, which the host has no need of.

CC	= cc
CFLAGS	= -O2 -g -std=gnu89 -DCCHOST -fwrapv -fsigned-char -fcommon \
	  -Wno-implicit-int -Wno-implicit-function-declaration \
	  -Wno-return-mismatch -Wno-return-type -Wno-deprecated-non-prototype \
	  -Wno-parentheses -Wno-dangling-else -Wno-tentative-definition-array \
	  -Wno-constant-conversion -Wno-comment

OBJS	= c10.o c11.o c12.o c13.o table.o host.o

c1: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS)

$(OBJS): c1.h host.h

# The 286 tests: compiled with c0 and c1, run in QEMU, and compared with
# what the same programs did on a PDP-11 (../tests286).  The PDP-11
# c1's own test, against /lib/c1's output, is at the c1-pdp11 tag.
test: c1 ../c0/c0
	../tests286/run.sh

../c0/c0:
	$(MAKE) -C ../c0

table.c: optable cvopt
	./cvopt optable table.c

cvopt: cvopt.c
	$(CC) $(CFLAGS) -o $@ cvopt.c

clean:
	rm -f c1 cvopt table.c $(OBJS)

.PHONY: clean test
