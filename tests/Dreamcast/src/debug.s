! The program that the debugger's tests use (debug.elf, see tools/dreamcast-check/debugger.h)
	.section .text
	.align	2
	.globl	_debug_loop
	.globl	_debug_labels
	.globl	_debug_vectors

	! Fills the registers, then the loop never ends. R8: the counter's address
_debug_loop:
	mov.l	l_counter, r8
loop:
	mov.l	@r8, r4
	add	#1, r4
store_counter:
	mov.l	r4, @r8
load_counter:
	mov.l	@r8, r6
	mov.l	l_function, r1
call_function:
	jsr	@r1
	mov	#5, r0
after_call_function:
	mov.l	r0, @(4, r8)
	! The delay slot puts the argument on the stack
call_stack:
	bsr	stack_function
	mov.l	r4, @-r15
after_call_stack:
	add	#4, r15
	mov	#0, r10
call_trap:
	trapa	#33
after_call_trap:
	! 1 + 2 + 3 + 4 + 5, with a function that calls itself
	mov	#5, r0
	mov	#0, r2
call_recursive:
	bsr	recursive_function
	nop
after_call_recursive:
	mov.l	r2, @(8, r8)

	! Floating point: 1 value, then 2 values at once
	lds	r4, fpul
	float	fpul, fr4
	mov	r8, r3
	add	#0x20, r3
store_float:
	fmov.s	fr4, @r3
	fldi1	fr5
	fschg
	add	#0x18, r3
store_pair:
	fmov.d	dr4, @-r3
load_pair:
	fmov.d	@r3+, dr6
	fschg

	! Store queue: 32 bytes to 8C230100
	mov.l	l_queue, r3
	mov	#8, r1
1:	mov.l	r4, @r3
	dt	r1
	bf/s	1b
	add	#4, r3
	add	#-32, r3
flush_queue:
	pref	@r3

	mov.l	l_update, r1
	jsr	@r1
	nop
	mov.l	l_repeat, r1
	mov.l	@r1, r9
call_repeated:
	bsr	function
	mov	#1, r0
after_call_repeated:
	dt	r9
	bf	call_repeated
	bra	loop
	nop

	! R0 + 11
function:
	sts.l	pr, @-r15
	add	#10, r0
call_sub:
	bsr	sub_function
	nop
after_call_sub:
	lds.l	@r15+, pr
	rts
	nop
sub_function:
	rts
	add	#1, r0

stack_function:
	mov.l	@r15, r2
	rts
	add	#2, r2

	! R2 + 1 + 2... + R0
recursive_function:
	tst	r0, r0
	bt	1f
	sts.l	pr, @-r15
	add	r0, r2
call_self:
	bsr	recursive_function
	add	#-1, r0
after_call_self:
	lds.l	@r15+, pr
1:	rts
	nop

	.align	2
l_counter:	.long	0x8C230000
l_repeat:	.long	0x8C230010
l_function:	.long	function
l_update:	.long	_debug_update
l_queue:	.long	0xE0230100

	! VBR: the processor goes to VBR + 0x100 (exceptions) and VBR + 0x600 (interrupts), with other registers R0 to R7
	.align	8
_debug_vectors:
	.space	0x100
handle_trap:
	add	#1, r10
	rte
	nop

	.balign	0x100
	.space	0x400
handle_interrupt:
	mov.l	i_event, r0
	mov.l	@r0, r1
	mov.l	i_timer_event, r2
	cmp/eq	r1, r2
	bt	handle_timer
handle_vblank:
	mov.l	i_interrupts, r0
	mov	#8, r1
	mov.l	r1, @r0
	mov.l	i_frames, r0
	mov.l	@r0, r1
	add	#1, r1
	mov.l	r1, @r0
	! (The delay slot of RTE uses the registers of the program that was interrupted)
	rte
	nop

	! Often, while the test asks for it (see debug_update in main.c)
handle_timer:
	mov.l	i_timer, r0
	mov.w	@r0, r1
	mov	#0x20, r1
	mov.w	r1, @r0
	rte
	nop

	.align	2
i_event:	.long	0xFF000028
i_timer_event:	.long	0x400
i_interrupts:	.long	0xA05F6900
i_frames:	.long	0x8C230014
i_timer:	.long	0xFFD80010

	! Same order as in tools/dreamcast-check/debugger.h
	.align	2
_debug_labels:
	.irp	label, loop, store_counter, load_counter, call_function, after_call_function, call_stack, after_call_stack, call_trap, after_call_trap, call_recursive, after_call_recursive, store_float, store_pair, load_pair, flush_queue, call_repeated, after_call_repeated, function, call_sub, after_call_sub, sub_function, stack_function, recursive_function, call_self, after_call_self, handle_trap, handle_interrupt, handle_vblank, handle_timer
	.long	\label
	.endr
	.long	0

	! All the instructions that use an address, for the addresses shown by the debugger (EffectiveAddressChecker in debugger.h).
	! main.c calls it once, before the loop.
	.align	2
	.globl	_debug_addresses
