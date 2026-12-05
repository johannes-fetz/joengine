/*
** The inner loop of the IMA ADPCM decoder of the sound driver (see driver.c): about 80 cycles per sample
**
** const unsigned char *ima_pairs(const unsigned char *src, short *out, unsigned long bytes, ima_channel *state,
**                                unsigned long low_first, unsigned long skip)
**   src: the codes (2 per byte); out: the samples (bytes x 2, without wrapping); state: the sample, the step index x 64,
**   the bytes before the end of the group of the channel (low_first only: then skip bytes are skipped, the group of the
**   other channel of a WAV stereo file); low_first: the low code of each byte first (a WAV file), else the high one
**   Returns the next code
** The table (JO_DRIVER_IMA_TABLE): a long per step index and code: the difference (bits 31-16), the next step index x 64
*/
#include "protocol.h"

    .text
    .globl  ima_pairs

/* A code x 4 in D6 (bits 5-2): the sample in D0, the step index x 64 in D1; the output in A1 */
    .macro  IMA_CODE
    and.w   #0x3C,%d6
    add.w   %d1,%d6
    move.l  0(%a2,%d6.w),%d7
    move.w  %d7,%d1
    swap    %d7
    add.w   %d7,%d0
    bvc.s   1f
    move.w  #0x7FFF,%d0
    tst.w   %d7
    bpl.s   1f
    move.w  #0x8000,%d0
1:  move.w  %d0,(%a1)+
    .endm

ima_pairs:
    movem.l %d2-%d7/%a2-%a5,-(%sp)
    move.l  44(%sp),%a0
    move.l  48(%sp),%a1
    move.l  52(%sp),%d4
    move.l  56(%sp),%a3
    move.l  64(%sp),%a4
    move.w  (%a3),%d0
    move.w  2(%a3),%d1
    lea     JO_DRIVER_IMA_TABLE,%a2
    moveq   #0,%d5
    tst.l   60(%sp)
    beq.s   .Lhigh
    move.w  4(%a3),%a5
    add.l   %a0,%a5
    bra.s   .Llow_next
.Llow:
    move.b  (%a0)+,%d5
    cmp.l   %a0,%a5
    bne.s   .Llow_codes
    add.l   %a4,%a0
    lea     4(%a0),%a5
.Llow_codes:
    move.w  %d5,%d6
    add.w   %d6,%d6
    add.w   %d6,%d6
    IMA_CODE
    move.w  %d5,%d6
    lsr.w   #2,%d6
    IMA_CODE
.Llow_next:
    dbra    %d4,.Llow
    sub.l   %a0,%a5
    move.w  %a5,4(%a3)
    bra.s   .Lend
.Lhigh:
    bra.s   .Lhigh_next
.Lhigh_loop:
    move.b  (%a0)+,%d5
    move.w  %d5,%d6
    lsr.w   #2,%d6
    IMA_CODE
    move.w  %d5,%d6
    add.w   %d6,%d6
    add.w   %d6,%d6
    IMA_CODE
.Lhigh_next:
    dbra    %d4,.Lhigh_loop
.Lend:
    move.w  %d0,(%a3)
    move.w  %d1,2(%a3)
    move.l  %a0,%d0
    movem.l (%sp)+,%d2-%d7/%a2-%a5
    rts
