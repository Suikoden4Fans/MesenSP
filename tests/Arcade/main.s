| Test program for the 68000 of the CPS1 boards: runs the steps that gen.py writes at $10000.
| Assembled by build.sh: m68k-linux-gnu-as -m68000 --register-prefix-optional

	.equ	SCENE, 0xFF8000       | Number of scenes that are complete
	.equ	SCENE_FRAMES, 0xFF8002 | Pictures since then
	.equ	FRAMES, 0xFF8004
	.equ	EXCEPTION, 0xFF8006
	.equ	IRQ_COUNTS, 0xFF8008  | IRQ 2, 4 and 6
	.equ	INPUTS, 0xFF8010
	.equ	RASTER_LIST, 0xFF8020 | Address of the writes for the interrupts of a line, or 0
	.equ	RASTER_POS, 0xFF8024
	.equ	RESULTS, 0xFF0000

	.text
	.long	0xFFFF00, start
	.rept	22
	.long	exception
	.endr
	.long	exception             | Spurious
	.long	exception
	.long	irq2
	.long	exception
	.long	irq4
	.long	exception
	.long	irq6
	.long	exception
	.rept	224
	.long	exception
	.endr

exception:
	addq.w	#1, EXCEPTION
	stop	#0x2700
	bra.s	exception

irq2:
	movem.l	d0/a0, -(sp)
	addq.w	#1, FRAMES
	addq.w	#1, SCENE_FRAMES
	addq.w	#1, IRQ_COUNTS
	lea	INPUTS, a0
	move.w	0x800000, (a0)+
	move.w	0x800018, (a0)+
	move.w	0x80001A, (a0)+
	move.w	0x80001C, (a0)+
	move.w	0x80001E, (a0)+
	clr.w	RASTER_POS
	movem.l	(sp)+, d0/a0
	rte

irq4:
	addq.w	#1, IRQ_COUNTS + 2
	bra.s	raster
irq6:
	addq.w	#1, IRQ_COUNTS + 4
	addq.w	#1, FRAMES
	addq.w	#1, SCENE_FRAMES
raster:
	movem.l	d0/a0-a1, -(sp)
	move.l	RASTER_LIST, d0
	beq.s	2f
	movea.l	d0, a0
	adda.w	RASTER_POS, a0
	move.l	(a0)+, d0
	beq.s	1f
	movea.l	d0, a1
	move.w	(a0)+, (a1)
	addq.w	#6, RASTER_POS
	bra.s	2f
1:
	clr.w	RASTER_POS
2:
	movem.l	(sp)+, d0/a0-a1
	rte

start:
	move.w	#0x2700, sr
	lea	0xFF0000, a0
	move.w	#0x3FBF, d0           | Not the stack
1:
	clr.l	(a0)+
	dbra	d0, 1b

	lea	RESULTS, a5
	lea	0x10000, a6
	move.w	#0x2000, sr

next:
	move.w	(a6)+, d0
	add.w	d0, d0
	move.w	table(pc, d0.w), d0
	jmp	table(pc, d0.w)
table:
	.word	op_end - table
	.word	op_write_word - table
	.word	op_write_byte - table
	.word	op_fill - table
	.word	op_scene - table
	.word	op_read_word - table
	.word	op_read_byte - table
	.word	op_copy - table
	.word	op_wait - table

op_end:
	stop	#0x2000
	bra.s	op_end

op_write_word:
	movea.l	(a6)+, a0
	move.w	(a6)+, (a0)
	bra.s	next

op_write_byte:
	movea.l	(a6)+, a0
	move.w	(a6)+, d0
	move.b	d0, (a0)
	bra.s	next

| Target, number of pairs - 1, source (random words), then and/or masks for both words of a pair
op_fill:
	movea.l	(a6)+, a0
	move.w	(a6)+, d7
	movea.l	(a6)+, a1
	movem.w	(a6)+, d1-d4
1:
	move.w	(a1)+, d0
	and.w	d1, d0
	or.w	d2, d0
	move.w	d0, (a0)+
	move.w	(a1)+, d0
	and.w	d3, d0
	or.w	d4, d0
	move.w	d0, (a0)+
	dbra	d7, 1b
	bra.s	next

| The scene is complete: wait for some pictures
op_scene:
	move.w	(a6)+, d1
	clr.w	SCENE_FRAMES
	addq.w	#1, SCENE
1:
	stop	#0x2000
	cmp.w	SCENE_FRAMES, d1
	bhi.s	1b
	bra	next

op_read_word:
	movea.l	(a6)+, a0
	move.w	(a0), (a5)+
	bra	next

op_read_byte:
	movea.l	(a6)+, a0
	moveq	#0, d0
	move.b	(a0), d0
	move.w	d0, (a5)+
	bra	next

op_copy:
	movea.l	(a6)+, a0
	movea.l	(a6)+, a1
	move.w	(a6)+, d7
1:
	move.w	(a1)+, (a0)+
	dbra	d7, 1b
	bra	next

| Number of loops (18 cycles each)
op_wait:
	move.w	(a6)+, d7
1:
	nop
	nop
	dbra	d7, 1b
	bra	next
