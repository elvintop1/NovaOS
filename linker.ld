ENTRY(_start)

SECTIONS
{
	. = 1M;

	.multiboot ALIGN(4K) :
	{
		KEEP(*(.multiboot))
	}

	.text ALIGN(4K) :
	{
		*(.text*)
	}

	.rodata ALIGN(4K) :
	{
		*(.rodata*)
	}

	.init_array ALIGN(4K) :
	{
		init_array_start = .;
		KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*)))
		KEEP(*(.init_array))
		init_array_end = .;
	}

	.data ALIGN(4K) :
	{
		*(.data*)
	}

	.bss ALIGN(4K) :
	{
		*(COMMON)
		*(.bss*)
	}

	kernel_end = .;

	/DISCARD/ :
	{
		*(.eh_frame*)
		*(.comment*)
		*(.note*)
	}
}
