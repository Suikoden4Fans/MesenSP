#!/bin/sh
# Assembles the test programs (the results are in the repository): needs binutils for m68k and pasmo.
cd "$(dirname "$0")" || exit 1
m68k-linux-gnu-as -m68000 --register-prefix-optional -o /tmp/arcade-main.o main.s &&
m68k-linux-gnu-ld -Ttext 0 --oformat binary -o main.bin /tmp/arcade-main.o &&
ls -la main.bin
[ -f sound.asm ] && pasmo sound.asm sound.bin && ls -la sound.bin
[ -f qsound.asm ] && pasmo qsound.asm qsound.bin && ls -la qsound.bin
exit 0
