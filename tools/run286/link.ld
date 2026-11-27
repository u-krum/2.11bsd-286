/*
 * run286: code and data each start at offset 0 of their own segment,
 * so their addresses overlap and the link needs --no-check-sections.
 * The data is placed at load address 0x10000 only so objcopy can
 * separate it; the boot sector loads it to DATASEG:0.  BSS follows the
 * data and is zero because the boot sector zeroes the segment.
 */
OUTPUT_FORMAT("elf32-i386")
ENTRY(_start)
SECTIONS
{
	.text 0 : AT(0) { rt.o(.text) *(.text) }
	.data 0 : AT(0x10000) { *(.data) }
	.bss : { *(.bss) *(COMMON) }
	/DISCARD/ : { *(.comment) *(.note*) }
}
