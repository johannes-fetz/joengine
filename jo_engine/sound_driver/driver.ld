/* The sound driver of the 68000: from the address 0 of the sound RAM, below the mailbox (protocol.h). build.sh gives
   DRIVER_MAILBOX, DRIVER_VARIABLES (after the table of the IMA ADPCM decoder: its address + 89 x 16 x 4) and DRIVER_STACK
   (128 bytes below JO_DRIVER_AREA_END) */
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
    .bss DRIVER_VARIABLES (NOLOAD) : { *(.bss) *(.bss.*) *(COMMON) }
    __variables_end = .;
    /DISCARD/ : { *(.comment) *(.eh_frame) *(.note*) }
}
ASSERT(__driver_end <= DRIVER_MAILBOX, "The sound driver is too big: it overlaps the mailbox")
ASSERT(__variables_end <= DRIVER_STACK, "The variables of the sound driver overlap its stack")
