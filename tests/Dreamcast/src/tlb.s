! Virtual memory, like in the programs made with KallistiOS (tlb.elf, see main.c)
	.section .text
	.align	2
	.globl	_run_user
	.globl	_user_code
	.globl	_user_code_end
	.globl	_tlb_vectors
	.globl	_resume_address

	! u32 run_user(u32 code, u32 address): runs a copy of user_code without the privileged mode. TRAPA comes back to user_return.
_run_user:
	sts.l	pr, @-r15
	stc	sr, r0
	mov.l	u_privileged, r1
	and	r1, r0
	ldc	r0, ssr
	ldc	r4, spc
	mov	#0, r0
	rte
	nop
user_return:
	lds.l	@r15+, pr
	rts
	nop
	.align	2
u_privileged:	.long	0xBFFFFFFF
_resume_address:	.long	user_return

	! Nothing here depends on its address. R0: the value, or 0 when the page can't be used
_user_code:
	mov.l	@r5, r0
	trapa	#1
	nop
_user_code_end:

	! VBR: 0x100: exceptions, 0x400: the page isn't in the table. They use the other registers R0 to R7.
	.align	8
_tlb_vectors:
	.space	0x100
	mov.l	v_exception, r0
	bra	call_handler
	sts.l	pr, @-r15
	.align	2
v_exception:	.long	_handle_exception

	.balign	0x100
	.space	0x200
	mov.l	v_miss, r0
	bra	call_handler
	sts.l	pr, @-r15
	.align	2
v_miss:	.long	_handle_miss

call_handler:
	sts.l	mach, @-r15
	jsr	@r0
	sts.l	macl, @-r15
	lds.l	@r15+, macl
	lds.l	@r15+, mach
	lds.l	@r15+, pr
	rte
	nop
