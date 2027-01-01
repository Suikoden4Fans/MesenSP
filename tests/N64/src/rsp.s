# Program of the RSP: calculates with vectors of 8 numbers. The results are at $100 in its data memory.
.set noreorder
.set noat
.section .rsp, "a"

# The vector instructions aren't known by the assembler: see "Reality Signal Processor" in the N64brew wiki
.macro vector function, vd, vs, vt, element=0
	.word 0x4A000000 | (\element << 21) | (\vt << 16) | (\vs << 11) | (\vd << 6) | \function
.endm
.macro lqv vt, offset, base
	.word 0xC8000000 | (\base << 21) | (\vt << 16) | (4 << 11) | ((\offset / 16) & 127)
.endm
.macro sqv vt, offset, base
	.word 0xE8000000 | (\base << 21) | (\vt << 16) | (4 << 11) | ((\offset / 16) & 127)
.endm
.macro vsar vd, element
	vector 0x1D, \vd, 0, 0, \element
.endm
.equ VMULF, 0x00
.equ VMUDN, 0x06
.equ VMUDH, 0x07
.equ VMADH, 0x0F
.equ VADD, 0x10
.equ VSUB, 0x11
.equ VABS, 0x13
.equ VADDC, 0x14
.equ VGE, 0x23
.equ VMRG, 0x27
.equ VXOR, 0x2C
.equ VRCPL, 0x31
.equ VRCPH, 0x32

.align 4
.globl rsp_program
rsp_program:
	addiu $1, $0, 0
	addiu $2, $0, 0x100
	lqv 1, 0, 1
	lqv 2, 16, 1
	lqv 3, 32, 1
	vector VMULF, 4, 1, 2
	sqv 4, 0, 2
	vector VMUDH, 5, 1, 2
	vector VMADH, 5, 3, 3
	sqv 5, 16, 2
	vsar 6, 8
	sqv 6, 32, 2
	vsar 6, 9
	sqv 6, 48, 2
	vsar 6, 10
	sqv 6, 64, 2
	vector VADD, 7, 1, 2, 8 # + the first number of the second vector
	sqv 7, 80, 2
	vector VSUB, 7, 1, 2, 3 # Numbers 1, 1, 3, 3, 5, 5, 7, 7
	sqv 7, 96, 2
	vector VGE, 8, 1, 3
	sqv 8, 112, 2
	vector VMRG, 9, 1, 2
	sqv 9, 128, 2
	vector VXOR, 10, 1, 3
	sqv 10, 144, 2
	# 1 / the second number of the third vector
	vector VRCPH, 0, 11, 3, 8
	vector VRCPL, 1, 11, 3, 9
	vector VRCPH, 0, 11, 3, 8
	sqv 11, 160, 2
	# The other part of the processor: a sum, with a loop
	addiu $3, $0, 10
	addiu $4, $0, 0
1:	addu $4, $4, $3
	addiu $3, $3, -1
	bnez $3, 1b
	nop
	sw $4, 176($2)
	lh $5, 2($1)
	sw $5, 180($2)
	mfc0 $6, $4 # Status
	sw $6, 184($2)
	# Copies of 8 lines of 16 bytes to the RAM (16 bytes between them). The program doesn't wait for their end, but it gives each one more
	# than enough time: only one more can wait while another one isn't done.
	lw $7, 0xF0($1)
	li $8, 15 | (7 << 12) | (16 << 20)
	addiu $9, $2, 0
	addiu $10, $0, 4
3:	mtc0 $9, $0 # Address in the RSP's memory
	mtc0 $7, $1 # Address in the RAM
	mtc0 $8, $3 # Size: starts the copy to the RAM
	.rept 100
	vector VADD, 12, 12, 1
	.endr
	addiu $10, $10, -1
	addiu $7, $7, 0x100
	bnez $10, 3b
	addiu $9, $9, 0x10
2:	mfc0 $6, $6 # Is it still copying?
	bnez $6, 2b
	nop
	break
	nop
.globl rsp_program_end
rsp_program_end:

# Sends commands to the graphics chip, like the programs of the games, and needs some more time until its own end
.align 4
.globl rsp_commands_program
rsp_commands_program:
	lw $7, 0xF4($0)
	lw $8, 0xF8($0)
	addiu $9, $0, 1
	mtc0 $9, $11 # The commands are in the RAM
	mtc0 $7, $8 # Start
	mtc0 $8, $9 # End
	addiu $9, $0, 400
1:	addiu $9, $9, -1
	bnez $9, 1b
	nop
	break
	nop
.globl rsp_commands_program_end
rsp_commands_program_end:

.align 4
.globl rsp_data
rsp_data:
	.half 0x0001, 0x7FFF, 0x8000, 0x4000, 0xC000, 0x1234, 0xFFFF, 0x0100
	.half 0x0002, 0x7FFF, 0x8000, 0x2000, 0x2000, 0x5678, 0xFFFF, 0xFF00
	.half 0x0003, 0x0100, 0x7000, 0x4000, 0x0000, 0x2222, 0x0001, 0x7777
.globl rsp_data_end
rsp_data_end:
