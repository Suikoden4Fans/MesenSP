# Program for the debugger's checks (tools/n64-check/debugger.h): functions, exceptions, interrupts, virtual memory, copies, accesses of
# all the sizes, and a program for the RSP.
.set noreorder
.set noat
.set mips3
.set gp=64
.set hardfloat
.set fp=64

.equ RESULTS, 0x80300000 # 0: pictures, 1: interrupts of the timer, 32 and more: addresses of the labels
.equ DATA, 0x80310000
.equ VIRTUAL, 0x10000000 # 2 pages: the code of mapped_function, then DATA

.section .start, "ax"
.globl _start
_start:
	li $t0, 0x34000000 # Both coprocessors, 32 registers for fractions
	mtc0 $t0, $12
	la $sp, 0x803F0000
	la $s1, DATA
	la $s7, RESULTS

	# Code for the exceptions: virtual memory at $80000000, the other ones at $80000180
	li $t0, 0xA0000000
	la $t1, vector_memory
	la $t2, vector
	li $t3, 4
1:	lw $t4, 0($t1)
	sw $t4, 0($t0)
	lw $t4, 0($t2)
	sw $t4, 0x180($t0)
	addiu $t0, $t0, 4
	addiu $t1, $t1, 4
	addiu $t3, $t3, -1
	bnez $t3, 1b
	addiu $t2, $t2, 4
	li $t0, 0x80000000
	cache 0x10, 0($t0) # The processor can still have other instructions
	cache 0x10, 0x180($t0)

	lui $t0, 0xA031 # DATA, without the cache
	addiu $t1, $t0, 0x4000
1:	sw $zero, 0($t0)
	addiu $t0, $t0, 4
	bne $t0, $t1, 1b
	nop
	sw $zero, 0($s7)
	sw $zero, 4($s7)
	la $t0, labels
	la $t1, labels_end
	addiu $t2, $s7, 128
1:	lw $t3, 0($t0)
	addiu $t0, $t0, 4
	sw $t3, 0($t2)
	bne $t0, $t1, 1b
	addiu $t2, $t2, 4

	# No virtual memory: nothing is at the addresses of the 32 entries
	mtc0 $zero, $2
	mtc0 $zero, $3
	mtc0 $zero, $5
	li $t0, 31
	li $t1, 0xB0000000
1:	mtc0 $t0, $0
	mtc0 $t1, $10
	nop
	tlbwi
	addiu $t1, $t1, 0x2000
	bnez $t0, 1b
	addiu $t0, $t0, -1

	# The start is done: without this, the controllers' chip stops the processor after 5 seconds
	lui $t0, 0xBFC0
	li $t1, 8
	sw $t1, 0x7FC($t0)

	# Picture: 320 x 240, with an interrupt each time
	lui $t0, 0xA440
	li $t1, 0x200000
	sw $t1, 0x04($t0)
	li $t1, 320
	sw $t1, 0x08($t0)
	li $t1, 2
	sw $t1, 0x0C($t0)
	li $t1, 0x03E52239
	sw $t1, 0x14($t0)
	li $t1, 0x20D
	sw $t1, 0x18($t0)
	li $t1, 0xC15
	sw $t1, 0x1C($t0)
	li $t1, 0x0C150C15
	sw $t1, 0x20($t0)
	li $t1, 0x006C02EC
	sw $t1, 0x24($t0)
	li $t1, 0x002501FF
	sw $t1, 0x28($t0)
	li $t1, 0x000E0204
	sw $t1, 0x2C($t0)
	li $t1, 0x200
	sw $t1, 0x30($t0)
	li $t1, 0x400
	sw $t1, 0x34($t0)
	li $t1, 0x3202
	sw $t1, 0x00($t0)
	sw $zero, 0x10($t0)
	lui $t0, 0xA430
	li $t1, 0x595 # Only the interrupt of the picture
	sw $t1, 0x0C($t0)

	# The RSP's program, then its data
	lui $t2, 0xA404
	li $t0, 0x0000000A # Stops, no interrupt
	sw $t0, 0x10($t2)
	la $t0, debug_rsp
	la $t1, debug_rsp_end
