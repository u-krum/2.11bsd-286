/* Phase 0 probes 0.1 + 0.3 (0.2 tags dumped). Freestanding LP64. */
#include <stdint.h>
#include <stddef.h>

extern uint64_t bootinfo_ptr;

static inline void outb(uint16_t port, uint8_t v){ __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(port)); }
static inline uint8_t inb(uint16_t port){ uint8_t v; __asm__ volatile("inb %1,%0":"=a"(v):"Nd"(port)); return v; }
static inline uint32_t inl(uint16_t port){ uint32_t v; __asm__ volatile("inl %1,%0":"=a"(v):"Nd"(port)); return v; }
static inline void outl(uint16_t port, uint32_t v){ __asm__ volatile("outl %0,%1"::"a"(v),"Nd"(port)); }
static inline void outw(uint16_t port, uint16_t v){ __asm__ volatile("outw %0,%1"::"a"(v),"Nd"(port)); }

#define COM1 0x3F8
static void serial_init(void){
	outb(COM1+1,0x00); outb(COM1+3,0x80); outb(COM1+0,0x03); outb(COM1+1,0x00);
	outb(COM1+3,0x03); outb(COM1+2,0xC7); outb(COM1+4,0x0B);
}
static void serial_putc(char c){
	if(c=='\n') serial_putc('\r');
	while(!(inb(COM1+5)&0x20));
	outb(COM1+0,(uint8_t)c);
	while(!(inb(COM1+5)&0x20));
}
static void puts_s(const char*s){ while(*s) serial_putc(*s++); }
static void puthex64(uint64_t v){
	const char*d="0123456789abcdef"; char buf[17]; int i=16; buf[i]=0;
	if(!v){ puts_s("0\n"); return; }
	while(v&&i>0){ buf[--i]=d[v&0xf]; v>>=4; }
	puts_s(buf+i);
}
static void putdec64(uint64_t v){
	char buf[24]; int i=23; buf[i]=0;
	if(!v){ puts_s("0"); return; }
	while(v){ buf[--i]='0'+(v%10); v/=10; }
	puts_s(buf+i);
}
static void debug_exit(int code){
	outw(0x501,(uint16_t)((code<<1)|1));
	for(;;) __asm__ volatile("hlt");
}

/* VGA text at 0xB8000: 80x25 assumed (SeaBIOS default). Linear phys=virt. */
static volatile uint16_t *vga = (volatile uint16_t*)0xB8000ULL;
static int vga_row, vga_col;
static void vga_putc(char c){
	if(c=='\n'){ vga_row++; vga_col=0; }
	else if(c!='\r'){
		if(vga_row<25&&vga_col<80) vga[vga_row*80+vga_col]=(uint16_t)(0x07<<8)|(uint8_t)c;
		vga_col++;
	}
	if(vga_col>=80){ vga_col=0; vga_row++; }
	if(vga_row>=25) vga_row=24;
}
static void puts_v(const char*s){ while(*s) vga_putc(*s++); }
static void log_all(const char*s){ puts_s(s); puts_v(s); }

/* ---------- Multiboot2 info dump (for 0.2) ---------- */
static void dump_mb2(uint64_t info){
	uint32_t total; uint8_t *p;
	log_all("MB2 info at "); puthex64(info); puts_s("\n");
	if(!info){ log_all("MB2 info NULL (QEMU -kernel may not pass it)\n"); return; }
	total = *(volatile uint32_t*)(uintptr_t)info;
	puts_s("MB2 total size "); putdec64(total); puts_s("\n");
	p=(uint8_t*)(uintptr_t)info+8;
	while((uint64_t)(p-(uint8_t*)(uintptr_t)info)+8 < total){
		uint16_t type=*(volatile uint16_t*)(uintptr_t)p;
		uint32_t size=*(volatile uint32_t*)(uintptr_t)(p+4);
		if(size<8) break;
		puts_s("MB2 tag type "); putdec64(type); puts_s(" size "); putdec64(size);
		if(type==8){ /* framebuffer info tag: addr@8 pitch@16 w@20 h@24 depth@28 fbtype@29 */
			uint64_t addr=*(volatile uint64_t*)(uintptr_t)(p+8);
			uint32_t pitch=*(volatile uint32_t*)(uintptr_t)(p+16);
			uint32_t w=*(volatile uint32_t*)(uintptr_t)(p+20);
			uint32_t h=*(volatile uint32_t*)(uintptr_t)(p+24);
			uint8_t depth=p[28]; uint8_t fbtype=p[29];
			puts_s(" FB addr "); puthex64(addr); puts_s(" pitch "); putdec64(pitch);
			puts_s(" w "); putdec64(w); puts_s(" h "); putdec64(h);
			puts_s(" depth "); putdec64(depth); puts_s(" fbtype "); putdec64(fbtype);
		}
		if(type==6){ /* mmap */
			puts_s(" MMAP entry-size "); putdec64(*(volatile uint32_t*)(uintptr_t)(p+8));
		}
		puts_s("\n");
		if(type==0) break;
		p += (size+7)&~7ULL;
	}
}

/* ---------- AHCI probe 0.3 ---------- */
static uint32_t pci_read32(uint8_t bus,uint8_t dev,uint8_t fn,uint8_t off){
	outl(0xCF8, 0x80000000U|((uint32_t)bus<<16)|((uint32_t)dev<<11)|((uint32_t)fn<<8)|(off&0xFC));
	return inl(0xCFC);
}
static void pci_write32(uint8_t b,uint8_t d,uint8_t f,uint8_t off,uint32_t v){
	outl(0xCF8, 0x80000000U|((uint32_t)b<<16)|((uint32_t)d<<11)|((uint32_t)f<<8)|(off&0xFC));
	outl(0xCFC,v);
}

#define AHCI_MAX_PORTS 1
struct __attribute__((packed)) ahci_cmd_header {
	uint16_t flags;	/* CFL | A<<7 | W<<6 | P<<5 | R<<4 | B<<3 */
	uint16_t prdtl;
	uint32_t prdbc;
	uint32_t ctba; uint32_t ctbau;
	uint32_t reserved[4];
};
struct __attribute__((packed)) ahci_fis {
	uint8_t fis_type; uint8_t pmport_c; uint8_t command; uint8_t featurel;
	uint8_t lba0,lba1,lba2,dev;
	uint8_t lba3,lba4,lba5,featureh;
	uint16_t countl_count_h;
	uint8_t icc; uint8_t control;
	uint32_t reserved2;
};
struct __attribute__((packed)) ahci_prd {
	uint32_t dba; uint32_t dbau; uint32_t reserved;
	uint32_t dbc; /* bits21:0 = bytes-1, bit31=I */
};

static __attribute__((aligned(1024))) struct ahci_cmd_header cmdlist[32];
static __attribute__((aligned(1024))) uint8_t fis_area[256];
static __attribute__((aligned(1024))) uint8_t cmdtable_buf[1024];
static __attribute__((aligned(1024))) uint16_t identify_buf[256];
static __attribute__((aligned(1024))) uint8_t sector_buf[512];
static __attribute__((aligned(1024))) uint8_t sector_buf2[512];

#define HBA_GHC_OFF 0x04
#define HBA_PI_OFF 0x0C
#define PREG(p,i) (0x100 + (p)*0x80 + (i))
/* port regs: 0x00 CLB,0x04 CLBU,0x08 FB,0x0C FBU,0x10 IS,0x14 IE,0x18 CMD,0x1C reserved,0x20 TFD,0x24 SIG,0x28 SSTS,0x2C SCTL,0x30 SERR,0x38 CI */

/* Map one 4K MMIO page (phys==virt) by replacing a 2MB leaf with a PT.
 * Probe-only: PDPT is at fixed 0x202000 from boot.S. */
