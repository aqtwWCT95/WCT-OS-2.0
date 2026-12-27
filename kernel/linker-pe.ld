ENTRY(_start)
SECTIONS {
    . = 0x800000;
    .text ALIGN(4096) : { KEEP(*(.multiboot2)) *(.text .text.*) }
    .rdata ALIGN(4096) : { *(.rdata .rdata.*) }
    .rodata ALIGN(4096) : { *(.rodata .rodata.*) }
    .data ALIGN(4096) : { *(.data .data.*) }
    .bss ALIGN(4096) : { *(COMMON) *(.bss .bss.*) }
    . = ALIGN(4096);
    kernel_end = .;
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
