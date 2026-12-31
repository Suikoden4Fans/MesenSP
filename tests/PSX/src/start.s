# Start of the test programs: the BIOS (or the emulator) has copied them to the RAM
	.set	noreorder
	.section .start, "ax"
	.global	_start
_start:
	mtc0	$zero, $12		# no interrupts: the programs look at I_STAT themselves
	nop
	nop
	la	$gp, _gp
	la	$sp, 0x801FFF00
	la	$t0, __bss_start
	la	$t1, __bss_end
1:	sltu	$t2, $t0, $t1
	beq	$t2, $zero, 2f
	nop
	sw	$zero, 0($t0)
	b	1b
	addiu	$t0, $t0, 4
2:	jal	main
	nop
3:	b	3b
	nop
