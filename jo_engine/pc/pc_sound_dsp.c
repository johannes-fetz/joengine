/** @file pc_sound_dsp.c
 *  @brief The DSP of the sound chip: runs the program jo writes in it (scsp_dsp_reverb.h, a reverberation).
 *
 *  A program of 128 steps at most, run from its first step to its last for each sample, 44100 times a second. Each step
 *  does the same thing, a multiplication and an addition, and says around it what is read and written:
 *    result = X * Y + B
 *  X: a sound that comes in, or a value kept (TEMP). Y: a coefficient, a part of the settings. B: a value kept, or the
 *  last result: a sum. A ring of the sound RAM keeps the last samples: read again a little later, it's an echo, and the
 *  sum of many echoes, each weaker, is a room.
 *
 *  The numbers have 24 bits. In the ring they have 16: a small floating point format of the chip's own.
 */
#include <stdbool.h>
#include <string.h>
#include "pc_internal.h"
#include "pc_saturn.h"

#define SOUND_RAM       PC_AT(0x25A00000)
#define COEFFICIENT(N)  pc_get16(PC_AT(0x25B00700 + (N) * 2))
#define ADDRESS(N)      pc_get16(PC_AT(0x25B00780 + (N) * 2))
#define PROGRAM(N)      pc_get16(PC_AT(0x25B00800 + (N) * 2))
#define RING            pc_get16(PC_AT(0x25B00402))
#define STEPS           128

static int              bits24(int x) { return (int)((unsigned int)x << 8) >> 8; }

static int              limit24(int x) { return x < -0x800000 ? -0x800000 : x > 0x7FFFFF ? 0x7FFFFF : x; }

/* The format of the ring: the sign, how many bits the value was moved up (4 bits), its 11 highest bits */
static unsigned short   pack(int x)
{
    const unsigned int  sign = ((unsigned int)x >> 23) & 1;
    unsigned int        same = ((unsigned int)x ^ ((unsigned int)x << 1)) & 0xFFFFFF, value = (unsigned int)x, moved = 0;

    while (moved < 12 && !(same & 0x800000))
    {
        same <<= 1;
        ++moved;
    }
    value = moved < 12 ? (value << moved) & 0x3FFFFF : value << 11;
    return (unsigned short)(sign << 15 | moved << 11 | ((value >> 11) & 0x7FF));
}

/* And back, to 24 bits */
static int              unpack(unsigned short v)
{
    const unsigned int  sign = v >> 15;
    unsigned int        moved = (v >> 11) & 15, value = (v & 0x7FFu) << 11;

    if (moved > 11)
    {
        moved = 11;
        value |= sign << 22;
    }
    else
        value |= (sign ^ 1) << 22;
    return bits24((int)(value | sign << 23)) >> moved;
}

/* A step's 4 words, read once for many samples */
typedef struct
{
    unsigned char       tra, twt, twa, xsel, ysel, ira, iwt, iwa;
    unsigned char       table, mwt, mrd, ewt, ewa, adrl, frcl, shift, yrl, negb, zero, bsel;
    unsigned char       nofl, coef, masa, adreb, nxadr;
} step;

/* The program, up to its last step that does something. Returns how many steps */
static int              read_program(step *steps)
{
    int                 count = 0;

    for (int i = 0; i < STEPS; ++i)
    {
        const unsigned int a = PROGRAM(i * 4), b = PROGRAM(i * 4 + 1), c = PROGRAM(i * 4 + 2), d = PROGRAM(i * 4 + 3);

        if ((a | b | c | d) == 0)
            continue;       // (nothing to do: the last result is lost, and jo's steps without anything say so another way)
        while (count < i)
            steps[count++] = (step){0};
        steps[count++] = (step){.tra = (a >> 8) & 127, .twt = (a >> 7) & 1, .twa = a & 127,
            .xsel = b >> 15, .ysel = (b >> 13) & 3, .ira = (b >> 6) & 63, .iwt = (b >> 5) & 1, .iwa = b & 31,
            .table = c >> 15, .mwt = (c >> 14) & 1, .mrd = (c >> 13) & 1, .ewt = (c >> 12) & 1, .ewa = (c >> 8) & 15, .adrl = (c >> 7) & 1,
            .frcl = (c >> 6) & 1, .shift = (c >> 4) & 3, .yrl = (c >> 3) & 1, .negb = (c >> 2) & 1, .zero = (c >> 1) & 1, .bsel = c & 1,
            .nofl = d >> 15, .coef = (d >> 9) & 63, .masa = (d >> 2) & 31, .adreb = (d >> 1) & 1, .nxadr = d & 1};
    }
    return count;
}

