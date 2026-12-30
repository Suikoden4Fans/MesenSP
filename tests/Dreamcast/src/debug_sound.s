@The program of the sound processor (ARM7) for the debugger's tests (see tools/dreamcast-check/debugger.h)
	.text
	.arm
	b	start			@Reset
	b	.
	b	.
	b	.
	b	.
	b	.
	b	.
	.org	0x1C
interrupt:				@FIQ: a timer. R8 to R12 are other registers.
	ldr	r8, =0x00802800
	mov	r9, #0x40
	str	r9, [r8, #0xA4]		@SCIRE: the interrupt was seen
	mov	r9, #0x80
	str	r9, [r8, #0x90]		@TIMA: 128 samples until the next one
	ldr	r8, =0x1008
	ldr	r9, [r8]
	add	r9, r9, #1
	str	r9, [r8]
	ldr	r8, =0x00802D04
	mov	r9, #1
	str	r9, [r8]		@End of the interrupt
	subs	pc, lr, #4
	.ltorg

	.org	0x100
start:
	mov	sp, #0x2000
	ldr	r0, =0x00802800
	mov	r1, #0x40
	str	r1, [r0, #0xA8]		@SCILV0 to SCILV2: priority of the timer
	str	r1, [r0, #0xAC]
	str	r1, [r0, #0xB0]
	str	r1, [r0, #0xA4]
	str	r1, [r0, #0x9C]		@SCIEB: the timer sends interrupts
	mrs	r1, cpsr
	bic	r1, r1, #0x40
	msr	cpsr_c, r1
	mov	r2, #0x1000

	.org	0x140
loop:
	ldr	r3, [r2]
	add	r3, r3, #1
	.org	0x148
store:
	str	r3, [r2]
	.org	0x14C
call:
	bl	function
	.org	0x150
after_call:
	str	r0, [r2, #4]
	b	loop

	.org	0x180
function:
	ldr	r0, [r2]
	add	r0, r0, #3
	mov	pc, lr
	.ltorg
