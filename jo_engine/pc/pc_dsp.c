/** @file pc_dsp.c
 *  @brief The SCU's DSP, instruction by instruction (jo/dsp.h). Its programs: Compiler/COMMON/scudsp_asm.py
 *
 *  An instruction does several things at once: a calculation (ALU) on A and P, a move on each of the buses X, Y and D1.
 *  All of them read what the instruction before left. The program runs to its end when it's started: the CPU never sees it
 *  running, and its DMA has always finished.
 */
#include <stdbool.h>
#include "../jo/pc.h"
#include "pc_internal.h"
#include "pc_saturn.h"

#define LONGEST         10000000        // instructions: a program that goes on for ever is stopped

static unsigned int     program[256], ram[4][64];
static unsigned int     load_at, data_at;       // the ports of the CPU: where the next word goes
static unsigned int     ct[4];                  // the address in each bank
static int              rx, ry;
static long long        a, p;                   // 48 bits, with their sign
static unsigned int     ra0, wa0, lop, top, pc;
static bool             zero, sign, carry;

static long long        bits48(long long v) { return (long long)((unsigned long long)v << 16) >> 16; }

/* A bank read by a bus: 0 to 3, or 4 to 7: its address goes on, once an instruction whoever reads */
static unsigned int     bank(unsigned int from, unsigned int *moved)
{
    if (from & 4)
        *moved |= 1u << (from & 3);
    return ram[from & 3][ct[from & 3]];
}

/* The ALU: 48 bits for AD2 only, else the low 32, the high 16 stay as A's */
static long long        calculate(unsigned int operation)
{
    const unsigned int  x = (unsigned int)a, y = (unsigned int)p;
    unsigned int        r;

    switch (operation)
    {
    case 1: r = x & y; carry = false; break;
    case 2: r = x | y; carry = false; break;
    case 3: r = x ^ y; carry = false; break;
    case 4: r = x + y; carry = r < x; break;
    case 5: r = x - y; carry = x < y; break;
    case 6:
    {
        const long long sum = bits48(a + p);

        carry = (((unsigned long long)a & 0xFFFFFFFFFFFFull) + ((unsigned long long)p & 0xFFFFFFFFFFFFull)) >> 48;
        zero = sum == 0;
        sign = sum < 0;
        return sum;
    }
    case 8: r = (unsigned int)((int)x >> 1); carry = x & 1; break;
    case 9: r = x >> 1 | x << 31; carry = x & 1; break;
    case 10: r = x << 1; carry = x >> 31; break;
    case 11: r = x << 1 | x >> 31; carry = x >> 31; break;
    case 15: r = x << 8 | x >> 24; carry = (x >> 24) & 1; break;
    default: return a;
    }
    zero = r == 0;
    sign = r >> 31;
    return (a & ~0xFFFFFFFFll) | r;
}

/* What's moved to a register, or to a bank */
static void             store(unsigned int to, unsigned int v, unsigned int *moved)
{
    switch (to)
    {
    case 0: case 1: case 2: case 3:
        ram[to][ct[to]] = v;
        *moved |= 1u << to;
        break;
    case 4: rx = (int)v; break;
    case 5: p = (int)v; break;
    case 6: ra0 = v; break;
    case 7: wa0 = v; break;
    case 10: lop = v & 0xFFF; break;
    case 11: top = v & 0xFF; break;
    default: break;
    }
}

/* The places in the 4 banks: one further in each bank that was read or written with MC0 to MC3 */
static void             go_on(unsigned int moved)
{
    for (unsigned int i = 0; i < 4; ++i)
        ct[i] = (ct[i] + (moved >> i & 1)) & 63;
}

/* An operation: up to 6 things at once, all with the values from before it. So all is read first, then written */
static void             operate(unsigned int w)
{
    const long long     alu = calculate(w >> 26 & 15), product = bits48((long long)rx * ry);
    const unsigned int  p_from = w >> 23 & 3, a_from = w >> 17 & 3, to = w >> 8 & 15;
    const bool          x_on = w >> 25 & 1, y_on = w >> 19 & 1, d1 = w >> 12 & 1, d1_reads = w >> 13 & 1;
    unsigned int        moved = 0, v = 0;
    const unsigned int  x = x_on || p_from == 3 ? bank(w >> 20 & 7, &moved) : 0;
    const unsigned int  y = y_on || a_from == 3 ? bank(w >> 14 & 7, &moved) : 0;

    if (d1 && d1_reads)
        v = (w & 15) < 8 ? bank(w & 7, &moved) : (w & 15) == 9 ? (unsigned int)alu : (unsigned int)(alu >> 16);
    else if (d1)
        v = (unsigned int)(int)(signed char)w;
    if (x_on)
        rx = (int)x;
    if (p_from == 2)
        p = product;
    else if (p_from == 3)
        p = (int)x;
    if (y_on)
        ry = (int)y;
    if (a_from == 1)
        a = 0;
    else if (a_from == 2)
        a = alu;
    else if (a_from == 3)
        a = (int)y;
    if (d1)
        store(to, v, &moved);
    go_on(moved);
    if (d1 && to >= 12)     // (an address given: not the one that goes on)
        ct[to - 12] = v & 63;
}

/* The conditions of the jumps. (T0, a DMA running: never) */
static bool             condition(unsigned int c)
{
    const bool          any = ((c & 1) && zero) || ((c & 2) && sign) || ((c & 4) && carry);

    return !(c & 0x40) || any == ((c & 0x20) != 0);
}

/* Between the memory of the Saturn (D0) and a bank, or the program */
static void             transfer(unsigned int w)
{
    static const unsigned char adds[8] = {0, 1, 2, 4, 8, 16, 32, 64};   // of 2 bytes
    const unsigned int  add = adds[w >> 15 & 7] * 2u, b = w >> 8 & 7;
    const bool          out = w >> 12 & 1;
    unsigned int        moved = 0, count = w & 255, at = (out ? wa0 : ra0) << 2;

    if (w >> 13 & 1)
    {
        count = bank(w & 7, &moved) & 255;
        go_on(moved);
    }
    if (count == 0)
        count = 256;
    at = pc_whole_address(at);
    for (unsigned int i = 0; i < count; ++i)
    {
        if (!out)
        {
            if (b >= 4)
                program[i & 255] = pc_get32(PC_AT(at));
            else
                ram[b][ct[b]] = pc_get32(PC_AT(at));
            at += add ? 4 : 0;
        }
        else if (at >= 0x25000000 && at < 0x26000000)   // 2 x 16 bits, the high ones first
        {
            const unsigned int v = ram[b & 3][ct[b & 3]];

            pc_put16(PC_AT(at), v >> 16);
            pc_put16(PC_AT(at + add), v);
            at += add * 2;
        }
        else
        {
            pc_put32(PC_AT(at), ram[b & 3][ct[b & 3]]);
            at += add;
        }
        if (b < 4)
            go_on(1u << b);
    }
    if (!(w >> 14 & 1))         // (DMAH: the address stays)
        *(out ? &wa0 : &ra0) = at >> 2;
}

/* The program from an instruction to its end, at once. A jump takes the instruction after it along: it's done first */
void                    __jo_pc_dsp_start(unsigned int first)
{
    int                 jump = -1;      // where to, after the instruction that follows the jump

    pc = first & 255;
    for (int n = 0; n < LONGEST; ++n)
    {
        const unsigned int w = program[pc];
        int             next = -1;

        pc = (pc + 1) & 255;
        if (w >> 30 == 0)
            operate(w);
        else if (w >> 30 == 2)          // MVI: a number, always or on a condition
        {
            const unsigned int to = w >> 26 & 15;
            const bool  conditional = w >> 25 & 1;
            const int   v = conditional ? (int)(w << 13) >> 13 : (int)(w << 7) >> 7;
            unsigned int moved = 0;

            if (!conditional || condition(w >> 19 & 0x7F))
            {
                if (to == 12)
                {
                    top = pc;
                    next = v & 255;
                }
                else
                    store(to, (unsigned int)v, &moved);
                go_on(moved);
            }
        }
        else if (w >> 28 == 0xC)
            transfer(w);
        else if (w >> 28 == 0xD)
        {
            if (condition(w >> 19 & 0x7F))
                next = (int)(w & 255);
        }
        else if (w >> 27 == 0x1C)       // BTM: back to TOP, LOP times
        {
            if (lop != 0)
            {
                --lop;
                next = (int)top;
            }
        }
        else if (w >> 27 == 0x1D)       // LPS: the next instruction, LOP times more
        {
            for (; lop != 0; --lop)
                if (program[pc] >> 30 == 0)
                    operate(program[pc]);
        }
        else
            return;                     // END, ENDI
        if (jump >= 0)
            pc = (unsigned int)jump;
        jump = next;
    }
    __jo_pc_log("a program of the DSP doesn't end", __func__);
}

void                    __jo_pc_dsp_program(unsigned int at) { load_at = at & 255; }
void                    __jo_pc_dsp_instruction(unsigned int word) { program[load_at++ & 255] = word; }
void                    __jo_pc_dsp_address(unsigned int at) { data_at = at & 255; }

unsigned int            __jo_pc_dsp_read(void)
{
    const unsigned int  word = ram[data_at >> 6][data_at & 63];

    data_at = (data_at + 1) & 255;
    return word;
}

void                    __jo_pc_dsp_write(unsigned int word)
{
    ram[data_at >> 6][data_at & 63] = word;
    data_at = (data_at + 1) & 255;
}
