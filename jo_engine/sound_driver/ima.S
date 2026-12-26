/*
** The inner loop of the IMA ADPCM decoder of the sound driver (see driver.c): the longest work of the 68000. Each access to
** the sound RAM costs it about 6 cycles: as few words of instructions as possible in the loop
**
** const unsigned char *ima_pairs(const unsigned char *src, short *out, unsigned long bytes, ima_channel *state,
**                                unsigned long low_first, unsigned long skip)
**   src: the codes (2 per byte); out: the samples (bytes x 2, without wrapping); state: the sample, the address of the
**   entries of its step index, the bytes before the end of the group of the channel (low_first only: then skip bytes are
**   skipped, the group of the other channel of a WAV stereo file); low_first: the low code of each byte first (a WAV file),
**   else the high one
**   Returns the next code
** The table (JO_DRIVER_IMA_TABLE): a long per step index and code: the difference (bits 31-16), the address of the entries
** of the next step index
*/
#include "protocol.h"

    .text
    .globl  ima_pairs

/* A code x 4 (0 to 60) in a register: the sample in D0, the entries of the step index at A3; the output in A1 */
    .macro  IMA_CODE code
    move.l  0(%a3,\code\().w),%d7
    move.w  %d7,%a3
    swap    %d7
    add.w   %d7,%d0
    bvc.s   1f
    move.w  #0x7FFF,%d0
    tst.w   %d7
    bpl.s   1f
    not.w   %d0
1:  move.w  %d0,(%a1)+
    .endm

ima_pairs:
    movem.l %d2-%d7/%a2-%a5,-(%sp)
    move.l  44(%sp),%a0
    move.l  48(%sp),%a1
    move.l  52(%sp),%d4
    move.l  56(%sp),%a2
    move.l  64(%sp),%a4
    move.w  (%a2),%d0
    move.w  2(%a2),%a3
    moveq   #0x3C,%d2
    moveq   #0,%d5
    tst.l   60(%sp)
    beq.w   .Lhigh_next
    move.w  4(%a2),%a5
    add.l   %a0,%a5
    bra.s   .Llow_next
/* The end of a group (1 byte of 4): the codes of the other channel skipped */
.Llow_group:
    add.l   %a4,%a0
    lea     4(%a0),%a5
    bra.s   .Llow_codes
.Llow:
    move.b  (%a0)+,%d5
    cmp.l   %a0,%a5
    beq.s   .Llow_group
.Llow_codes:
    move.w  %d5,%d6
    add.w   %d6,%d6
    add.w   %d6,%d6
    and.w   %d2,%d6
    IMA_CODE %d6
    lsr.w   #2,%d5
    and.w   %d2,%d5
    IMA_CODE %d5
.Llow_next:
    dbra    %d4,.Llow
    sub.l   %a0,%a5
    move.w  %a5,4(%a2)
    bra.s   .Lend
.Lhigh_loop:
    move.b  (%a0)+,%d5
    move.w  %d5,%d6
    lsr.w   #2,%d6
    and.w   %d2,%d6
    IMA_CODE %d6
    add.w   %d5,%d5
    add.w   %d5,%d5
    and.w   %d2,%d5
    IMA_CODE %d5
.Lhigh_next:
    dbra    %d4,.Lhigh_loop
.Lend:
    move.w  %d0,(%a2)
    move.w  %a3,2(%a2)
    move.l  %a0,%d0
    movem.l (%sp)+,%d2-%d7/%a2-%a5
    rts
