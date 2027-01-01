| Program for the 68000 that the checks of the debugger use (tools/debugger-check/m68k-z80.h): calls, exceptions, interrupts and accesses to
| the memory. Assembled by build.sh: m68k-linux-gnu-as -m68000 --register-prefix-optional
| With --defsym MEGADRIVE=1: a cartridge for the Mega Drive (tests/MD/debugger/debug.md)

	.ifdef	MEGADRIVE
	.equ	GRAPHICS, 0xFF9008
	.equ	SWITCHES, 0xA10002
	.equ	COMMAND, 0xA01F00     | In the RAM of the Z80
	.else
	.equ	GRAPHICS, 0x900008
	.equ	SWITCHES, 0x80001A
	.equ	COMMAND, 0x800181
	.endif

	.equ	COUNTER, 0xFF8000     | .l: number of loops
	.equ	RESULT, 0xFF8004      | .l
	.equ	BYTES, 0xFF8008       | .l: only the third byte changes
	.equ	FRAMES, 0xFF8010
	.equ	TRAPS, 0xFF8012
	.equ	LINES, 0xFF8014       | Interrupts for a line (only on the boards that have them)
	.equ	STACK_RESULT, 0xFF8018

	.text
	.long	0xFFFF00, start
	.rept	24
	.long	exception
	.endr
	.long	handle_vblank         | IRQ 2
	.long	exception
	.long	handle_line           | IRQ 4
	.long	exception
	.ifdef	MEGADRIVE
	.long	handle_vblank
	.else
	.long	handle_line           | IRQ 6
	.endif
	.long	exception
	.long	handle_trap           | TRAP #0
	.rept	31
	.long	exception
	.endr
	.ifdef	MEGADRIVE
	.ascii	"SEGA MEGA DRIVE (C)TEST 2027.JAN"
	.ascii	"DEBUGGER TEST PROGRAM                           "
	.ascii	"DEBUGGER TEST PROGRAM                           "
	.ascii	"GM 00000000-00"
	.word	0
	.ascii	"J               "
	.long	0, 0x1FFFF, 0xFF0000, 0xFFFFFF
	.ascii	"                                                                "
	.ascii	"JUE             "
	.org	0x400
	.else
	.rept	192
	.long	exception
	.endr
	.endif

| The addresses that the checks need: at $400
labels:
	.long	loop, store_counter, load_counter, call_function, after_call_function, call_stack, after_call_stack
	.long	call_trap, after_call_trap, call_repeated, after_call_repeated, store_byte, store_graphics, send_command
	.long	function, call_sub, after_call_sub, sub_function, stack_function, handle_trap, handle_vblank, call_pointer, after_call_pointer
	.long	store_twice, read_switches, loop_end

exception:
	stop	#0x2700
	bra.s	exception

start:
	move.w	#0x2700, sr
	lea	0xFF0000, a0
	move.w	#0x3FBF, d0           | Not the stack
1:
	clr.l	(a0)+
	dbra	d0, 1b
	.ifdef	MEGADRIVE
	move.b	0xA10001, d0
	andi.b	#0x0F, d0
	beq.s	1f
	move.l	#0x53454741, 0xA14000  | "SEGA"
1:
	move.w	#0x100, 0xA11100      | The Z80 stops, and its program is copied
	move.w	#0x100, 0xA11200
1:
	btst	#0, 0xA11100
	bne.s	1b
	lea	z80_program(pc), a0
	lea	0xA00000, a1
	move.w	#z80_end - z80_program - 1, d0
1:
	move.b	(a0)+, (a1)+
	dbra	d0, 1b
	move.w	#0, 0xA11200
	moveq	#50, d0
1:
	dbra	d0, 1b
	move.w	#0, 0xA11100
	move.w	#0x100, 0xA11200
	move.w	#0x8004, 0xC00004
	move.w	#0x8174, 0xC00004     | Picture, and the interrupt at its end
	move.w	#0x8C81, 0xC00004     | 320 x 224
	move.w	#0x8F02, 0xC00004
	.endif
	moveq	#0, d4
	lea	function(pc), a3
	move.w	#0x2000, sr

loop:
	addq.l	#1, d4
store_counter:
	move.l	d4, COUNTER
	nop
load_counter:
	move.l	COUNTER, d0
call_function:
	bsr.w	function              | d0 + 11
after_call_function:
	move.l	d0, RESULT
	move.l	d4, -(sp)
call_stack:
	jsr	stack_function            | The argument is on the stack
after_call_stack:
	addq.l	#4, sp
	move.l	d2, STACK_RESULT
call_trap:
	trap	#0
after_call_trap:
	moveq	#2, d5
call_repeated:
	bsr.s	sub_function
after_call_repeated:
	dbra	d5, call_repeated
call_pointer:
	jsr	(a3)
after_call_pointer:
	nop
store_byte:
	move.b	d4, BYTES + 2
store_graphics:
	move.w	d4, GRAPHICS
store_twice:
	movem.l	d0-d3, 0xFF8040
read_switches:
	move.w	SWITCHES, d6
	.ifdef	MEGADRIVE
	move.w	#0x100, 0xA11100      | The 68000 can only use the RAM while the Z80 is stopped
1:
	btst	#0, 0xA11100
	bne.s	1b
	.endif
send_command:
	move.b	d4, COMMAND           | For the Z80
	.ifdef	MEGADRIVE
	move.w	#0, 0xA11100
	.endif
loop_end:
	bra	loop

function:
	addq.l	#5, d0
call_sub:
	bsr.s	sub_function
after_call_sub:
	addq.l	#1, d0
	rts

sub_function:
	addq.l	#4, d0
	addq.l	#1, d0
	rts

stack_function:
	move.l	4(sp), d2
	addq.l	#2, d2
	rts

handle_trap:
	addq.w	#1, TRAPS
	moveq	#77, d3
	rte

handle_vblank:
	addq.w	#1, FRAMES
	rte

handle_line:
	addq.w	#1, LINES
	rte

	.ifdef	MEGADRIVE
z80_program:
	.incbin	"debug-megadrive.bin"
z80_end:
	.endif
