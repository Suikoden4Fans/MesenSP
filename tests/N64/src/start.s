# The cartridge's boot program copies 1 MB to $80000400 and starts it here. Exceptions go to the function "exception".
.set noreorder
.set noat
.section .start, "ax"
.globl _start
_start:
	la $sp, 0x803F0000
	la $t0, __bss_start
	la $t1, __bss_end
1:	sltu $at, $t0, $t1
	beqz $at, 2f
	nop
	sw $zero, 0($t0)
	b 1b
	addiu $t0, $t0, 4
2:	# The same code for the 4 kinds of exceptions
	la $t0, vector
	li $t1, 0xA0000000
	li $t3, 4
3:	lw $t2, 0($t0)
	sw $t2, 0($t1)
	lw $t2, 4($t0)
	sw $t2, 4($t1)
	lw $t2, 8($t0)
	sw $t2, 8($t1)
	lw $t2, 12($t0)
	sw $t2, 12($t1)
	addiu $t3, $t3, -1
	bnez $t3, 3b
	addiu $t1, $t1, 0x80
	li $t0, 0x80000000
	li $t3, 32
4:	cache 0x10, 0($t0)
	addiu $t3, $t3, -1
	bnez $t3, 4b
	addiu $t0, $t0, 32
	li $t0, 0x34000000 # Both coprocessors, 32 registers for fractions
	mtc0 $t0, $12
	nop
	nop
	jal main
	nop
5:	b 5b
	nop

vector:
	lui $k0, %hi(exception)
	addiu $k0, $k0, %lo(exception)
	jr $k0
	nop

# Counts the exceptions: exception_count, exception_cause, exception_address. Then continues after the instruction, except for
# interrupts.
.globl exception
exception:
	la $k0, exception_count
	lw $k1, 0($k0)
	addiu $k1, $k1, 1
	sw $k1, 0($k0)
	mfc0 $k1, $13
	sw $k1, 4($k0)
	mfc0 $k1, $14
	sw $k1, 8($k0)
	lw $k1, 4($k0)
	andi $k1, $k1, 0x7C
	beqz $k1, 1f
	nop
	mfc0 $k1, $14
	addiu $k1, $k1, 4
	mtc0 $k1, $14
	b 2f
	nop
1:	mtc0 $zero, $11 # The timer: no other interrupt soon
	mfc0 $k1, $9
	addiu $k1, $k1, -1
	mtc0 $k1, $11
2:	nop
	nop
	eret

.data
.align 4
.globl exception_count
exception_count: .word 0
.globl exception_cause
exception_cause: .word 0
.globl exception_address
exception_address: .word 0
