# Program for the debugger's checks (tools/psx-check/debugger.h): functions, exceptions, interrupts, DMA, and accesses of all the sizes.
# It has its own exception handler: nothing of the BIOS runs after the start.
	.set	noreorder
	.set	noat

	.equ	RESULTS, 0x80100000	# 0: pictures, 1: interrupts of the timer, 32 and more: addresses of the labels
	.equ	DATA, 0x80110000

	.section .start, "ax"
	.global	_start
_start:
	mtc0	$zero, $12
	nop
	nop
	la	$sp, 0x801FFF00
	la	$s1, DATA
	la	$s7, RESULTS

	# "j handle_exception" at $80000080
	la	$t0, 0x80000080
	la	$t1, handle_exception
	sll	$t1, $t1, 4
	srl	$t1, $t1, 6
	lui	$t2, 0x0800
	or	$t1, $t1, $t2
	sw	$t1, 0($t0)
	sw	$zero, 4($t0)
	li	$t2, 0xA0		# FlushCache: the processor can still have the BIOS' instructions
	jalr	$t2
	li	$t1, 0x44
	mtc0	$zero, $12
	nop
	nop

	move	$t0, $s1
	addiu	$t1, $s1, 0x4000
1:	sw	$zero, 0($t0)
	addiu	$t0, $t0, 4
	bne	$t0, $t1, 1b
	nop
	sw	$zero, 0($s7)
	sw	$zero, 4($s7)

	la	$t0, labels
	la	$t1, labels_end
	addiu	$t2, $s7, 128
1:	lw	$t3, 0($t0)
	addiu	$t0, $t0, 4
	sw	$t3, 0($t2)
	bne	$t0, $t1, 1b
	addiu	$t2, $t2, 4

	# List for the graphics chip: 1 command, which does nothing
	lui	$t0, 0x01FF
	ori	$t0, $t0, 0xFFFF
	sw	$t0, 0x3000($s1)

	lui	$t2, 0x1F80
	lui	$t0, 0x0800		# DMA: channels 6 (empty list) and 2 (graphics chip)
	ori	$t0, $t0, 0x0800
	sw	$t0, 0x10F0($t2)
	lui	$t0, 0x0400
	ori	$t0, $t0, 0x0002
	sw	$t0, 0x1814($t2)
	sw	$zero, 0x1070($t2)
	li	$t0, 0x41		# interrupts: end of the picture, timer 2
	sw	$t0, 0x1074($t2)
	move	$s0, $zero
	lui	$t0, 0x4000		# the coprocessor for 3D calculations is used, too
	ori	$t0, $t0, 0x0401
	mtc0	$t0, $12

loop:
	addiu	$s0, $s0, 1
store_counter:
	sw	$s0, 0($s1)
load_counter:
	lw	$s2, 0($s1)
	li	$a0, 5
	move	$s4, $s2		# waits for the value: the next instructions need time again
call_function:
	jal	function
	move	$a1, $s0
after_call_function:
	sw	$v0, 4($s1)
call_stack:
	jal	stack_function
	sw	$s0, 16($sp)		# argument on the stack, in the delay slot
after_call_stack:
	sw	$v0, 8($s1)
	move	$s3, $zero
call_trap:
	syscall
after_call_trap:
	sw	$s3, 12($s1)
call_recursive:
	jal	recursive_function
	li	$a0, 5
after_call_recursive:
	sw	$v0, 16($s1)
not_taken_call:
	bltzal	$zero, function		# never jumps
	nop
after_not_taken_call:
	la	$t9, pointer_function
call_pointer:
	jalr	$t9
	nop
after_call_pointer:
	sw	$v0, 20($s1)

store_byte:
	sb	$s0, 0x21($s1)
store_half:
	sh	$s0, 0x26($s1)
store_left:
	swl	$s0, 0x32($s1)		# 3 bytes: $30 to $32
store_right:
	swr	$s0, 0x35($s1)		# 3 bytes: $35 to $37
load_left:
	lwl	$t0, 0x33($s1)
load_right:
	lwr	$t0, 0x30($s1)
	mtc2	$s0, $24		# MAC0
	nop
	nop
store_gte:
	swc2	$24, 0x40($s1)
	lwc2	$0, 0x40($s1)
	lui	$t2, 0x1F80
store_scratchpad:
	sw	$s0, 0x10($t2)

	# Empty list of 4 values, written by the DMA from the last one to the first one
	lui	$t0, 0x8011
	ori	$t0, $t0, 0x200C
	sw	$t0, 0x10E0($t2)
	li	$t0, 4
	sw	$t0, 0x10E4($t2)
	lui	$t0, 0x1100
	ori	$t0, $t0, 0x0002