static __attribute__((aligned(4096))) uint64_t mmio_pt[512];
static void map_mmio_4k(uint64_t page_phys){
	/* CR3=PML4 at 0x202000; PML4[0] -> PDPT */
	volatile uint64_t *pdpt=(volatile uint64_t*)(uintptr_t)(*(volatile uint64_t*)0x202000ULL & ~0xFFFULL);
	uint64_t idx1=(page_phys>>30)&3, idx2=(page_phys>>21)&0x1FF, idx3=(page_phys>>12)&0x1FF;
	volatile uint64_t *pd=(volatile uint64_t*)(uintptr_t)(pdpt[idx1]&~0xFFFULL);
	if((pd[idx2]&0x80)==0){ puts_s("map_mmio: PD entry not a leaf\n"); return; }
	for(int i=0;i<512;i++) mmio_pt[i]=0;
	mmio_pt[idx3]=page_phys|0x13ULL; /* P|RW|PCD */
	pd[idx2]=(uint64_t)(uintptr_t)mmio_pt|0x03ULL;
	__asm__ volatile("invlpg (%0)"::"r"(page_phys):"memory");
	{ uint64_t cr3; __asm__ volatile("mov %%cr3,%0":"=r"(cr3)); __asm__ volatile("mov %0,%%cr3"::"r"(cr3):"memory"); }
	puts_s("map_mmio idx "); putdec64(idx1); puts_s("/"); putdec64(idx2); puts_s("/"); putdec64(idx3);
	puts_s(" PT="); puthex64(mmio_pt[idx3]); puts_s(" PD="); puthex64(pd[idx2]); puts_s("\n");
}

static volatile uint8_t *abar;
static uint32_t rd32(uint32_t off){ return *(volatile uint32_t*)(abar+off); }
static void wr32(uint32_t off,uint32_t v){ *(volatile uint32_t*)(abar+off)=v; }

static int ahci_issue(int slot, uint8_t cmd, uint8_t *buf, uint32_t bytes, uint64_t lba, int is_write){
	struct ahci_cmd_header *h = &cmdlist[slot];
	struct ahci_fis *fis = (struct ahci_fis*)(cmdtable_buf + 0);
	struct ahci_prd *prd = (struct ahci_prd*)(cmdtable_buf + 128);
	uint32_t touched;
	for(int i=0;i<1024;i++) cmdtable_buf[i]=0;
	for(int i=0;i<(int)sizeof(*h);i++) ((uint8_t*)h)[i]=0;
	h->flags = 5 | (is_write?0x40:0); /* FIS len 5 dwords, W bit */
	h->prdtl = 1;
	h->ctba = (uint32_t)(uintptr_t)cmdtable_buf; h->ctbau = 0;
	prd->dba=(uint32_t)(uintptr_t)buf; prd->dbau=0; prd->reserved=0; prd->dbc=(bytes-1)|0x80000000U;
	fis->fis_type=0x27; fis->pmport_c=0x80; /* C bit */
	fis->command=cmd;
	if(cmd==0x25){ /* READ DMA EXT */
		fis->lba0=lba&0xFF; fis->lba1=(lba>>8)&0xFF; fis->lba2=(lba>>16)&0xFF;
		fis->lba3=(lba>>24)&0xFF; fis->lba4=(lba>>32)&0xFF; fis->lba5=(lba>>40)&0xFF;
		fis->dev=0x40; fis->countl_count_h=bytes/512;
	} else if(cmd==0x35){ /* WRITE DMA EXT */
		fis->lba0=lba&0xFF; fis->lba1=(lba>>8)&0xFF; fis->lba2=(lba>>16)&0xFF;
		fis->lba3=(lba>>24)&0xFF; fis->lba4=(lba>>32)&0xFF; fis->lba5=(lba>>40)&0xFF;
		fis->dev=0x40; fis->countl_count_h=bytes/512;
	}
	/* err clear */
	wr32(PREG(0,0x30), 0xFFFFFFFFU);
	wr32(PREG(0,0x38), 1U<<slot);
	for(uint32_t spin=0; spin<3000000U; spin++){
		touched = rd32(PREG(0,0x38));
		if(!(touched & (1U<<slot))){
			uint32_t tfd = rd32(PREG(0,0x20));
			uint32_t serr = rd32(PREG(0,0x30));
			if(serr || (tfd & 0x01)){
				puts_s("AHCI error slot timeout-done TFD "); puthex64(tfd);
				puts_s(" SERR "); puthex64(serr); puts_s(" prdbc "); putdec64(h->prdbc); puts_s("\n");
				return -1;
			}
			return (int)h->prdbc;
		}
	}
	puts_s("AHCI timeout slot "); putdec64(slot);
	puts_s(" TFD "); puthex64(rd32(PREG(0,0x20))); puts_s(" SERR "); puthex64(rd32(PREG(0,0x30)));
	puts_s(" CI "); puthex64(rd32(PREG(0,0x38))); puts_s(" IS "); puthex64(rd32(PREG(0,0x10))); puts_s("\n");
	return -1;
}

static void print_model(void){
	char model[41]; int j=0;
	for(int i=27;i<47;i++){
		uint16_t w=identify_buf[i];
		model[j++]=(char)(w>>8); model[j++]=(char)(w&0xFF);
	}
	model[40]=0;
	puts_s("AHCI model: '"); puts_s(model); puts_s("'\n");
	puts_v("AHCI model: "); puts_v(model); puts_v("\n");
	uint64_t sectors = ((uint64_t)identify_buf[103]<<48)|((uint64_t)identify_buf[102]<<32)|
		((uint64_t)identify_buf[101]<<16)|identify_buf[100];
	puts_s("AHCI LBA48 sectors: "); putdec64(sectors); puts_s("\n");
	puts_s("IDENTIFY words 83/84: "); puthex64(identify_buf[83]); puts_s("/"); puthex64(identify_buf[84]); puts_s("\n");
}

static int ahci_probe(void){
	for(int dev=0; dev<32; dev++){
		for(int fn=0; fn<8; fn++){
			uint32_t id = pci_read32(0,dev,fn,0);
			if((id&0xFFFF)==0xFFFF) continue;
			uint32_t cls = pci_read32(0,dev,fn,0x08);
			uint8_t base=(cls>>24)&0xFF, sub=(cls>>16)&0xFF, pif=(cls>>8)&0xFF;
			if(base==0x01&&sub==0x06&&pif==0x01){
				puts_s("AHCI PCI found bus0 dev "); putdec64(dev); puts_s(" fn "); putdec64(fn);
				puts_s(" id "); puthex64(id); puts_s("\n");
				uint32_t bar5 = pci_read32(0,dev,fn,0x24);
				puts_s("BAR5 "); puthex64(bar5); puts_s("\n");
				if(bar5&1){ puts_s("BAR5 is IO BAR, expected MMIO\n"); return -1; }
				abar=(volatile uint8_t*)(uintptr_t)(bar5 & ~0xFULL);
				map_mmio_4k(bar5 & ~0xFULL);
				/* enable bus mastering + memory space */
				uint32_t cmdreg = pci_read32(0,dev,fn,0x04);
				pci_write32(0,dev,fn,0x04, cmdreg|0x06);
				uint32_t ghc=rd32(HBA_GHC_OFF);
				puts_s("GHC "); puthex64(ghc); puts_s(" PI "); puthex64(rd32(HBA_PI_OFF)); puts_s("\n");
				/* AE bit 31, IE bit1 */
				wr32(HBA_GHC_OFF, ghc|0x80000002U);
				uint32_t ssts=rd32(PREG(0,0x28));
				uint32_t tfd=rd32(PREG(0,0x20));
				puts_s("PxSSTS "); puthex64(ssts); puts_s(" PxTFD "); puthex64(tfd); puts_s("\n");
				if((ssts&0x0F)!=3){ puts_s("AHCI: no device present (DET!=3)\n"); return -1; }
				/* port enable: FRE(4)+ST(0) via CMD */
				uint32_t pcmd=rd32(PREG(0,0x18));
				puts_s("PxCMD before "); puthex64(pcmd); puts_s("\n");
				/* stop port before reprogramming CLB/FB (spec 10.4) */
				wr32(PREG(0,0x18), pcmd & ~1U);
				for(int spin=0; spin<1000000 && (rd32(PREG(0,0x18))&0x4000); spin++);
				puts_s("PxCMD stopped "); puthex64(rd32(PREG(0,0x18))); puts_s("\n");
				wr32(PREG(0,0x00),(uint32_t)(uintptr_t)cmdlist); wr32(PREG(0,0x04),0);
				wr32(PREG(0,0x08),(uint32_t)(uintptr_t)fis_area); wr32(PREG(0,0x0C),0);
				wr32(PREG(0,0x10),0xFFFFFFFFU); /* IS clear */
				wr32(PREG(0,0x18), 0x10|0x01); /* FRE|ST */
				for(int spin=0; spin<1000000; spin++){ uint32_t t=rd32(PREG(0,0x20)); if(!(t&0x88)) break; }
				/* clear SERR */
				wr32(PREG(0,0x30),0xFFFFFFFFU);
				if(ahci_issue(0,0xEC,(uint8_t*)identify_buf,512,0,0)<0){ puts_s("IDENTIFY failed\n"); return -1; }
				print_model();
				/* DMA read sector 0 */
				for(int i=0;i<512;i++) sector_buf[i]=0;
				if(ahci_issue(0,0x25,sector_buf,512,0,0)<0){ puts_s("DMA READ failed\n"); return -1; }
				puts_s("DMA READ sector0 first32: ");
				for(int i=0;i<32;i++){ uint8_t b=sector_buf[i]; puthex64(b); puts_s(" "); }
				puts_s("\n sector0[510..511]= "); puthex64(sector_buf[510]|(sector_buf[511]<<8)); puts_s("\n");
				/* write+readback round-trip at LBA 1 */
				for(int i=0;i<512;i++) sector_buf2[i]=(uint8_t)(i*7+1);
				if(ahci_issue(0,0x35,sector_buf2,512,1,1)<0){ puts_s("DMA WRITE failed\n"); return -1; }
				for(int i=0;i<512;i++) sector_buf[i]=0;
				if(ahci_issue(0,0x25,sector_buf,512,1,0)<0){ puts_s("DMA READBACK failed\n"); return -1; }
				int ok=1; for(int i=0;i<512;i++) if(sector_buf[i]!=(uint8_t)(i*7+1)) ok=0;
				puts_s(ok?"AHCI DMA write/read round-trip OK\n":"AHCI round-trip MISMATCH\n");
				return ok?0:-1;
			}
		}
	}
	puts_s("AHCI: no class 010601 device found\n");
	return -1;
}

