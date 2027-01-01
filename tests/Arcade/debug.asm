; Program for the Z80 that the checks of the debugger use (tools/debugger-check/m68k-z80.h).
; Assembled by build.sh (pasmo): for the boards with a YM2151 (QSOUND = 0), for the ones with a QSound chip (QSOUND = 1), and for the Mega
; Drive (MEGADRIVE = 1, QSOUND = 1)

IF MEGADRIVE
RAM		equ $1000
STACK		equ $1FFE
COMMAND		equ $1F00	; RAM that the 68000 also sees
ELSE
IF QSOUND
RAM		equ $F000
STACK		equ $FFFE
COMMAND		equ $C000	; RAM that the 68000 also sees
ELSE
RAM		equ $D000
STACK		equ $D7FE
COMMAND		equ $F008
ENDIF
ENDIF

VALUE		equ RAM		; .w: number of loops
SUM		equ RAM + 2	; VALUE + 3
INTERRUPTS	equ RAM + 4	; .w
LAST_COMMAND	equ RAM + 6

	org 0
	di
	im 1
	ld sp, STACK
	jp start

	org $10			; RST $10
	inc a
	ret

	org $38
interrupt:
	push af
	push hl
	ld hl, (INTERRUPTS)
	inc hl
	ld (INTERRUPTS), hl
IF QSOUND
ELSE
	ld a, $14		; Timer A: clear the flag and go on
	ld ($F000), a
	ld a, $15
	ld ($F001), a
ENDIF
IF MEGADRIVE
	push bc			; The interrupt is requested during a complete line
	ld b, 25
wait:
	djnz wait
	pop bc
ENDIF
	pop hl
	pop af
	ei
	reti

	org $66
	retn

start:
	ld hl, 0
	ld (INTERRUPTS), hl
	ld ix, RAM + $10
IF QSOUND
ELSE
	ld hl, timer
	ld b, 4
set_timer:
	ld a, (hl)
	ld ($F000), a
	inc hl
	ld a, (hl)
	ld ($F001), a
	inc hl
	djnz set_timer
ENDIF
	ld hl, 0
	ei

loop:
	inc hl
store_value:
	ld (VALUE), hl
	ld a, l
call_function:
	call function
after_call_function:
	ld (SUM), a
call_rst:
	rst $10
after_call_rst:
	ld a, (COMMAND)
	ld (LAST_COMMAND), a
	push hl
	ld hl, RAM
	ld de, RAM + $20
	ld bc, 8
block:
	ldir
after_block:
	pop hl
prefixed:
	ld (ix + 2), $5A
	bit 3, (ix + 2)
loop_end:
	jr loop

function:
	add a, 2
call_sub:
	call sub_function
after_call_sub:
	ret

sub_function:
	inc a
	ret

IF QSOUND
ELSE
timer:
	defb $10, $C0, $11, $00, $14, $15, $14, $15	; 256 steps of 64 clocks: about 218 times in a second
ENDIF

	org $200		; The addresses that the checks need
	defw loop, store_value, call_function, after_call_function, call_rst, after_call_rst, block, after_block, prefixed, loop_end
	defw function, call_sub, after_call_sub, sub_function, interrupt