/* in: 16 sounds of 16 bits a sample (NULL: silence), out: its first two results. false: no program, nothing to hear */
_Bool                   pc_sound_dsp(float (*in)[16], float (*out)[2], int count)
{
    static int          temp[128], kept[32], accumulator, from_memory, fraction, y_value, address;
    static unsigned int turn = 0;       // the ring and TEMP go round: one place each sample
    step                steps[STEPS];
    const int           length = read_program(steps);
    const unsigned int  ring_start = (RING & 127u) << 12, ring_words = 8192u << ((RING >> 7) & 3);

    if (length == 0)
        return false;
    for (int i = 0; i < count; ++i, --turn)
    {
        int             results[16] = {0};

        for (int k = 0; k < length; ++k)
        {
            const step  *s = &steps[k];
            int         input = 0, x, y, b = 0, shifted;

            if (s->ira < 32)
                input = kept[s->ira];
            else if (s->ira < 48 && in != NULL)
            {
                const float v = in[i][s->ira - 32];

                input = (int)(v > 32767 ? 32767 : v < -32768 ? -32768 : v) * 256;
            }
            if (s->iwt)
            {
                kept[s->iwa] = from_memory;
                if (s->ira == s->iwa)
                    input = from_memory;
            }
            if (!s->zero)
            {
                b = s->bsel ? accumulator : temp[(s->tra + turn) & 127];
                if (s->negb)
                    b = -b;
            }
            x = s->xsel ? input : temp[(s->tra + turn) & 127];
            y = s->ysel == 0 ? fraction : s->ysel == 1 ? COEFFICIENT(s->coef) >> 3 : s->ysel == 2 ? (y_value >> 11) & 0x1FFF :
                (y_value >> 4) & 0xFFF;
            y = (int)((unsigned int)y << 19) >> 19;     // (13 bits with a sign)
            if (s->yrl)
                y_value = input;
            shifted = s->shift == 0 ? limit24(accumulator) : s->shift == 1 ? limit24(accumulator * 2) :
                      s->shift == 2 ? bits24(accumulator * 2) : bits24(accumulator);
            accumulator = (int)(((long long)x * y) >> 12) + b;
            if (s->twt)
                temp[(s->twa + turn) & 127] = shifted;
            if (s->frcl)
                fraction = s->shift == 3 ? shifted & 0xFFF : (shifted >> 11) & 0x1FFF;
            if ((s->mrd || s->mwt) && (k & 1))
            {
                unsigned int at = ADDRESS(s->masa) + (s->table ? 0 : turn) + (s->adreb ? (unsigned int)address & 0xFFF : 0) + s->nxadr;

                at = (ring_start + (at & (s->table ? 0xFFFF : ring_words - 1))) & 0x3FFFF;
                if (s->mrd)
                    from_memory = s->nofl ? (short)pc_get16(SOUND_RAM + at * 2) * 256 : unpack(pc_get16(SOUND_RAM + at * 2));
                if (s->mwt)
                    pc_put16(SOUND_RAM + at * 2, s->nofl ? (unsigned int)shifted >> 8 : pack(shifted));
            }
            if (s->adrl)
                address = s->shift == 3 ? (shifted >> 12) & 0xFFF : input >> 16;
            if (s->ewt)
                results[s->ewa] += shifted >> 8;
        }
        out[i][0] = (float)(short)results[0];
        out[i][1] = (float)(short)results[1];
    }
    return true;
}
