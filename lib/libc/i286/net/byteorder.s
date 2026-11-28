; byteorder.s - htons(3), ntohs, htonl and ntohl: the network's order is
; the high byte first, the 286's the low one, so each turns its argument
; about (as pdp/net/*.s did for the PDP-11's order). The kernel's are in
; sys/i286/netasm.asm.

	cpu	286
	bits	16
	section	.text
	global	_htons, _ntohs
_htons:
_ntohs:
	mov	bx,sp
	mov	ax,[bx+2]
	xchg	al,ah
	ret

; A long is passed low word first and returned with its low word in ax,
; its high one in dx.
	global	_htonl, _ntohl
_htonl:
_ntohl:
	mov	bx,sp
	mov	dx,[bx+2]
	xchg	dl,dh
	mov	ax,[bx+4]
	xchg	al,ah
	ret
