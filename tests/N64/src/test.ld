OUTPUT_ARCH(mips)
ENTRY(_start)
SECTIONS
{
	. = 0x80000400;
	.text : { *(.start) *(.text .text.*) }
	.page : ALIGN(4096) { *(.page) }
	.rodata : ALIGN(16) { *(.rodata .rodata.*) }
	.data : ALIGN(16) { *(.data .data.*) *(.sdata .sdata.*) }
	.rsp : ALIGN(16) { *(.rsp) }
	. = ALIGN(16);
	__bss_start = .;
	.bss : { *(.sbss .sbss.*) *(.bss .bss.*) *(COMMON) }
	. = ALIGN(16);
	__bss_end = .;
	/DISCARD/ : { *(.reginfo) *(.MIPS.abiflags) *(.pdr) *(.comment) *(.gnu.attributes) *(.note*) *(.eh_frame*) }
}
