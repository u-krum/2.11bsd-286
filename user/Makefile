# The programs on the boot test's root file system, built with the port's
# own compiler, assembler and linker as 0411 executables (ld -f aout).

ROOT = ..
CPP = $(ROOT)/cc/cpp/cpp
C0 = $(ROOT)/cc/c0/c0
C1 = $(ROOT)/cc/c1/c1
AS = $(ROOT)/cc/as/as
LD = $(ROOT)/cc/ld/ld
B = build
LIBOBJ = $(B)/sys.o $(B)/long.o
PROGS = $(B)/init $(B)/hello $(B)/systest

all: $(PROGS) proto.build

$(B):
	@mkdir -p $@

$(B)/%.o: %.c | $(B)
	$(CPP) -P $< $(B)/$*.i
	$(C0) $(B)/$*.i $(B)/$*.1 $(B)/$*.2
	$(C1) $(B)/$*.1 $(B)/$*.2 $(B)/$*.s
	$(AS) -o $@ $(B)/$*.s

$(B)/%.o: %.s | $(B)
	$(AS) -o $@ $<

$(B)/long.o: $(ROOT)/cc/lib286/long.s | $(B)
	$(AS) -o $@ $<

$(B)/%: $(B)/crt0.o $(B)/%.o $(LIBOBJ)
	$(LD) -f aout -e _start -o $@ $(B)/crt0.o $(B)/$*.o $(LIBOBJ)

proto.build: proto $(PROGS)
	sed 's|@B@|$(abspath $(B))|' proto > $@

clean:
	rm -rf $(B) proto.build

.PHONY: all clean
.PRECIOUS: $(B)/%.o