start_dma:
	sw	$t0, 0x10E8($t2)
1:	lw	$t0, 0x10E8($t2)
	lui	$t1, 0x0100
	and	$t0, $t0, $t1
	bnez	$t0, 1b
	nop

	# List for the graphics chip, read by the DMA
	lui	$t0, 0x8011
	ori	$t0, $t0, 0x3000
	sw	$t0, 0x10A0($t2)
	sw	$zero, 0x10A4($t2)
	lui	$t0, 0x0100
	ori	$t0, $t0, 0x0401
start_list:
	sw	$t0, 0x10A8($t2)
1:	lw	$t0, 0x10A8($t2)
	lui	$t1, 0x0100
	and	$t0, $t0, $t1
	bnez	$t0, 1b
	nop

	# The checks change the period of the timer (0: no timer)
	lw	$t0, 0x18($s1)
	lw	$t1, 0x1C($s1)
	nop
	beq	$t0, $t1, 2f
	sw	$t0, 0x1C($s1)
	sw	$zero, 0x1124($t2)
	beqz	$t0, 2f
	nop
	sw	$t0, 0x1128($t2)
	li	$t1, 0x58		# starts again at this value, with an interrupt each time
	sw	$t1, 0x1124($t2)
2:	b	loop
	nop

	.text
# $v0 = $a0 + 11
function:
	addiu	$sp, $sp, -24
	sw	$ra, 16($sp)
call_sub:
	jal	sub_function
	addiu	$a0, $a0, 10
after_call_sub:
	lw	$ra, 16($sp)
	nop
	jr	$ra
	addiu	$sp, $sp, 24
	.word	0xFFFFFFFF, 0xFFFFFFFF	# not instructions

sub_function:
	move	$v0, $a0
	addiu	$v0, $v0, 1
	jr	$ra
	nop
	.word	0xFFFFFFFF, 0xFFFFFFFF

stack_function:
	lw	$v0, 16($sp)
	nop
	jr	$ra
	addiu	$v0, $v0, 2

# $v0 = 1 + 2 + ... + $a0
recursive_function:
	addiu	$sp, $sp, -24
	sw	$ra, 16($sp)
	sw	$a0, 20($sp)
	blez	$a0, 1f
	move	$v0, $zero
call_self:
	jal	recursive_function
	addiu	$a0, $a0, -1
after_call_self:
	lw	$a0, 20($sp)
	nop
	addu	$v0, $v0, $a0
1:	lw	$ra, 16($sp)
	nop
	jr	$ra
	addiu	$sp, $sp, 24

pointer_function:
	jr	$ra
	li	$v0, 0x1234

handle_exception:
	lui	$k0, 0x8011
	sw	$at, 0x200($k0)
	sw	$t0, 0x204($k0)
	sw	$t1, 0x208($k0)
	mfc0	$t0, $13
	mfc0	$k1, $14
	andi	$t0, $t0, 0x7C
	li	$at, 8 << 2
	bne	$t0, $at, handle_interrupt
	nop
handle_trap:
	addiu	$s3, $s3, 1
	b	end_handler
	addiu	$k1, $k1, 4
handle_interrupt:
	lui	$t1, 0x1F80
	lw	$t0, 0x1070($t1)
	nop
	andi	$at, $t0, 0x01
	beqz	$at, 1f
	nop
handle_vblank:
	li	$at, -2
	sw	$at, 0x1070($t1)
	lw	$at, 0($s7)
	nop
	addiu	$at, $at, 1
	sw	$at, 0($s7)
1:	andi	$at, $t0, 0x40
	beqz	$at, end_handler
	nop
handle_timer:
	li	$at, -0x41
	sw	$at, 0x1070($t1)
	lw	$at, 4($s7)
	nop
	addiu	$at, $at, 1
	sw	$at, 4($s7)
end_handler:
	lw	$at, 0x200($k0)
	lw	$t0, 0x204($k0)
	lw	$t1, 0x208($k0)
	jr	$k1
	rfe

	.section .rodata
	.align	2
# Same order as DebuggerChecker::Label
labels:
	.word	loop, store_counter, load_counter, call_function, after_call_function, call_stack, after_call_stack, call_trap, after_call_trap
	.word	call_recursive, after_call_recursive, not_taken_call, after_not_taken_call, call_pointer, after_call_pointer
	.word	store_byte, store_half, store_left, store_right, load_left, load_right, store_gte, store_scratchpad, start_dma, start_list
	.word	function, call_sub, after_call_sub, sub_function, stack_function, recursive_function, call_self, after_call_self, pointer_function
	.word	handle_exception, handle_trap, handle_interrupt, handle_vblank, handle_timer, end_handler
labels_end:
