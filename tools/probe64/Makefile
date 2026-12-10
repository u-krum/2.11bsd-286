# Phase 0 probes: host x86_64-elf cross toolchain (brew) or clang fallback.
CROSS ?= x86_64-elf-
CC = $(CROSS)gcc
LD = $(CROSS)ld
OBJCOPY = $(CROSS)objcopy
CFLAGS = -std=gnu11 -ffreestanding -fno-stack-protector -fno-pie -no-pie -mno-red-zone -mno-sse -mno-mmx -O2 -w -Wall -ffunction-sections -fdata-sections
LDFLAGS = -T link.ld --gc-sections -z norelro

all: probe.elf

probe.elf: boot.o probe.o
	$(LD) $(LDFLAGS) -o $@ $^
	$(OBJCOPY) --only-keep-debug $@ probe.debug 2>/dev/null || true

boot.o: boot.S
	$(CC) $(CFLAGS) -c $< -o $@

probe.o: probe.c
	$(CC) $(CFLAGS) -c $< -o $@

# 16MB raw disk: sector0 = 'BSDPROBE' marker, rest zero.
hd.raw:
	python3 -c "img=bytearray(16*1024*1024); img[0:8]=b'BSDPROBE'; img[8]=0x42; img[510]=0x55; img[511]=0xAA; open('hd.raw','wb').write(img); print('hd.raw written')"

# GRUB rescue ISO (QEMU -kernel cannot load ELF64 Multiboot2)
probe.iso: probe.elf
	@mkdir -p iso/boot/grub
	@cp probe.elf iso/boot/
	@printf 'set timeout=0\nset default=0\nmenuentry "probe" {\n multiboot2 /boot/probe.elf\n boot\n}\n' > iso/boot/grub/grub.cfg
	i686-elf-grub-mkrescue -o probe.iso iso >/dev/null 2>&1 || i686-elf-grub-mkrescue -o probe.iso iso

# Run under q35+AHCI; serial to stdout, exit code encodes pass(42)
# QEMU isa-debug-exit: exit status = (value<<1)|1  -> value 21 => 43? use raw check in runner.
run: probe.elf hd.raw
	qemu-system-x86_64 -machine q35 -m 512M -kernel probe.elf \
	  -device ahci,id=sata0 -drive if=none,id=drv,format=raw,file=hd.raw \
	  -device ide-hd,drive=drv,bus=sata0.0 \
	  -display none -serial stdio -monitor unix:mon.sock,server,nowait \
	  -device isa-debug-exit,iobase=0x501,iosize=0x02
	@echo "qemu exit: $$?"

clean:
	rm -f *.o probe.elf probe.debug probe.iso hd.raw mon.sock serial.log

.PHONY: all run clean
