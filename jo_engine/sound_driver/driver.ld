/* The sound driver of the 68000: from the address 0 of the sound RAM, below the mailbox (protocol.h) */
OUTPUT_FORMAT("elf32-m68k")
ENTRY(_start)
SECTIONS
{
    . = 0;
    .vectors : { KEEP(*(.vectors)) }
    .text : { *(.text) *(.text.*) }
    .rodata : { *(.rodata) *(.rodata.*) }
    .data : { *(.data) *(.data.*) }
    __driver_end = .;
    /* (the variables after the table of the IMA ADPCM decoder: 0x1000 + 89 x 16 x 4) */
    .bss 0x2640 (NOLOAD) : { *(.bss) *(.bss.*) *(COMMON) }
    __variables_end = .;
    /DISCARD/ : { *(.comment) *(.eh_frame) *(.note*) }
}
ASSERT(__driver_end <= 0x0B00, "The sound driver is too big: it overlaps the mailbox (0x0B00)")
/* (and 128 bytes of stack below JO_DRIVER_AREA_END) */
ASSERT(__variables_end <= 0x2780, "The variables of the sound driver overlap its stack (0x2780 - 0x27FF)")
