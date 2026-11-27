.comm	_r1,16
.comm	_r2,16
.comm	_rp,2
.comm	_ra,214
.comm	_cbuf,144
.comm	_cp,2
.comm	_ub,24
.comm	_iv,2
.comm	_ip,2
.comm	_fp,2
.comm	_uv,2
.comm	_lv,4
.comm	_la,20
.comm	_ulv,4
.globl	_fv
.data
_fv:
40000; 0
.globl	_dv
.data
_dv:
40240; 0; 0; 0
.globl	_da
.data
_da:
40400; 0; 0; 0
140540; 0; 0; 0
37200; 0; 0; 0
.data
_sv:
77777
.globl	_msg
.data
_msg:
L1
.globl	_ints
.text
_ints:
~~ints:
jsr	r5,csv
mov	4(r5),r4
~a=r4
~b=6
jbr	L2
L3:~i=r3
~x=177766
mov	r4,r1
sxt	r0
div	6(r5),r0
mov	r1,-(sp)
mov	r4,r1
sxt	r0
div	6(r5),r0
mov	r4,r1
mul	6(r5),r1
add	r1,r0
sub	(sp)+,r0
mov	r0,-12(r5)
mov	-12(r5),r0
ash	$3,r0
mov	6(r5),r1
ash	$-2,r1
bis	r1,r0
mov	r4,r1
com	r1
bic	$-400,r1
xor	r1,r0
mov	r0,-12(r5)
mov	-12(r5),r0
neg	r0
mov	r0,r3
add	$5,r3
sub	$7,r3
mov	r3,r1
mul	$3,r1
mov	r1,r3
mov	r3,r1
sxt	r0
div	$11,r0
mov	r0,r3
mov	r3,r1
sxt	r0
div	$4,r0
mov	r1,r3
ash	$2,r3
asr	r3
bic	$-20,r3
bis	$100,r3
mov	$1,r0
xor	r0,r3
mov	r3,r0
dec	6(r5)
mov	6(r5),r0
add	r4,r0
mov	r0,-12(r5)
inc	r4
tst	r3
jeq	L10005
mov	r4,r0
jbr	L10006
L10005:mov	6(r5),r0
L10006:mov	r0,-12(r5)
tst	-12(r5)
jmi	L10008
jeq	L10008
cmp	$12,r3
jgt	L10007
L10008:cmp	6(r5),r4
jeq	L10007
clr	r0
jbr	L10009
L10007:mov	$1,r0
L10009:jbr	L4
L4:jmp	cret
L2:tst	-(sp)
jbr	L3
.globl	_unsigneds
.text
_unsigneds:
~~unsigneds:
jsr	r5,csv
~u=4
jbr	L5
L6:~w=177766
mov	4(r5),r1
clr	r0
div	$12,r0
mov	4(r5),r3
clr	r2
div	$7,r2
add	r3,r0
mov	r0,-12(r5)
mov	_uv,r0
mov	4(r5),r1
jsr	pc,udiv
mov	-12(r5),r3
clr	r2
ashc	$-4,r2
add	r3,r0
mov	r0,-12(r5)
mov	_uv,r1
clr	r0
ashc	$-3,r0
mov	r1,_uv
tst	$0
jlt	L10010
jgt	L10011
cmp	$176750,_uv
jlos	L10010
L10011:clr	r0
jbr	L10012
L10010:mov	$1,r0
L10012:cmp	4(r5),-12(r5)
jhi	L10013
clr	r1
jbr	L10014
L10013:mov	$1,r1
L10014:add	r1,r0
jbr	L7
L7:jmp	cret
L5:tst	-(sp)
jbr	L6
.globl	_chars
.text
_chars:
~~chars:
jsr	r5,csv
mov	4(r5),r4
~s=r4
jbr	L8
L9:~c=r3
~uc=177766
L11:movb	(r4)+,r3
jeq	L12
cmp	$141,r3
jgt	L13
cmp	$172,r3
jlt	L13
mov	r3,r0
add	$-40,r0
movb	r0,*_cp
inc	_cp
L13:jbr	L11
L12:clr	r0
bisb	3+_ub,r0
movb	r0,-12(r5)
clr	r0
bisb	-12(r5),r0
inc	r0
movb	r0,4+_ub
clrb	*_cp
mov	_cp,r0
sub	$_cbuf,r0
jbr	L10
L10:jmp	cret
L8:tst	-(sp)
jbr	L9
.globl	_longs
.text
_longs:
~~longs:
jsr	r5,csv
~l=4
~m=10
jbr	L14
L15:~t=177764
mov	12(r5),-(sp)
mov	10(r5),-(sp)
mov	6(r5),-(sp)
mov	4(r5),-(sp)
jsr	pc,lrem
add	$10,sp
mov	r1,-(sp)
mov	r0,-(sp)
mov	12(r5),-(sp)
mov	10(r5),-(sp)
mov	6(r5),-(sp)
mov	4(r5),-(sp)
jsr	pc,ldiv
add	$10,sp
mov	r1,-(sp)
mov	r0,-(sp)
mov	12(r5),-(sp)
mov	10(r5),-(sp)
mov	6(r5),-(sp)
mov	4(r5),-(sp)
jsr	pc,lmul
add	$10,sp
add	(sp)+,r0
add	(sp)+,r1
adc	r0
sub	(sp)+,r0
sub	(sp)+,r1
sbc	r0
mov	r0,-14(r5)
mov	r1,-12(r5)
mov	2+_lv,r1
mov	_lv,r0
ashc	$-3,r0
mov	r1,-(sp)
mov	r0,-(sp)
mov	-12(r5),r1
mov	-14(r5),r0
ashc	$5,r0
add	(sp)+,r0
add	(sp)+,r1
adc	r0
add	$1,r0
add	$103240,r1
adc	r0
mov	r0,-14(r5)
mov	r1,-12(r5)
add	-14(r5),_lv
add	-12(r5),2+_lv
adc	_lv
sub	$1,2+_lv
sbc	_lv
add	$1,2+_lv
adc	_lv
sub	$1,2+_lv
sbc	_lv
mov	$-1,-(sp)
mov	2+_ulv,r1
mov	_ulv,r0
jsr	pc,ulsh
tst	(sp)+
mov	r1,-(sp)
mov	r0,-(sp)
mov	$3,-(sp)
sxt	-(sp)
mov	2+_ulv,-(sp)
mov	_ulv,-(sp)
jsr	pc,uldiv
add	$10,sp
add	(sp)+,r0
add	(sp)+,r1
adc	r0
mov	r0,_ulv
mov	r1,2+_ulv
mov	-12(r5),-(sp)
bic	$-100000,(sp)
mov	_iv,r0
ash	$2,r0
mov	(sp)+,_la+2(r0)
clr	_la(r0)
cmp	-14(r5),10(r5)
jlt	L10015
jgt	L10016
cmp	-12(r5),12(r5)
jlo	L10015
L10016:tst	4(r5)
jne	L10017
tst	6(r5)
jeq	L10015
L10017:cmp	$1,_ulv
jhi	L17
jlo	L10018
cmp	$10560,2+_ulv
jhis	L17
L10018:L10015:mov	-12(r5),r0
jbr	L16
L17:cmp	_lv,-14(r5)
jne	L10019
cmp	2+_lv,-12(r5)
jne	L10019
clr	r0
jbr	L10020
L10019:mov	$1,r0
L10020:jbr	L16
L16:jmp	cret
L14:sub	$4,sp
jbr	L15
.globl	_floats
.text
_floats:
~~floats:
jsr	r5,csv
~x=4
jbr	L18
L19:~y=177760
~z=177754
movf	$40200,r0
divf	4(r5),r0
movf	4(r5),r1
mulf	_dv,r1
addf	r1,r0
movof	_fv,r1
subf	r1,r0
movf	r0,-20(r5)
movf	-20(r5),r0
movfo	r0,-24(r5)
movf	-20(r5),r0
movfi	r0,_iv
movf	4(r5),r0
setl
movfi	r0,_lv
seti
mov	_iv,r1
sxt	r0
add	_lv,r0
add	2+_lv,r1
adc	r0
mov	r1,-(sp)
mov	r0,-(sp)
setl
movif	(sp)+,r0
seti
movof	-24(r5),r1
addf	r1,r0
movf	r0,-20(r5)
movf	-20(r5),r0
negf	r0
mov	_iv,r1
ash	$3,r1
movf	r0,_da(r1)
movf	$40400,r0
cmpf	-20(r5),r0
cfcc
jgt	L10024
movf	$40000,r0
cmpf	4(r5),r0
cfcc
jgt	L21
L10024:mov	$1,r0
jbr	L20
L21:movf	-20(r5),r0
cmpf	4(r5),r0
cfcc
jne	L10025
clr	r0
jbr	L10026
L10025:mov	$1,r0
L10026:jbr	L20
L20:jmp	cret
L18:sub	$14,sp
jbr	L19
.globl	_structs
.text
_structs:
~~structs:
jsr	r5,csv
jbr	L22
L23:~t=177752
mov	r5,r0
add	$-26,r0
mov	$_r1,r1
mov	$7,r2
L10027:mov	(r1)+,(r0)+
dec	r2
jne	L10027
mov	$_r2,r0
mov	r5,r1
add	$-26,r1
mov	$7,r2
L10028:mov	(r1)+,(r0)+
dec	r2
jne	L10028
mov	_iv,r1
mul	$16,r1
add	$_ra,r1
mov	r1,_rp
mov	_rp,r0
mov	20(r0),r0
movb	40+_ra,r1
add	r1,r0
mov	r0,*_rp
mov	_rp,r0
bic	$37,6(r0)
bis	$7,6(r0)
mov	$40,r0
mov	_rp,r1
add	r0,6(r1)
mov	_iv,r0
bic	$-1000,r0
mov	_rp,r1
bic	$777,10(r1)
bis	r0,10(r1)
mov	_rp,r0
mov	12+2(r0),r1
mov	12(r0),r0
mov	6+_r1,r2
bic	$-40,r2
add	r2,r1
adc	r0
mov	r0,-14(r5)
mov	r1,-12(r5)
mov	_rp,r0
mov	6(r0),r0
bic	$-40,r0
mov	-16(r5),r1
bic	$-1000,r1
add	r1,r0
jbr	L24
L24:jmp	cret
L22:sub	$16,sp
jbr	L23
.globl	_switches
.text
_switches:
~~switches:
jsr	r5,csv
~n=4
jbr	L25
L26:mov	4(r5),r0
jbr	L29
L30:L31:L32:L33:L34:L35:mov	4(r5),r0
asl	r0
jbr	L27
jbr	L28
L29:sub	$1,r0
cmp	r0,$5
jhi	L28
asl	r0
jmp	*L10030(r0)
	.data
L10030:L30
L31
L32
L33
L34
L35
.text
L28:mov	4(r5),r0
jbr	L37
L38:mov	$1,_iv
jbr	L36
L39:mov	$2,_iv
jbr	L36
L40:mov	$3,_iv
jbr	L36
L41:mov	$4,_iv
jbr	L36
L37:cmp	r0,$12
jeq	L38
cmp	r0,$24
jeq	L39
cmp	r0,$454
jeq	L40
jbr	L41
L36:mov	4(r5),r0
jbr	L43
L44:L45:L46:L47:L48:L49:L50:L51:L52:L53:L54:L55:mov	$5,r0
jbr	L27
jbr	L42
L43:mov	r0,r1
clr	r0
div	$3,r0
asl	r1
jmp	*L10033(r1)
	.data
L10033:L10035
L10036
L10037
.text
L10035:cmp	r0,$52525
jeq	L55
cmp	r0,$144
jeq	L47
cmp	r0,$310
jeq	L50
cmp	r0,$454
jeq	L53
jbr	L42
L10036:tst	r0
jeq	L44
cmp	r0,$41
jeq	L45
cmp	r0,$205
jeq	L48
cmp	r0,$351
jeq	L51
cmp	r0,$515
jeq	L54
jbr	L42
L10037:cmp	r0,$102
jeq	L46
cmp	r0,$246
jeq	L49
cmp	r0,$412
jeq	L52
jbr	L42
L42:clr	r0
jbr	L27
L27:jmp	cret
L25:jbr	L26
.globl	_calls
.text
_calls:
~~calls:
jsr	r5,csv
jbr	L56
L57:~i=177766
clr	-12(r5)
jbr	L61
L62:jbr	L63
L59:inc	-12(r5)
L61:cmp	$12,-12(r5)
jgt	L62
jbr	L60
L63:movf	_dv,r0
movf	r0,-(sp)
mov	2+_lv,-(sp)
mov	_lv,-(sp)
mov	$_cbuf,-(sp)
mov	-12(r5),-(sp)
jsr	pc,_f1
add	$20,sp
add	r0,_iv
jbr	L59
L60:mov	$_f1,_fp
mov	$2,(sp)
mov	$1,-(sp)
jsr	pc,*_fp
tst	(sp)+
mov	r0,-(sp)
mov	_iv,-(sp)
jsr	pc,*_fp
tst	(sp)+
add	(sp)+,r0
mov	r0,_iv
L66:dec	_iv
L64:tst	_iv
jmi	L10038
jeq	L10038
mov	_iv,(sp)
jsr	pc,*$_f1
tst	r0
jne	L66
L10038:L65:jsr	pc,_f1
jbr	L58
L58:jmp	cret
L56:tst	-(sp)
jbr	L57
.globl	fltused
.globl
.data
L1:.byte 141,11,163,164,162,151,156,147,12,0
