ENTRY(_start)
SECTIONS
{
	. = DEFINED(START) ? START : 0x8C010000;
	.text : { *(.text.start) *(.text*) *(.rodata*) }
	.data : { *(.data*) }
	.bss : { *(.bss*) *(COMMON) }
}
