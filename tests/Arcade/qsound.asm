; Test program for the Z80 of the boards with the QSound chip: some instructions of each kind (gen.py encrypts them like the chip of the
; board expects it), the timer's interrupt, the commands of the 68000, and the sound steps that gen.py writes at $1000.
; Assembled by build.sh (pasmo)

QSOUND		equ $D000	; Value (2 bytes), then the register
READY		equ $D007
BANK		equ $D003

SHARED		equ $C000	; The 68000 writes here (at $F18001)
COMMAND		equ $C000
RESULTS		equ $F000	; The 68000 can also read this (at $F1E001)
TICKS		equ $F100
WAIT		equ $F102
COMMAND_COUNT	equ $F104
LAST_COMMAND	equ $F106
DONE		equ $F107
LOOPS		equ $F108
READY_LOOPS	equ $F10A
COMMANDS	equ $F110
SCRATCH		equ $F300

	org 0
	di
	im 1
	ld sp, $FFFE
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
	pop hl
	pop af
	ei
	reti

start:
	ld hl, $F000
	ld de, $F001
	ld bc, $0F00
	ld (hl), 0
	ldir

; Instructions
	ld hl, RESULTS
	ld ix, SCRATCH
	ld iy, SCRATCH + $20
	ld (ix + 1), $5A
	ld a, (ix + 1)
	call save
	ld (iy - 3), $A5
	ld a, (SCRATCH + $1D)
	call save
	set 2, (ix + 1)
	res 4, (ix + 1)
	ld a, (ix + 1)
	call save
	or a
	rl (iy - 3)
	ld a, (iy - 3)
	call save
	ld b, 3
	sla b
	ld a, b
	call save
	ld de, $1234
	push de
	pop ix
	inc ix
	push ix
	pop de
	ld a, e
	call save
	ld a, ixh
	call save
	ld iyl, $77
	ld a, iyl
	call save
	ld bc, $4321
	ld (SCRATCH + 8), bc
	ld de, (SCRATCH + 8)
	ld a, d
	call save
	neg
	call save
	ld a, $37
	ld (SCRATCH + 9), a
	push hl
	ld hl, SCRATCH + 9
	rrd
	pop hl
	call save
	ld a, (data)
	call save
	push hl
	ld hl, data + 1
	ld a, (hl)
	pop hl
	call save
	push hl
	ld hl, data
	ld de, SCRATCH + $40
	ld bc, 8
	ldir
	pop hl
	ld a, (SCRATCH + $47)
	call save
	ex de, hl
	ld hl, $0FFF
	ld bc, $0001
	adc hl, bc
	ld a, h
	ex de, hl
	call save
	ld a, $99
	add a, $01
	daa
	call save
	ld a, 1
	ld (BANK), a
	ld a, ($8000)
	call save
	ld a, ($BFFF)
	call save
	ld a, 0
	ld (BANK), a
	ld a, ($8000)
	call save
	ei

	ld hl, $1000
next:
	call poll
	ld a, (hl)
	inc hl
	or a
	jr z, finished
	dec a
	jr z, op_write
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
	jr next

finished:
	ld a, 1
	ld (DONE), a
finished_loop:
	call poll
	jr finished_loop

op_write:			; Value (high, low), register
	ld a, (READY)
	rlca
	jr c, is_ready
	ld bc, (READY_LOOPS)
	inc bc
	ld (READY_LOOPS), bc
	jr op_write
is_ready:
	ld a, (hl)
	inc hl
	ld (QSOUND), a
	ld a, (hl)
	inc hl
	ld (QSOUND + 1), a
	ld a, (hl)
	inc hl
	ld (QSOUND + 2), a
	jr next

save:
	ld (hl), a
	inc hl
	ret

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
	ld a, (COMMAND + $FFF)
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

data:
	db $12, $34, $56, $78, $9A, $BC, $DE, $F0
program_end:
