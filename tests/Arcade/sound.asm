; Test program for the Z80 of the boards with a YM2151 and an OKI 6295: runs the steps that gen.py writes at $1000.
; Assembled by build.sh (pasmo)

YM_ADDRESS	equ $F000
YM_DATA		equ $F001
OKI		equ $F002
BANK		equ $F004
OKI_RATE	equ $F006
COMMAND		equ $F008
FADE		equ $F00A

RESULTS		equ $D000	; to $D5FF
TICKS		equ $D600	; Number of timer interrupts
WAIT		equ $D602
COMMAND_COUNT	equ $D604
LAST_COMMAND	equ $D606
DONE		equ $D607
LOOPS		equ $D608	; Number of loops of "wait"
COMMANDS	equ $D610	; The last 64 commands of the 68000: value, fade, ticks

	org 0
	di
	im 1
	ld sp, $D7FE
	jp start

	org $38
	push af
	push hl
	ld hl, (TICKS)
	inc hl
	ld (TICKS), hl
	ld hl, (WAIT)
	ld a, h
	or l
	jr z, no_wait
	dec hl
	ld (WAIT), hl
no_wait:
	ld a, $14		; Timer A: clear the flag and go on
	ld (YM_ADDRESS), a
	ld a, $15
	ld (YM_DATA), a
	pop hl
	pop af
	ei
	reti

	org $66
	retn

start:
	ld hl, $D000
	ld de, $D001
	ld bc, $07F0
	ld (hl), 0
	ldir

	ld d, $10		; Timer A: 1024 - 900 steps of 64 clocks
	ld e, 900 / 4
	call write_ym
	ld d, $11
	ld e, 900 & 3
	call write_ym
	ld d, $14
	ld e, $15
	call write_ym
	ei

	ld hl, $1000
	ld ix, RESULTS
next:
	call poll
	ld a, (hl)
	inc hl
	or a
	jr z, finished
	dec a
	jr z, op_ym
	dec a
	jr z, op_oki
	dec a
	jr z, op_wait
	dec a
	jr z, op_oki_rate
	dec a
	jp z, op_bank
	dec a
	jp z, op_read_oki
	dec a
	jp z, op_wait_command
	jp next

finished:
	ld a, 1
	ld (DONE), a
finished_loop:
	call poll
	jr finished_loop

op_ym:
	ld d, (hl)
	inc hl
	ld e, (hl)
	inc hl
	call write_ym
	jp next

op_oki:
	ld a, (hl)
	inc hl
	ld (OKI), a
	jp next

op_wait:
	ld e, (hl)
	inc hl
	ld d, (hl)
	inc hl
	ld (WAIT), de
wait_loop:
	call poll
	ld bc, (LOOPS)
	inc bc
	ld (LOOPS), bc
	ld a, (WAIT)
	ld b, a
	ld a, (WAIT + 1)
	or b
	jr nz, wait_loop
	jp next

op_oki_rate:
	ld a, (hl)
	inc hl
	ld (OKI_RATE), a
	jp next

op_bank:
	ld a, (hl)
	inc hl
	ld (BANK), a
	ld a, ($8000)
	call add_result
	ld a, ($BFFF)
	call add_result
	jp next

op_read_oki:
	ld a, (OKI)
	call add_result
	jp next

op_wait_command:		; Waits for a new command of the 68000
	ld a, (COMMAND_COUNT)
	ld b, a
wait_command_loop:
	call poll
	ld a, (COMMAND_COUNT)
	cp b
	jr z, wait_command_loop
	jp next

add_result:
	ld (ix + 0), a
	inc ix
	ret

; Register D = E. The interrupts also write registers.
write_ym:
	di
	ld a, d
	ld (YM_ADDRESS), a
	ld a, e
	ld (YM_DATA), a
busy:
	ld a, (YM_ADDRESS + 1)
	rlca
	jr c, busy
	ei
	ret

; Saves the new commands of the 68000
poll:
	push af
	push bc
	push hl
	ld a, (LAST_COMMAND)
	ld b, a
	ld a, (COMMAND)
	cp b
	jr z, same_command
	ld (LAST_COMMAND), a
	ld b, a
	ld a, (COMMAND_COUNT)
	and $3F
	add a, a
	add a, a
	ld l, a
	ld h, 0
	push de
	ld de, COMMANDS
	add hl, de
	pop de
	ld (hl), b
	inc hl
	ld a, (FADE)
	ld (hl), a
	inc hl
	ld a, (TICKS)
	ld (hl), a
	inc hl
	ld a, (TICKS + 1)
	ld (hl), a
	ld hl, COMMAND_COUNT
	inc (hl)
same_command:
	pop hl
	pop bc
	pop af
	ret
