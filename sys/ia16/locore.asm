; locore.asm - the 286 kernel's assembly: entry, the u area, the trap
; stubs, the context switch, the way into user mode, and the few
; instructions C cannot write. What the PDP-11 port had in pdp/mch_*.s.
;
; Everything here is in code segment 0, which the loader enters and which
; every trap gate names. The C calling convention is docs/ABI.md's: the
; arguments at [sp+2] on entry, ax (and dx) the result, si, di and bp kept.

#ifdef I8086
	cpu	8086
#else
	cpu	286
#endif
	bits	16

USIZE_BYTES	equ	5120		; USIZE clicks (machparam.h)
U_XCALL		equ	1024		; machine.h
U_XCALLSIZE	equ	514		; machine.h: depth and 64 frames
U_KSTACK	equ	1600
USEL_CODE	equ	0x0b		; machine.h
USEL_DATA	equ	0x13
LOADER_GDT	equ	0x08		; the loader's alias of its own GDT

	section	.text

	global	_start
	extern	_bsd_main

; The loader enters with interrupts off, DS, ES and SS the data segment,
; and BX:DL the data segment's physical base.
_start:
	cli
	cld
	; Segment 0's offset 0 is reached again only by a jump through a
	; null pointer: say so, with where the stack was, and stop.
	cmp	word [started],0
	jne	.again
	inc	word [started]
	mov	[_kdata_lo],bx
	mov	[_kdata_hi],dl
	mov	sp,_kstack_top
	call	_bsd_main
	; main() returns only in process 1, made by newproc() with its
	; icode at user address 0 (init_main.c): go there in ring 3, as
	; pdp/mch_start.s's rtt to user mode at 0.
	cli
#ifdef I8086
	mov	ax,[_user_ds]
	mov	ss,ax
	xor	ax,ax
	mov	sp,ax			; the top of its 64K
	mov	ax,0x0200
	push	ax			; flags: interrupts on
	mov	ax,[_user_cs]
	push	ax			; cs
	xor	ax,ax
	push	ax			; ip
	mov	ax,[_user_ds]
	mov	ds,ax
	mov	es,ax
#else
	push	word USEL_DATA		; ss
	push	word 0			; sp: the top of its 64K
	push	word 0x0200		; flags: interrupts on
	push	word USEL_CODE		; cs
	push	word 0			; ip
	mov	ax,USEL_DATA
	mov	ds,ax
	mov	es,ax
#endif
	iret
.again:
	mov	ax,seg _u
	mov	ds,ax
	mov	es,ax
	mov	ss,ax
	mov	ax,sp
	push	ax
	extern	_jumpzero
	call	_jumpzero
	jmp	_cpu_halt

; ---------------------------------------------------------------- traps
#ifdef I8086

%macro	REALVEC 2
	global	%1
%1:
	push	ax
	push	bx
	mov	ax,%2
	xor	bx,bx
	push	ax
	push	bx
	jmp	isr_common
%endmacro

	REALVEC	_vec0,0
	REALVEC	_vec1,1
	REALVEC	_vec2,2
	REALVEC	_vec3,3
	REALVEC	_vec4,4
	REALVEC	_vec5,5
	REALVEC	_vec6,6
	REALVEC	_vec7,7
	REALVEC	_vec8,8
	REALVEC	_vec9,9
	REALVEC	_vec10,10
	REALVEC	_vec11,11
	REALVEC	_vec12,12
	REALVEC	_vec13,13
	REALVEC	_vec14,14
	REALVEC	_vec15,15
	REALVEC	_vec16,16
	REALVEC	_vecirq0,0x20
	REALVEC	_vecirq1,0x21
	REALVEC	_vecirq2,0x22
	REALVEC	_vecirq3,0x23
	REALVEC	_vecirq4,0x24
	REALVEC	_vecirq5,0x25
	REALVEC	_vecirq6,0x26
	REALVEC	_vecirq7,0x27
	REALVEC	_vecirq8,0x28
	REALVEC	_vecirq9,0x29
	REALVEC	_vecirq10,0x2a
	REALVEC	_vecirq11,0x2b
	REALVEC	_vecirq12,0x2c
	REALVEC	_vecirq13,0x2d
	REALVEC	_vecirq14,0x2e
	REALVEC	_vecirq15,0x2f
	REALVEC	_vecsys,0x80
	REALVEC	_vecbad,0xff

	extern	_user_cs, _user_ds
isr_common:
	push	cx
	push	dx
	push	ds
	push	es
	push	si
	push	di
	push	bp
	mov	dx,sp
	mov	cx,ss
	mov	ax,seg _u
	mov	es,ax
	mov	[es:_isr_oldsp],dx
	mov	[es:_isr_oldss],cx
	mov	ds,cx
	mov	si,dx
	mov	di,_isr_save
	mov	cx,14
	cld
	rep	movsw
	mov	ax,seg _u
	mov	ds,ax
	mov	es,ax
	mov	ax,[_isr_oldsp]
	add	ax,28
	mov	[_isr_usersp],ax
	mov	ax,[_isr_oldss]
	mov	[_isr_userss],ax
	mov	ax,[_isr_save+24]
	cmp	ax,[_user_cs]
	je	.user_stack
	cmp	ax,[_user_cs+2]
	je	.user_stack
	cmp	ax,[_user_cs+4]
	je	.user_stack
	cmp	ax,[_user_cs+6]
	je	.user_stack
	jmp	.kernel_stack
.user_stack:
	mov	ax,ds
	mov	ss,ax
	mov	sp,_kstack_top
	jmp	.build_frame
.kernel_stack:
	mov	ss,[_isr_userss]
	mov	sp,[_isr_oldsp]
	add	sp,28
.build_frame:
	push	word [_isr_userss]
	push	word [_isr_usersp]
	push	word [_isr_save+26]
	push	word [_isr_save+24]
	push	word [_isr_save+22]
	push	word [_isr_save+14]
	push	word [_isr_save+16]
	push	word [_isr_save+20]
	push	word [_isr_save+18]
	push	word [_isr_save+12]
	push	word [_isr_save+10]
	push	word [_isr_save+8]
	push	word [_isr_save+6]
	push	word [_isr_save+4]
	push	word [_isr_save+2]
	push	word [_isr_save]
	extern	_trap
	mov	ax,sp
	push	ax
	call	_trap
	add	sp,2
	; Rebuild the interrupt return on the stack that was interrupted.
	; trap() may come back with interrupts on (a system call's spl0());
	; one taken below, on the user's stack with the kernel's CS, would
	; look like the kernel's own and run trap() on that stack.  The
	; iret puts the frame's flags back.
	cli
	mov	bx,sp
	mov	di,[bx+30]
	mov	ax,[bx+28]
	mov	ss,di
	mov	sp,ax
	push	word [bx+26]
	push	word [bx+24]
	push	word [bx+22]
	push	word [bx+16]
	push	word [bx+14]
	push	word [bx+12]
	push	word [bx+10]
	push	word [bx+8]
	push	word [bx+6]
	push	word [bx+4]
	push	word [bx+2]
	push	word [bx]
isr_iret:
	pop	bp
	pop	di
	pop	si
	pop	es
	pop	ds
	pop	dx
	pop	cx
	pop	bx
	pop	ax
	iret
#else
;
; Every vector pushes an error code (0 where the processor pushes none)
; and its number, and joins isr_common, which saves the registers below
; them and calls trap(frame) with DS and ES the kernel's. The frame is
; machine.h's FRAME_* and reg.h's R*: bp di si es ds dx cx bx ax, vector,
; error, ip cs flags, and sp ss from ring 3.

	global	_vec0, _vec1, _vec2, _vec3, _vec4, _vec5, _vec6, _vec7
	global	_vec8, _vec9, _vec10, _vec11, _vec12, _vec13, _vec14
	global	_vec15, _vec16, _vecirq0, _vecirq1, _vecirq2, _vecirq3
	global	_vecirq4, _vecirq5, _vecirq6, _vecirq7, _vecirq8, _vecirq9
	global	_vecirq10, _vecirq11, _vecirq12, _vecirq13, _vecirq14
	global	_vecirq15, _vecsys, _vecbad
	extern	_trap

_vec0:	push	word 0
	push	word 0
	jmp	isr_common
_vec1:	push	word 0
	push	word 1
	jmp	isr_common
_vec2:	push	word 0
	push	word 2
	jmp	isr_common
_vec3:	push	word 0
	push	word 3
	jmp	isr_common
_vec4:	push	word 0
	push	word 4
	jmp	isr_common
_vec5:	push	word 0
	push	word 5
	jmp	isr_common
_vec6:	push	word 0
	push	word 6
	jmp	isr_common
_vec7:	push	word 0
	push	word 7
	jmp	isr_common
_vec8:	push	word 8			; double fault: the error code is there
	jmp	isr_common
_vec9:	push	word 0
	push	word 9
	jmp	isr_common
_vec10:	push	word 10
	jmp	isr_common
_vec11:	push	word 11
	jmp	isr_common
_vec12:	push	word 12
	jmp	isr_common
_vec13:	push	word 13
	jmp	isr_common
_vec14:	push	word 0
	push	word 14
	jmp	isr_common
_vec15:	push	word 0
	push	word 15
	jmp	isr_common
_vec16:	push	word 0
	push	word 16
	jmp	isr_common
_vecirq0:	push	word 0
	push	word 0x20
	jmp	isr_common
_vecirq1:	push	word 0
	push	word 0x21
	jmp	isr_common
_vecirq2:	push	word 0
	push	word 0x22
	jmp	isr_common
_vecirq3:	push	word 0
	push	word 0x23
	jmp	isr_common
_vecirq4:	push	word 0
	push	word 0x24
	jmp	isr_common
_vecirq5:	push	word 0
	push	word 0x25
	jmp	isr_common
_vecirq6:	push	word 0
	push	word 0x26
	jmp	isr_common
_vecirq7:	push	word 0
	push	word 0x27
	jmp	isr_common
_vecirq8:	push	word 0
	push	word 0x28
	jmp	isr_common
_vecirq9:	push	word 0
	push	word 0x29
	jmp	isr_common
_vecirq10:	push	word 0
	push	word 0x2a
	jmp	isr_common
_vecirq11:	push	word 0
	push	word 0x2b
	jmp	isr_common
_vecirq12:	push	word 0
	push	word 0x2c
	jmp	isr_common
_vecirq13:	push	word 0
	push	word 0x2d
	jmp	isr_common
_vecirq14:	push	word 0
	push	word 0x2e
	jmp	isr_common
_vecirq15:	push	word 0
	push	word 0x2f
	jmp	isr_common
_vecsys:	push	word 0
	push	word 0x80
	jmp	isr_common
_vecbad:	push	word 0
	push	word 0xff
	jmp	isr_common

isr_common:
	push	ax
	push	bx
	push	cx
	push	dx
	push	ds
	push	es
	push	si
	push	di
	push	bp
	mov	ax,seg _u
	mov	ds,ax
	mov	es,ax
	cld
	mov	ax,sp
	push	ax
	call	_trap
	add	sp,2
	pop	bp
	pop	di
	pop	si
	pop	es
	pop	ds
	pop	dx
	pop	cx
	pop	bx
	pop	ax
	add	sp,4
	iret
#endif

; ---------------------------------------------------------------- labels
;
; setjmp(env) and longjmp(addr, env), the PDP-11's save and resume.
; label_t (sys/h/types.h) is eleven words:
;
;	0 bp  1 sp  2 ip  3 si  4 di  5 cs  6 cross-call depth
;	7..10 the shadow frame at depth - 1
;
; CS because the code that called setjmp may be in any segment, and the
; depth because the stubs ld generates for a call between segments keep
; their return addresses in a shadow stack in the u area (docs/OBJECT.md
; section 5). setjmp reached through such a stub has its own return in
; the frame at depth - 1, which later calls at that depth overwrite: the
; label keeps a copy and longjmp puts it back. (Called directly, the frame
; there is an outer call's, still live and unchanged, and the copy is the
; same words.)
;
; longjmp to another process's label, addr not the u area now in the
; data segment, first switches u areas: uswitch() (vm286.c) saves this
; one and brings in addr's, on a stack of its own because the kernel stack
; is part of what it copies.

	global	_setjmp, _longjmp
	extern	_uswitch, _ucur

_setjmp:
	mov	bx,sp
	mov	cx,[bx]			; the return
	mov	bx,[bx+2]		; env
	mov	[bx],bp
	mov	ax,sp
	add	ax,2
	mov	[bx+2],ax
	mov	[bx+4],cx
	mov	[bx+6],si
	mov	[bx+8],di
	mov	ax,cs
	mov	[bx+10],ax
	mov	ax,[_xcall_depth]
	mov	[bx+12],ax
	test	ax,ax
	jz	.done
	dec	ax
	mov	cl,3
	shl	ax,cl
	push	si
	mov	si,ax
	mov	ax,[_xcall_frames+si]
	mov	[bx+14],ax
	mov	ax,[_xcall_frames+si+2]
	mov	[bx+16],ax
	mov	ax,[_xcall_frames+si+4]
	mov	[bx+18],ax
	mov	ax,[_xcall_frames+si+6]
	mov	[bx+20],ax
	pop	si
.done:
	xor	ax,ax
	ret

_longjmp:
	mov	bx,sp
	mov	ax,[bx+2]		; addr
	mov	dx,[bx+4]		; env
	cli
	cmp	ax,[_ucur]
	je	.restore
	mov	cx,sp
	mov	sp,swstack_top
	push	dx
	push	cx
	push	ax
	call	_uswitch		; uswitch(addr, sp, env)
	pop	ax
	pop	cx
	pop	dx
.restore:
	mov	si,dx
	mov	ax,[si+12]
	mov	[_xcall_depth],ax
	test	ax,ax
	jz	.regs
	dec	ax
	mov	cl,3
	shl	ax,cl
	mov	di,ax
	mov	ax,[si+14]
	mov	[_xcall_frames+di],ax
	mov	ax,[si+16]
	mov	[_xcall_frames+di+2],ax
	mov	ax,[si+18]
	mov	[_xcall_frames+di+4],ax
	mov	ax,[si+20]
	mov	[_xcall_frames+di+6],ax
.regs:
	mov	bp,[si]
	mov	sp,[si+2]
	mov	di,[si+8]
	push	word [si+10]
	push	word [si+4]
	mov	si,[si+6]
	mov	ax,1
	sti
	retf

; curstack(): the stack pointer, below everything its caller has live.
	global	_curstack
_curstack:
	mov	ax,sp
	ret

; ---------------------------------------------------------------- copies
;
; xcopy(dsel, src, esel, dst, n): n bytes from dsel:src to esel:dst,
; xzero(esel, dst, n), and xfill(esel, dst, word, n), n words of word. The
; selectors are the kernel's windows (vm286.c) and the screen's (vga.c);
; DS and ES are the kernel's again afterwards. An interrupt in the middle
; saves and restores them (isr_common).

	global	_xcopy, _xzero, _xfill
_xcopy:
	push	bp
	mov	bp,sp
	push	si
	push	di
	push	ds
	push	es
	mov	si,[bp+6]
	mov	di,[bp+10]
	mov	cx,[bp+12]
	mov	ax,[bp+8]
	mov	es,ax
	mov	ax,[bp+4]
	mov	ds,ax
	cld
	shr	cx,1
	rep	movsw
	jnc	.even
	movsb
.even:
	pop	es
	pop	ds
	pop	di
	pop	si
	pop	bp
	ret

_xfill:
	push	bp
	mov	bp,sp
	push	di
	push	es
	mov	di,[bp+6]
	mov	ax,[bp+4]
	mov	es,ax
	mov	ax,[bp+8]
	mov	cx,[bp+10]
	cld
	rep	stosw
	pop	es
	pop	di
	pop	bp
	ret

_xzero:
	push	bp
	mov	bp,sp
	push	di
	push	es
	mov	di,[bp+6]
	mov	cx,[bp+8]
	mov	ax,[bp+4]
	mov	es,ax
	xor	ax,ax
	cld
	shr	cx,1
	rep	stosw
	jnc	.even
	stosb
.even:
	pop	es
	pop	di
	pop	bp
	ret

; ---------------------------------------------------------------- tables
;
#ifndef I8086
; lgdt(p), lidt(p): load the 6-byte pseudo-descriptor at p. sgdt(p).
; ltr(sel). kdsel(): the kernel's data selector.

	global	_lgdt, _lidt, _sgdt, _ltr, _kdsel
_lgdt:
	mov	bx,sp
	mov	bx,[bx+2]
	lgdt	[bx]
	ret

_lidt:
	mov	bx,sp
	mov	bx,[bx+2]
	lidt	[bx]
	ret

_sgdt:
	mov	bx,sp
	mov	bx,[bx+2]
	sgdt	[bx]
	ret

_ltr:
	mov	bx,sp
	mov	ax,[bx+2]
	ltr	ax
	ret

_kdsel:
	mov	ax,seg _u
	ret

; reload(): the segment registers again from the new table: CS by a far
; return to here, DS ES SS from the kernel's selector.
	global	_reload
_reload:
	mov	ax,seg _u
	mov	ds,ax
	mov	es,ax
	mov	ss,ax
	pop	ax
	push	cs
	push	ax
	retf
#endif

#ifdef I8086
; The real-mode kernel's data paragraph, and direct IVT installation.
	global	_kdsel, _code_seg, _ivset
_kdsel:
	mov	ax,seg _u
	ret

_code_seg:
	mov	ax,cs
	ret

_ivset:
	push	bp
	mov	bp,sp
	push	ds
	mov	bx,[bp+4]
	shl	bx,1
	shl	bx,1
	xor	ax,ax
	mov	ds,ax
	mov	ax,[bp+6]
	mov	[bx],ax
	mov	ax,[bp+8]
	mov	[bx+2],ax
	pop	ds
	pop	bp
	ret
#endif

; ---------------------------------------------------------------- ports

	global	_inb, _inw, _outb, _outw
_inb:
	mov	bx,sp
	mov	dx,[bx+2]
	in	al,dx
	xor	ah,ah
	ret

_inw:
	mov	bx,sp
	mov	dx,[bx+2]
	in	ax,dx
	ret

_outb:
	mov	bx,sp
	mov	dx,[bx+2]
	mov	al,[bx+4]
	out	dx,al
	ret

_outw:
	mov	bx,sp
	mov	dx,[bx+2]
	mov	ax,[bx+4]
	out	dx,ax
	ret

; ---------------------------------------------------------------- priority
;
; One processor and one interrupt flag: every spl that blocks anything
; blocks everything, as the earlier port. Each returns the flags it found,
; and splx(s) puts back the interrupt flag that s has. Turning them on is
; also when the network's software interrupt is taken (netglue.c).

	global	_splhigh, _spl7, _spl6, _spl5, _spl4, _splbio, _spltty
	global	_splclock, _splnet, _splimp, _splsoftclock, _spl0
	global	__splhigh, __spl0, __splsoftclock, __splnet, _splx
_splhigh:
_spl7:
_spl6:
_spl5:
_spl4:
_splbio:
_spltty:
_splclock:
_splnet:
_splimp:
_splsoftclock:
__splhigh:
__splsoftclock:
__splnet:
	pushf
	pop	ax
	cli
	ret

_spl0:
__spl0:
	pushf
	pop	ax
	sti
#ifdef I8086
	ret
#else
	cmp	word [_netisr],0	; the network's software interrupt
	jne	.net
	ret
.net:
	push	ax
	call	_netsoft
	pop	ax
	ret
#endif

_splx:
	mov	bx,sp
	test	word [bx+2],0x0200
	jz	.off
	sti
	cmp	word [_netisr],0
	jne	.soft
	ret
.soft:
#ifdef I8086
	ret
#else
	jmp	_netsoft		; it returns to our caller
#endif
.off:
	cli
	ret

; ___icall: a call through the pointer in bx, made here in segment 0,
; where it means what it says (as -m, docs/OBJECT.md section 5).
	global	___icall
___icall:
	jmp	bx

; cpu_idle(): wait for an interrupt with interrupts on, and put the flag
; back. cpu_halt(): stop.
	global	_cpu_idle, _cpu_halt
_cpu_idle:
	pushf
	sti
	hlt
	popf
	ret

_cpu_halt:
	cli
	hlt
	jmp	_cpu_halt

; ---------------------------------------------------------------- debug
;
; out(c): a byte to QEMU's debug console, port 0xe9. debug_exit(code):
; QEMU's isa-debug-exit device, which ends the emulator with 2*code+1.
	global	_out, _debug_exit
_out:
	mov	bx,sp
	mov	al,[bx+2]
	out	0xe9,al
	ret

_debug_exit:
	mov	bx,sp
	mov	al,[bx+2]
	out	0xf4,al
	jmp	_cpu_halt

; The common C epilogue, docs/ABI.md section 4; ld gives each other code
; segment its own copy.
	global	cret
cret:
	lea	sp,[bp-4]
	pop	di
	pop	si
	pop	bp
	ret

; ---------------------------------------------------------------- icode
;
; Process 1's first program, copied to its user address 0 by main(): it
; does execv("/sbin/init", argv) by the system call convention (docs/ABI.md
; section 8: the number in ax, the arguments at sp+2 above a return
; address) and exits if that fails.

	section	.data
	global	_icode, _szicode
	align	2
_icode:
	push	word icargv - _icode
	push	word icinit - _icode
	push	word 0
	mov	ax,11			; SYS_execv
	int	0x80
	push	word 1
	push	word 0
	mov	ax,1			; SYS_exit
	int	0x80
.loop:
	jmp	.loop
icinit:
	db	"/sbin/init",0
	align	2
icargv:
	dw	icinit - _icode
	dw	0
icend:
_szicode:
	dw	icend - _icode

started:
	dw	0
	global	_kdata_lo, _kdata_hi
_kdata_lo:
	dw	0
_kdata_hi:
	dw	0

#ifdef I8086
	global	_isr_save
_isr_oldsp:
	dw	0
_isr_oldss:
	dw	0
_isr_usersp:
	dw	0
_isr_userss:
	dw	0
_isr_save:
	times	28 db 0
#endif

; ---------------------------------------------------------------- the u area
;
; The running process's u area: the user structure, the cross-call
; shadow state ld's stubs use, and the kernel stack. machine.h has the
; offsets, machparam.h's USIZE the size; every process's own copy is that
; much core at p_addr (vm286.c). The switch stack is longjmp's while it
; replaces this one. It is .data and not .bss because ld must know where
; the shadow state is when it makes the stubs, which is before it places
; the bss.

	section	.data
	global	_u, _xcall_depth, _xcall_frames, _kstack, _kstack_top
	extern	_netisr, _netsoft
	align	16
_u:
	times	U_XCALL db 0
_xcall_depth:
	times	2 db 0
_xcall_frames:
	times	320 db 0
	times	U_KSTACK - U_XCALL - U_XCALLSIZE db 0
_kstack:
	times	USIZE_BYTES - U_KSTACK db 0
_kstack_top:

swstack:
	times	512 db 0
swstack_top:
