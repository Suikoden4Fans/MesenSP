#!/bin/sh
# Assembles the test programs (the results are in the repository): needs binutils for m68k and pasmo.
cd "$(dirname "$0")" || exit 1
for name in main debug; do
	m68k-linux-gnu-as -m68000 --register-prefix-optional -o /tmp/arcade-$name.o $name.s &&
	m68k-linux-gnu-ld -e 0 -Ttext 0 --oformat binary -o $name.bin /tmp/arcade-$name.o || exit 1
	chmod -x $name.bin
done
pasmo sound.asm sound.bin &&
pasmo qsound.asm qsound.bin &&
pasmo -E MEGADRIVE=0 -E QSOUND=0 debug.asm debug-sound.bin &&
pasmo -E MEGADRIVE=0 -E QSOUND=1 debug.asm debug-qsound.bin &&
ls -la ./*.bin || exit 1

#The same program for the Mega Drive
pasmo -E MEGADRIVE=1 -E QSOUND=1 debug.asm /tmp/debug-megadrive.bin &&
m68k-linux-gnu-as -m68000 --register-prefix-optional --defsym MEGADRIVE=1 -I /tmp -o /tmp/debug-megadrive.o debug.s &&
m68k-linux-gnu-ld -e 0 -Ttext 0 --oformat binary -o ../MD/debugger/debug.md /tmp/debug-megadrive.o &&
chmod -x ../MD/debugger/debug.md &&
ls -la ../MD/debugger/debug.md