1:	cache 0x15, 0($t0) # The copy doesn't use the processor's cache
	addiu $t0, $t0, 16
	sltu $at, $t0, $t1
	bnez $at, 1b
	nop
	li $t0, 0x1000
	sw $t0, 0($t2)
	la $t0, debug_rsp
	sw $t0, 4($t2)
start_rsp_copy:
	li $t0, 0x7FF
	sw $t0, 8($t2)
1:	lw $t0, 0x18($t2)
	bnez $t0, 1b
	nop
	lui $t2, 0xA400
	li $t0, 64
1:	sw $zero, 0($t2)
	addiu $t0, $t0, -1
	bnez $t0, 1b
	addiu $t2, $t2, 4
	li $t0, 0x00010002
	sw $t0, -0xE0($t2) # $20 in the RSP's data
	li $t0, 0x00031234
	sw $t0, -0xD4($t2)

	# Each instruction that uses an address, once (see EffectiveAddressChecker)
	addiu $s2, $s1, 0x300
	lb $t0, 1($s2)
	lbu $t0, -1($s2)
	lh $t0, 2($s2)
	lhu $t0, 6($s2)
	lw $t0, 4($s2)
	lwu $t0, 8($s2)
	ld $t0, 16($s2)
	lwl $t0, 1($s2)
	lwr $t0, 1($s2)
	ldl $t0, 3($s2)
	ldr $t0, 5($s2)
	ll $t0, 20($s2)
	sc $t0, 20($s2)
	lld $t0, 24($s2)
	scd $t0, 24($s2)
	lwc1 $f0, 28($s2)
	ldc1 $f2, 32($s2)
	sb $t0, 3($s2)
	sh $t0, 2($s2)
	sw $t0, -4($s2)
	sd $t0, 8($s2)
	swl $t0, 2($s2)
	swr $t0, 2($s2)
	sdl $t0, 1($s2)
	sdr $t0, 6($s2)
	swc1 $f0, 36($s2)
	sdc1 $f2, 40($s2)
.macro jump_to instruction, registers:vararg
	\instruction \registers 1f
	addiu $t0, $t0, 1
	addiu $t0, $t0, 1
1:	addiu $t0, $t0, 1
.endm
	li $t1, 1
	li $t2, -1
	jump_to j
	jump_to jal
	jump_to b
	jump_to bal
.irp register, $zero, $t1, $t2
	jump_to beq \register, $t1,
	jump_to bne \register, $t1,
	jump_to beqz \register,
	jump_to bnez \register,
	jump_to blez \register,
	jump_to bgtz \register,
	jump_to bltz \register,
	jump_to bgez \register,
	jump_to bltzal \register,
	jump_to bgezal \register,
	jump_to beql \register, $t1,
	jump_to bnel \register, $t1,
	jump_to beql \register, $zero,
	jump_to bnel \register, $zero,
	jump_to blezl \register,
	jump_to bgtzl \register,
	jump_to bltzl \register,
	jump_to bgezl \register,
	jump_to bltzall \register,
	jump_to bgezall \register,
.endr
	mtc1 $t1, $f0
	mtc1 $zero, $f2
	c.eq.s $f0, $f2
	jump_to bc1f
	jump_to bc1t
	jump_to bc1fl
	jump_to bc1tl
	c.eq.s $f0, $f0
	nop
	jump_to bc1f
	jump_to bc1t
	jump_to bc1fl
	jump_to bc1tl
	lui $t2, 0xA400
	li $t0, 1
	sw $t0, 0x18($t2) # The RSP's program does the same, the first time

	move $s0, $zero
	li $t0, 0x34000401 # Interrupts of the picture
	mtc0 $t0, $12
	nop
	nop

loop:
	addiu $s0, $s0, 1
store_counter:
	sw $s0, 0($s1)
load_counter:
	lw $s2, 0($s1)
	li $a0, 5
	move $s4, $s2
call_function:
	jal function
	move $a1, $s0
after_call_function:
	sw $v0, 4($s1)
call_stack:
	jal stack_function
	sw $s0, 16($sp) # Argument on the stack, in the delay slot
after_call_stack:
	sw $v0, 8($s1)
	move $s3, $zero
call_trap:
	syscall
after_call_trap:
	sw $s3, 12($s1)
call_recursive:
	jal recursive_function
	li $a0, 5
after_call_recursive:
	sw $v0, 16($s1)
not_taken_call:
	bltzal $zero, function # Never jumps
	nop
after_not_taken_call:
	move $s5, $zero
likely_call:
	bltzall $zero, function # Never jumps, and doesn't run the next instruction then
	li $s5, 1
after_likely_call:
	sw $s5, 20($s1)
	la $t9, pointer_function
call_pointer:
	jalr $t9
	nop
after_call_pointer:
	sw $v0, 24($s1)
call_page_function:
	jal page_function
	li $a0, 7
after_call_page_function:
	sw $v0, 0x38($s1)

	# The page of this function isn't in the virtual memory: the processor calls handle_memory first
	mtc0 $zero, $0
	lui $t0, 0xB000
	mtc0 $t0, $10
	mtc0 $zero, $2
	mtc0 $zero, $3
	nop
	tlbwi
	nop
	la $t9, mapped_function
	andi $t9, $t9, 0xFFF
	lui $t0, VIRTUAL >> 16
	or $t9, $t9, $t0
call_mapped:
	jalr $t9
	nop
after_call_mapped:
	sw $v0, 28($s1)
	lui $t0, VIRTUAL >> 16
store_mapped:
	sw $s0, 0x1080($t0) # DATA + $80
load_mapped:
	lw $t1, 0x1080($t0)

store_byte:
	sb $s0, 0x41($s1)
store_half:
	sh $s0, 0x46($s1)
store_double:
	sd $s0, 0x48($s1)
store_left:
	swl $s0, 0x51($s1) # 3 bytes: $51 to $53
store_right:
	swr $s0, 0x56($s1) # 3 bytes: $54 to $56
load_left:
	lwl $t0, 0x51($s1)
load_right:
	lwr $t0, 0x56($s1)
load_double:
	ld $t0, 0x48($s1)
	mtc1 $s0, $f4
	cvt.s.w $f4, $f4
	add.s $f6, $f4, $f4
store_fraction:
	swc1 $f6, 0x58($s1)
load_fraction:
	lwc1 $f10, 0x58($s1)
	cvt.d.s $f8, $f6
store_double_fraction:
	sdc1 $f8, 0x60($s1)
	lui $t2, 0xA031
store_uncached:
	sw $s0, 0x70($t2) # DATA + $70, without the cache
	lw $t0, 0x70($t2)

	# Copy of 16 bytes of the cartridge to DATA + $2000
	lui $t2, 0xA460
	li $t0, 0x00312000
	sw $t0, 0($t2)
	li $t0, 0x10001000
	sw $t0, 4($t2)
	li $t0, 15
start_copy:
	sw $t0, 12($t2)
1:	lw $t0, 16($t2)
	andi $t0, $t0, 3
	bnez $t0, 1b
	li $t0, 2
	sw $t0, 16($t2)

	# The RSP's program, from its start
	lui $t2, 0xA400
store_rsp:
	sw $s0, 0x10($t2)
	lui $t1, 0xA408
	sw $zero, 0($t1)
	lui $t2, 0xA404
	li $t0, 0x25 # Starts, without "broke", and doesn't stop after each instruction
start_rsp:
	sw $t0, 0x10($t2)
1:	lw $t0, 0x10($t2)
	andi $t0, $t0, 1
	beqz $t0, 1b
	nop

	# The checks change the period of the timer (0: no timer)
	lw $t0, 0x30($s1)
	lw $t1, 0x34($s1)
	beq $t0, $t1, 2f
	nop
	sw $t0, 0x34($s1)
	li $t1, 0x34000401
	beqz $t0, 1f
	nop
	mfc0 $t1, $9
	addu $t1, $t1, $t0
	mtc0 $t1, $11
	li $t1, 0x34008401
1:	mtc0 $t1, $12
	nop
	nop
2:	b loop
	nop

.text
# $v0 = $a0 + 11
function:
	addiu $sp, $sp, -24
	sw $ra, 16($sp)
call_sub:
	jal sub_function
	addiu $a0, $a0, 10
after_call_sub:
	lw $ra, 16($sp)
	nop
	jr $ra
	addiu $sp, $sp, 24
	.word 0xFFFFFFFF, 0xFFFFFFFF # Not used: SD RA, -1(RA)

sub_function:
	move $v0, $a0
	addiu $v0, $v0, 1
	jr $ra
	nop
	.word 0xFFFFFFFF, 0xFFFFFFFF

stack_function:
	lw $v0, 16($sp)
	nop
	jr $ra
	addiu $v0, $v0, 2

# $v0 = 1 + 2 + ... + $a0
recursive_function:
	addiu $sp, $sp, -24
	sw $ra, 16($sp)
	sw $a0, 20($sp)
	blez $a0, 1f
	move $v0, $zero
call_self:
	jal recursive_function
	addiu $a0, $a0, -1
after_call_self:
	lw $a0, 20($sp)
	addu $v0, $v0, $a0
1:	lw $ra, 16($sp)
	nop
	jr $ra
	addiu $sp, $sp, 24

pointer_function:
	jr $ra
	li $v0, 0x1234

# Runs at VIRTUAL
mapped_function:
	addiu $sp, $sp, -8
	sd $ra, 0($sp)
call_in_mapped:
	bltzal $sp, mapped_sub_function # Always jumps: $sp is negative
	li $v0, 0x4321
after_call_in_mapped:
	ld $ra, 0($sp)
	jr $ra
	addiu $sp, $sp, 8
mapped_sub_function:
	jr $ra
	addiu $v0, $v0, 1

vector:
	lui $k0, %hi(handle_exception)
	addiu $k0, $k0, %lo(handle_exception)
	jr $k0
	nop
vector_memory:
	lui $k0, %hi(handle_memory)
	addiu $k0, $k0, %lo(handle_memory)
	jr $k0
	nop

handle_exception:
	lui $k0, DATA >> 16
	sd $at, 0x200($k0)
	sd $t0, 0x208($k0)
	sd $t1, 0x210($k0)
	mfc0 $t0, $13
	mfc0 $k1, $14
	andi $at, $t0, 0x7C
	addiu $at, $at, -(8 << 2)
	bnez $at, handle_interrupt
	nop
handle_trap:
	addiu $s3, $s3, 1
	addiu $k1, $k1, 4
	b end_handler
	mtc0 $k1, $14
handle_interrupt:
	andi $at, $t0, 0x400
	beqz $at, 1f
	lui $t1, 0xA440
handle_vblank:
	sw $zero, 0x10($t1) # End of the interrupt
	lw $at, 0($s7)
	addiu $at, $at, 1
	sw $at, 0($s7)
1:	andi $at, $t0, 0x8000
	beqz $at, end_handler
	nop
handle_timer:
	lw $at, 0x30($k0) # Period. (The checks can have changed it to 0: then it will be a long time)
	bnez $at, 1f
	mfc0 $t1, $9
	addiu $at, $zero, -1
1:	addu $t1, $t1, $at
	mtc0 $t1, $11
	lw $at, 4($s7)
	addiu $at, $at, 1
	sw $at, 4($s7)
end_handler:
	ld $at, 0x200($k0)
	ld $t0, 0x208($k0)
	ld $t1, 0x210($k0)
	eret

# The virtual memory has nothing at this address: adds the 2 pages
handle_memory:
	la $k0, mapped_function
	srl $k0, $k0, 12
	andi $k0, $k0, 0xFFFF
	sll $k0, $k0, 6
	ori $k0, $k0, 0x1F
	mtc0 $k0, $2
	li $k0, ((DATA & 0x1FFFFFFF) >> 6) | 0x1F
	mtc0 $k0, $3
	nop
	tlbwi
	nop
	nop
end_handle_memory:
	eret

# $v0 = $a0 + 10. The jump is the last instruction of 4 KB: the emulation looks for interrupts there, before the next instruction.
.section .page, "ax"
	.space 4096 - 12
page_function:
	addiu $sp, $sp, -24
	sw $ra, 16($sp)
call_page_sub:
	jal page_sub_function
	addiu $a0, $a0, 10
after_call_page_sub:
	lw $ra, 16($sp)
	nop
	jr $ra
	addiu $sp, $sp, 24
page_sub_function:
	jr $ra
	move $v0, $a0

.section .rodata
.align 2
# Same order as DebuggerChecker::Label
labels:
	.word loop, store_counter, load_counter, call_function, after_call_function, call_stack, after_call_stack, call_trap, after_call_trap
	.word call_recursive, after_call_recursive, not_taken_call, after_not_taken_call, likely_call, after_likely_call
	.word call_pointer, after_call_pointer, call_mapped, after_call_mapped, store_mapped, load_mapped
	.word store_byte, store_half, store_double, store_left, store_right, load_left, load_right, load_double
	.word store_fraction, load_fraction, store_double_fraction, store_uncached, start_copy, store_rsp, start_rsp
	.word function, call_sub, after_call_sub, sub_function, stack_function, recursive_function, call_self, after_call_self, pointer_function
	.word mapped_function, call_in_mapped, after_call_in_mapped, mapped_sub_function
	.word handle_exception, handle_trap, handle_interrupt, handle_vblank, handle_timer, end_handler, handle_memory, end_handle_memory
	.word call_page_function, after_call_page_function, page_function, call_page_sub, after_call_page_sub
	.word rsp_loop - debug_rsp, rsp_call - debug_rsp, rsp_after_call - debug_rsp, rsp_store - debug_rsp, rsp_pair - debug_rsp
	.word rsp_store_vector - debug_rsp, rsp_copy - debug_rsp, rsp_end - debug_rsp, rsp_function - debug_rsp
labels_end:

.section .rsp, "a"
.align 4
# The RSP's program. $10: number, $20: a vector
debug_rsp:
	lw $4, 0x10($0)
	lw $5, 0x18($0)
	bnez $5, rsp_all_accesses
	nop
rsp_start:
	addiu $5, $0, 3
rsp_loop:
	addiu $5, $5, -1
	bnez $5, rsp_loop
	addiu $6, $5, 1
rsp_call:
	.word 0x0C000000 + (rsp_function - debug_rsp) / 4 # JAL: the program is at the start of the RSP's memory
	addiu $4, $4, 1
rsp_after_call:
rsp_store:
	sw $2, 0x14($0)
	.word 0xC8012002 # LQV V01[0], $20(ZERO)
	nop
	nop
	nop
	nop
rsp_pair:
	.word 0x4A0108D0 # VADD V03, V01, V01, at the same time as the next instruction
	addiu $7, $0, 0x30
	nop
	nop
	nop
	nop
rsp_store_vector:
	.word 0xE8E32000 # SQV V03[0], (A3)
	.word 0xE8E30901 # SSV V03[2], $2(A3)
	# Copy of the 32 bytes at $20 to DATA + $3000
	addiu $7, $0, 0x20
	mtc0 $7, $0
	lui $7, 0x0031
	ori $7, $7, 0x3000
	mtc0 $7, $1
	addiu $7, $0, 31
rsp_copy:
	mtc0 $7, $3
1:	mfc0 $7, $6
	bnez $7, 1b
	nop
rsp_end:
	break
	nop
rsp_function:
	addiu $2, $4, 5
	jr $31
	nop

rsp_all_accesses:
	addiu $6, $0, 0x80
	lb $7, 1($6)
	lbu $7, -1($6)
	lh $7, 2($6)
	lhu $7, 5($6)
	lw $7, 7($6)
	sb $7, 3($6)
	sh $7, -3($6)
	sw $7, 9($6)
.irp type, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11
.irp element, 0, 5
	.word 0xC8000000 | (6 << 21) | (8 << 16) | (\type << 11) | (\element << 7) | 1 # LBV, LSV... V08[element], 1 * size(A2)
	.word 0xE8000000 | (6 << 21) | (8 << 16) | (\type << 11) | (\element << 7) | 0x7E # SBV... -2 * size
	nop
	addiu $6, $6, 3
.endr
.endr
	addiu $8, $0, 1
	addiu $9, $0, -1
	jump_to b
	jump_to bal
.irp register, $0, $8, $9
	jump_to beq \register, $8,
	jump_to bne \register, $8,
	jump_to beq \register, $0,
	jump_to bne \register, $0,
	jump_to blez \register,
	jump_to bgtz \register,
	jump_to bltz \register,
	jump_to bgez \register,
	jump_to bltzal \register,
	jump_to bgezal \register,
.endr
	sw $0, 0x18($0)
	.word 0x08000000 + (rsp_start - debug_rsp) / 4 # J
	nop
.align 4
debug_rsp_end:
