/*
** The vectors of the 68000 and the start of the sound driver (see driver.c)
*/
#include "protocol.h"

    .section .vectors, "a"
    .long   JO_DRIVER_AREA_END      /* Initial stack pointer: the top of the variables */
    .long   _start                  /* Initial program counter */
    .rept   62
    .long   _trap                   /* The other exceptions: stop there */
    .endr

    .text
    .globl  _start
_start:
    move.w  #0x2700, %sr            /* No interrupt */
    jmp     driver_main
_trap:
    bra.s   _trap
