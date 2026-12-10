OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)
ENTRY(_start)
SECTIONS {
	. = 0x200000;
	.multiboot2 : { KEEP(*(.multiboot2)) }
	.text : {
		KEEP(*(.text.boot))
		*(.text .text.*)
	}
	.rodata : { *(.rodata .rodata.*) }
	.data : { *(.data .data.*) }
	.bss : { *(.bss .bss.*) *(COMMON) }
	. = ALIGN(4096);
	_end = .;
}
