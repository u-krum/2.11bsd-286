/*
 * amd64 kernel skeleton entry (Phase 2 start): COM1 + debugcon early
 * output before any IDT exists (the ia16 cons.c out() 0xE9 precedent),
 * the version banner, and Multiboot2 memory sizing. The real
 * startup()/main() arrive with the Phase 2/Phase 4 kernel proper;
 * this file proves locore.S -> C data flow (bootinfo via rbx) and
 * the memory map parse the coremap seeding will use.
 */
#include <stdint.h>

extern uint64_t bootinfo_ptr;

static inline void outb(uint16_t port, uint8_t v){ __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(port)); }
static inline uint8_t inb(uint16_t port){ uint8_t v; __asm__ volatile("inb %1,%0":"=a"(v):"Nd"(port)); return v; }

#define COM1 0x3F8
static void early_serial_init(void){
	outb(COM1+1,0x00); outb(COM1+3,0x80); outb(COM1+0,0x03); outb(COM1+1,0x00);
	outb(COM1+3,0x03); outb(COM1+2,0xC7); outb(COM1+4,0x0B);
}
static void early_putc(char c){
	if(c=='\n') early_putc('\r');
	while(!(inb(COM1+5)&0x20));
	outb(COM1+0,(uint8_t)c);
	while(!(inb(COM1+5)&0x20));
	outb(0xE9,(uint8_t)c);	/* debugcon mirror */
}
static void early_puts(const char*s){ while(*s) early_putc(*s++); }
static void early_putdec(uint64_t v){
	char buf[24]; int i=23; buf[i]=0;
	if(!v){ early_putc('0'); return; }
	while(v){ buf[--i]='0'+(v%10); v/=10; }
	early_puts(buf+i);
}
static void early_puthex(uint64_t v){
	const char*d="0123456789abcdef"; char buf[17]; int i=16; buf[i]=0;
	if(!v){ early_putc('0'); return; }
	while(v&&i>0){ buf[--i]=d[v&0xf]; v>>=4; }
	early_puts(buf+i);
}

void bsd_main64(uint64_t info){
	volatile uint16_t *vga=(volatile uint16_t*)0xB8000ULL;
	uint64_t maxaddr=0; int regions=0;
	early_serial_init();
	early_puts("2.11BSD amd64 kernel (Phase 2 skeleton)\n");
	early_puts("bootinfo at 0x"); early_puthex(info); early_puts("\n");
	/* Multiboot2 memory map (tag type 6): find the top usable byte. */
	if(info){
		uint32_t total=*(volatile uint32_t*)(uintptr_t)info;
		uint8_t *p=(uint8_t*)(uintptr_t)info+8;
		while((uint64_t)(p-(uint8_t*)(uintptr_t)info)+8 < total){
			uint16_t type=*(volatile uint16_t*)(uintptr_t)p;
			uint32_t size=*(volatile uint32_t*)(uintptr_t)(p+4);
			if(size<8) break;
			if(type==6){
				uint32_t esize=*(volatile uint32_t*)(uintptr_t)(p+8);
				uint8_t *e=p+16;
				while(e < p+size){
					uint64_t base=*(volatile uint64_t*)(uintptr_t)e;
					uint64_t len=*(volatile uint64_t*)(uintptr_t)(e+8);
					uint32_t typ=*(volatile uint32_t*)(uintptr_t)(e+16);
					if(typ==1 && base+len>maxaddr) maxaddr=base+len;
					regions++;
					e += esize;
				}
			}
			if(type==0) break;
			p += (size+7)&~7ULL;
		}
	}
	early_puts("mmap regions "); early_putdec(regions);
	early_puts(", top usable 0x"); early_puthex(maxaddr);
	early_puts(" ("); early_putdec(maxaddr>>20); early_puts(" MB)\n");
	for(int i=0;i<2000;i++) vga[i]=(uint16_t)(0x07<<8)|' ';
	{ const char *msg="2.11BSD amd64: long mode, COM1+debugcon up";
	  for(int i=0;msg[i];i++) vga[i]=(uint16_t)(0x07<<8)|(uint8_t)msg[i]; }
	early_puts(" reaches bsd_main64; halting (skeleton).\n");
	for(;;) __asm__ volatile("hlt");
}
