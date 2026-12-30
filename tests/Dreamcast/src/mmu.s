! Virtual memory, like in the games made with Windows CE (mmu.elf, see main.c)
	.section .text
	.align	2
	.globl	_mmu_code
	.globl	_mmu_function
	.globl	_mmu_code_end
	.globl	_mmu_labels
	.globl	_mmu_run
	.globl	_mmu_vectors

	! u32 mmu_run(u32 code, u32 data, u32 stack, u32 function): goes to the virtual addresses, with a stack that is there, too
_mmu_run:
	mov.l	r8, @-r15
	mov.l	r14, @-r15
	stc.l	gbr, @-r15
	sts.l	pr, @-r15
	mov	r15, r14
	mov	r6, r15
	jsr	@r4
	nop
	mov	r14, r15
	lds.l	@r15+, pr
	ldc.l	@r15+, gbr
	mov.l	@r15+, r14
	rts
	mov.l	@r15+, r8

	! This part is copied to several pages of the virtual memory: nothing here depends on its address.
	! The first page of the copy ends after the instruction at code_page_end (see main.c).
	! R5: data, R7: address of the copy of mmu_function. R0: result
	.align	2
_mmu_code:
	sts.l	pr, @-r15
	mov	#0, r0
	mov	r5, r8
	mov.l	c_step, r2
	mov	#12, r3
	! Each loop reads one page and writes another one
code_loop:
	mov.l	@r8, r1
	add	r1, r0
code_write:
	mov.l	r0, @(8, r8)
	dt	r3
	bf/s	code_loop
	add	r2, r8

	! The delay slot is the first instruction that uses the page
	mov	#4, r3
code_delay_loop:
	dt	r3
	bf/s	code_delay_loop
	mov.l	r3, @-r8

	! 8 and 16 bits, and with other registers
	mov	r0, r4
	mov	#21, r0
	mov.b	@(r0, r8), r1
	add	r1, r4
	mov.w	@(22, r8), r0
	mov.l	r0, @-r15
	ldc	r8, gbr
	mov	#17, r0
	or.b	#0x41, @(r0, gbr)
	mov.w	r0, @(20, gbr)
	mov.b	r0, @(23, gbr)
	mov.l	@(20, gbr), r0
	add	r0, r4
	mov.l	@r15+, r1
	add	r1, r4

	! 1 then 2 floating point numbers, each time in another page
	add	r2, r8
	lds	r4, fpul
	fsts	fpul, fr0
	fmov.s	fr0, @r8
	fmov.s	@r8+, fr1
	add	r2, r8
	add	#4, r8
	fschg
	fmov.d	dr0, @r8
	fmov.d	@r8+, dr2
	fschg
	flds	fr3, fpul
	sts	fpul, r0
	add	r4, r0
	add	r2, r8

	! The next page: the jump and its delay slot aren't in the same one
	bra	code_next_page
code_page_end:
	add	#1, r0
	.space	32, 0
code_next_page:
code_call:
	jsr	@r7
	mov.l	r0, @r8
after_code_call:
	lds.l	@r15+, pr
	rts
	add	#3, r0

	.align	2
c_step:	.long	0x3004

	! Another page
	.align	2
_mmu_function:
	mov.l	@r8, r1
	add	r1, r0
	mov.l	f_value, r1
	rts
	xor	r1, r0
	.align	2
f_value:	.long	0x12345678
_mmu_code_end:

	! VBR: 0x100: exceptions, 0x400: the page isn't in the table, 0x600: interrupts (with the other registers R0 to R7)
	.align	8
_mmu_vectors:
	.space	0x100
handle_exception:
	mov.l	m_results, r0
	mov.l	@(12, r0), r1
	add	#1, r1
	mov.l	r1, @(12, r0)
	mov.l	m_event, r2
	mov.l	@r2, r1
	mov.l	r1, @(16, r0)
1:	bra	1b
	nop

	.balign	0x100
	.space	0x200
	! Physical page = 0x0C300000 + ((page ^ 5) | process << 7)
handle_miss:
	mov.l	m_pteh, r0
	mov.l	@r0, r1
	extu.b	r1, r2
	mov	#19, r3
	shld	r3, r2
	mov.l	m_mask, r3
	and	r3, r1
	mov.l	m_order, r3
	xor	r3, r1
	or	r2, r1
	mov.l	m_flags, r3
	or	r3, r1
	mov.l	r1, @(4, r0)
	mov.l	m_results, r3
	mov.l	@(8, r3), r1
	add	#1, r1
	ldtlb
	mov.l	r1, @(8, r3)
	rte
	nop

	.align	2
m_results:	.long	0xAC200000
m_event:	.long	0xFF000024
m_pteh:	.long	0xFF000000
m_mask:	.long	0x0007F000
m_order:	.long	0x00005000
	! 4 KB, can be read and written, without the cache, not shared between the processes
m_flags:	.long	0x0C300174

	.balign	0x100
	.space	0x100
handle_interrupt:
	mov.l	i_interrupts, r0
	mov	#8, r1
	mov.l	r1, @r0
	mov.l	i_results, r0
	mov.l	@(4, r0), r1
	add	#1, r1
	mov.l	r1, @(4, r0)
	rte
	nop
	.align	2
i_interrupts:	.long	0xA05F6900
i_results:	.long	0xAC200000

	! Same order as in tools/dreamcast-check/debugger.h: offsets from mmu_code
	.align	2
_mmu_labels:
	.irp	label, code_loop, code_write, code_delay_loop, code_page_end, code_next_page, code_call, after_code_call, _mmu_function
	.long	\label - _mmu_code
	.endr
	.long	0