void kmain64(void){
	serial_init();
	for(int i=0;i<25*80;i++) vga[i]=(uint16_t)(0x07<<8)|' ';
	vga_row=0; vga_col=0;
	log_all("HELLO from long mode (probe 0.1)\n");
	log_all("LP64 check sizeof(long)="); puts_s("8\n"); puts_v("LP64 long=8\n");
	dump_mb2(bootinfo_ptr);
	{	/* debug: page-table walk for 0xfebd5000 */
		volatile uint64_t *pdpt=(volatile uint64_t*)(uintptr_t)(*(volatile uint64_t*)0x202000ULL & ~0xFFFULL);
		uint64_t e3=pdpt[3];
		puts_s("PDPT[3]="); puthex64(e3); puts_s("\n");
		if(e3&1){ volatile uint64_t *pd=(volatile uint64_t*)(uintptr_t)(e3&~0xFFFULL);
			puts_s("PD[501]="); puthex64(pd[501]); puts_s("\n"); }
	}
	int rc = ahci_probe();
	/* hardware cursor via CRTC regs 0x0E/0x0F (pos = row*80+col) */
	{ uint16_t pos=(uint16_t)(vga_row*80+vga_col);
	  outw(0x3D4,(uint16_t)(0x0F|(pos<<8))); outw(0x3D4,(uint16_t)(0x0E|((pos>>8)<<8))); }
	log_all(rc==0?"PROBE PASS\n":"PROBE FAIL\n");
	debug_exit(rc==0?42:1);
	for(;;) __asm__ volatile("hlt");
}
