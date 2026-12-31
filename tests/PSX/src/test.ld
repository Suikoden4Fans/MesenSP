/* PS-X EXE: at $80010000, like most programs. build.py writes the header. */
ENTRY(_start)
SECTIONS
{
	. = 0x80010000;
	.text : { *(.start) *(.text .text.*) }
	.rodata : { *(.rodata .rodata.*) }
	.data : { *(.data .data.* .sdata .sdata.*) . = ALIGN(4); }
	_gp = 0x80018000;
	__bss_start = .;
	.bss (NOLOAD) : { *(.sbss .sbss.* .bss .bss.* COMMON .scommon) . = ALIGN(4); }
	__bss_end = .;
	/DISCARD/ : { *(.reginfo) *(.MIPS.abiflags) *(.comment) *(.pdr) *(.gnu.attributes) *(.note*) *(.eh_frame*) *(.mdebug*) }
}