_debug_addresses:
	sts.l	pr, @-r15
	mov.l	r8, @-r15
	stc.l	gbr, @-r15
	mov.l	a_buffer, r8

	! Two registers
	mov	#4, r0
	mov	#16, r1
	mov.b	r1, @(r0, r8)
	mov.w	r1, @(r0, r8)
	mov.l	r1, @(r0, r8)
	mov.b	@(r0, r8), r2
	mov.w	@(r0, r8), r2
	mov.l	@(r0, r8), r2

	! One register
	mov.b	r1, @r8
	mov.w	r1, @r8
	mov.l	r1, @r8
	mov.b	@r8, r2
	mov.w	@r8, r2
	mov.l	@r8, r2

	! The register changes before or after
	mov	r8, r3
	add	#127, r3
	add	#33, r3
	mov.b	r1, @-r3
	mov.b	r1, @-r3
	mov.w	r1, @-r3
	mov.w	r1, @-r3
	mov.w	r1, @-r3
	mov.l	r1, @-r3
	sts.l	mach, @-r3
	sts.l	macl, @-r3
	sts.l	pr, @-r3
	sts.l	fpul, @-r3
	sts.l	fpscr, @-r3
	stc.l	sr, @-r3
	stc.l	gbr, @-r3
	stc.l	vbr, @-r3
	stc.l	ssr, @-r3
	stc.l	spc, @-r3
	stc.l	sgr, @-r3
	stc.l	dbr, @-r3
	stc.l	r5_bank, @-r3
	ldc.l	@r3+, r5_bank
	ldc.l	@r3+, dbr
	ldc.l	@r3+, sgr
	ldc.l	@r3+, spc
	ldc.l	@r3+, ssr
	ldc.l	@r3+, vbr
	ldc.l	@r3+, gbr
	ldc.l	@r3+, sr
	lds.l	@r3+, fpscr
	lds.l	@r3+, fpul
	lds.l	@r3+, pr
	lds.l	@r3+, macl
	lds.l	@r3+, mach
	mov.l	@r3+, r2
	mov.w	@r3+, r2
	mov.b	@r3+, r2

	! Displacement
	mov.b	r0, @(3, r8)
	mov.w	r0, @(6, r8)
	mov.l	r1, @(20, r8)
	mov.b	@(3, r8), r0
	mov.w	@(6, r8), r0
	mov.l	@(20, r8), r2
	mov.w	a_word, r2
	mov.l	a_buffer, r2

	! GBR
	ldc	r8, gbr
	mov.b	r0, @(5, gbr)
	mov.w	r0, @(10, gbr)
	mov.l	r0, @(40, gbr)
	mov.b	@(5, gbr), r0
	mov.w	@(10, gbr), r0
	mov.l	@(40, gbr), r0
	mov	#7, r0
	tst.b	#0x01, @(r0, gbr)
	and.b	#0x7F, @(r0, gbr)
	xor.b	#0x11, @(r0, gbr)
	or.b	#0x22, @(r0, gbr)
	tas.b	@r8
	mov	#5, r0
	movca.l	r0, @r8
	ocbwb	@r8
	ocbp	@r8
	ocbi	@r8

	! Floating point: one value
	mov	#32, r0
	mov	r8, r3
	add	#64, r3
	fmov.s	fr1, @r8
	fmov.s	fr1, @(r0, r8)
	fmov.s	fr1, @-r3
	fmov.s	@r8, fr2
	fmov.s	@(r0, r8), fr2
	fmov.s	@r3+, fr2
	! Two values
	fschg
	fmov.d	dr2, @r8
	fmov.d	dr2, @(r0, r8)
	fmov.d	dr2, @-r3
	fmov.d	@r8, dr4
	fmov.d	@(r0, r8), dr4
	fmov.d	@r3+, dr4
	fmov.d	xd2, @r8
	fmov.d	@r8, xd4
	fschg

	! Jumps
	mov	#(a_function - a_call - 4), r1
a_call:
	bsrf	r1
	nop
	mov	#(a_jump_2 - a_jump - 4), r1
a_jump:
	braf	r1
	nop
a_jump_2:
	mov.l	a_end_address, r1
	jmp	@r1
	nop
a_function:
	rts
	nop
a_end:
	ldc.l	@r15+, gbr
	mov.l	@r15+, r8
	lds.l	@r15+, pr
	rts
	nop

	.align	2
a_buffer:	.long	0x8C234000
a_end_address:	.long	a_end
a_word:		.word	0x1234
	.align	2
