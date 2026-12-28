/*
** Jo Sega Saturn Engine
** Copyright (c) 2012-2026, Johannes Fetz (johannesfetz@gmail.com)
** All rights reserved.
**
** Redistribution and use in source and binary forms, with or without
** modification, are permitted provided that the following conditions are met:
**     * Redistributions of source code must retain the above copyright
**       notice, this list of conditions and the following disclaimer.
**     * Redistributions in binary form must reproduce the above copyright
**       notice, this list of conditions and the following disclaimer in the
**       documentation and/or other materials provided with the distribution.
**     * Neither the name of the Johannes Fetz nor the
**       names of its contributors may be used to endorse or promote products
**       derived from this software without specific prior written permission.
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
** ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
** WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
** DISCLAIMED. IN NO EVENT SHALL Johannes Fetz BE LIABLE FOR ANY
** DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
** (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
** LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
** ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
** (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
** SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

/*
** The sound driver of the 68000 (JO_COMPILE_WITH_AUDIO_DRIVER_MODULE): it runs the commands of the SH-2 (see
** protocol.h), the glides of the pitches (each millisecond: timer A of the SCSP) and decodes IMA ADPCM (the jobs: the
** music, the streams), a few samples at a time between them.
**
** Built by sound_driver/build.sh (m68k-linux-gnu-gcc): the engine includes the binary (audio_driver_68k.h), a
** game doesn't need a 68000 compiler. Built twice: with the sequencer of the songs (JO_DRIVER_TRACKER, tracker.c)
** and without it.
*/

#include "protocol.h"

/** @brief The registers of the SCSP, the sound RAM, seen by the 68000 */
#ifndef JO_PC
# define SCSP_AT                    (0x100000)
# define RAM_AT(OFFSET)             (OFFSET)
#else // (compiled for a PC, see pc/pc_sound_driver.c: where the SH-2 sees them)
# define SCSP_AT                    (0x25B00000)
# define RAM_AT(OFFSET)             (0x25A00000 + (OFFSET))
#endif
#define SCSP_SLOT(SLOT, OFFSET)     (*(volatile unsigned short *)(SCSP_AT + ((SLOT) << 5) + (OFFSET)))
#define SCSP_COMMON(OFFSET)         (*(volatile unsigned short *)(SCSP_AT + 0x400 + (OFFSET)))
#define RAM16(OFFSET)               (*(volatile unsigned short *)RAM_AT(OFFSET))

#define SLOTS                       (32)
#define KEY_ON_EXECUTE              (0x1000)
#define KEY_ON                      (0x0800)
#define KEY_MASK                    (0x07FF)
#define SLOT_PITCH                  (0x10)
/** @brief Timer A: its counter (bits 7-0) and its prescaler (bits 10-8: 1 count every 2^n samples) */
#define COMMON_TIMER_A              (0x18)
/** @brief Pending interrupts of the sound CPU (read), reset (write 1) */
#define COMMON_SCIPD                (0x20)
#define COMMON_SCIRE                (0x22)
#define SCIPD_TIMER_A               (0x0040)
#define SCIPD_SAMPLE                (0x0400)
/** @brief Timer A overflows after 44 samples (about 1 ms): it counts from this value to 0xFF */
#define TIMER_A_RELOAD              (0x100 - 44)

/** @brief A long of the sound RAM */
#define RAM32(OFFSET)               (*(volatile unsigned long *)(OFFSET))

/** @brief Samples decoded per channel between 2 looks at the commands (about 1.2 ms in stereo) */
#define JOB_SLICE                   (64)

/** @brief The glides of the slots */
static short                        glide_pitch[SLOTS];
static short                        glide_target[SLOTS];
static short                        glide_speed[SLOTS];
static unsigned int                 glide_active;

/** @brief Wait for the start of 2 samples: the keys written before are run by the SCSP */
static void                         wait_samples(void)
{
#ifndef JO_PC // (the keys are run at once)
    int                             k;

    for (k = 0; k < 2; ++k)
    {
        SCSP_COMMON(COMMON_SCIRE) = SCIPD_SAMPLE;
        while (!(SCSP_COMMON(COMMON_SCIPD) & SCIPD_SAMPLE))
            ;
    }
#endif
}

/** @brief The keys of all the slots run at the next sample */
static void                         key_execute(void)
{
    SCSP_SLOT(0, 0) = SCSP_SLOT(0, 0) | KEY_ON_EXECUTE;
#ifdef JO_PC
    pc_sound_keys();
#endif
}

static void                         glide_stop(const unsigned int slot)
{
    glide_active &= ~(1U << slot);
}

#ifdef JO_DRIVER_TRACKER
# include "tracker.c"
#endif

/** @brief Run the commands written by the SH-2 since the last call */
static void                         run_commands(void)
{
    unsigned int                    head;
    unsigned int                    tail;
    unsigned int                    i;
    unsigned int                    slot;
    unsigned int                    k;
    volatile unsigned short         *cmd;
    int                             keys;

    head = RAM16(JO_DRIVER_HEAD) & (JO_DRIVER_QUEUE_LENGTH - 1);
    tail = RAM16(JO_DRIVER_TAIL);
    if (head == tail)
        return;
    // The slots to play are keyed off first (a slot that played its sound to the end is still keyed on: a key on would
    // be ignored), and the SCSP must run the key off before the key on
    keys = 0;
    for (i = tail; i != head; i = (i + 1) & (JO_DRIVER_QUEUE_LENGTH - 1))
    {
        cmd = (volatile unsigned short *)RAM_AT(JO_DRIVER_QUEUE + i * JO_DRIVER_COMMAND_SIZE);
        if ((cmd[0] >> 8) == JO_DRIVER_KEY_ON)
        {
            slot = cmd[0] & 0x1F;
            SCSP_SLOT(slot, 0) = SCSP_SLOT(slot, 0) & KEY_MASK;
            keys = 1;
        }
    }
    if (keys)
    {
        key_execute();
        wait_samples();
    }
    keys = 0;
    for (i = tail; i != head; i = (i + 1) & (JO_DRIVER_QUEUE_LENGTH - 1))
    {
        cmd = (volatile unsigned short *)RAM_AT(JO_DRIVER_QUEUE + i * JO_DRIVER_COMMAND_SIZE);
        slot = cmd[0] & 0x1F;
        switch (cmd[0] >> 8)
        {
            case JO_DRIVER_KEY_ON:
                glide_stop(slot);
                for (k = 1; k < 12; ++k)
                    SCSP_SLOT(slot, k * 2) = cmd[k + 1];
                SCSP_SLOT(slot, 0) = (cmd[1] & KEY_MASK) | KEY_ON;
                keys = 1;
                break;
            case JO_DRIVER_KEY_OFF:
                glide_stop(slot);
                SCSP_SLOT(slot, 0) = SCSP_SLOT(slot, 0) & KEY_MASK;
                keys = 1;
                break;
            case JO_DRIVER_WRITE:
                if (cmd[1] == SLOT_PITCH)
                    glide_stop(slot);
                SCSP_SLOT(slot, cmd[1] & 0x1E) = cmd[2];
                break;
            case JO_DRIVER_GLIDE:
                glide_target[slot] = (short)cmd[1];
                glide_speed[slot] = (short)cmd[2];
                glide_pitch[slot] = (short)cmd[3];
                glide_active |= 1U << slot;
                SCSP_SLOT(slot, SLOT_PITCH) = JO_DRIVER_PITCH_REGISTER(glide_pitch[slot]);
                break;
#ifdef JO_DRIVER_TRACKER
            default:
                song_command(cmd);
                break;
#endif
        }
    }
    if (keys)
        key_execute();
    RAM16(JO_DRIVER_TAIL) = head;
}

/** @brief Each millisecond: the glides */
static void                         tick(void)
{
    unsigned int                    slot;
    unsigned int                    active;
    short                           diff;
    short                           step;

    SCSP_COMMON(COMMON_TIMER_A) = TIMER_A_RELOAD;
    SCSP_COMMON(COMMON_SCIRE) = SCIPD_TIMER_A;
    RAM16(JO_DRIVER_TICKS) = RAM16(JO_DRIVER_TICKS) + 1;
    if (!glide_active)
        return;
    // (up to the last glide only: the 32 slots looked at each millisecond took a third of the time of the 68000)
    for (slot = 0, active = glide_active; active != 0; ++slot, active >>= 1)
    {
        if (!(active & 1))
            continue;
        diff = glide_target[slot] - glide_pitch[slot];
        // (16 x 16 bits: muls; >> 15: the 68000 shifts a bit at a time, the high word of the double is an addition and a swap)
        step = (short)((((int)diff * (int)glide_speed[slot]) << 1) >> 16);
        if (step == 0)
            step = diff > 0 ? 1 : (diff < 0 ? -1 : 0);
        glide_pitch[slot] += step;
        if (glide_pitch[slot] == glide_target[slot])
            glide_stop(slot);
        SCSP_SLOT(slot, SLOT_PITCH) = JO_DRIVER_PITCH_REGISTER(glide_pitch[slot]);
    }
}

/*
** IMA ADPCM
*/

static const short                  ima_steps[89] =
{
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
    130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060,
    1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132,
    7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

/** @brief The table of the decoder (see JO_DRIVER_IMA_TABLE): the step and its halves selected by the code, as the
 *  decoder of the format computes them (the same samples) */
static void                         ima_table(void)
{
    volatile unsigned long          *table;
    unsigned short                  i;
    unsigned short                  n;
    short                           step;
    long                            diff;
    short                           next;

    table = (volatile unsigned long *)RAM_AT(JO_DRIVER_IMA_TABLE);
    for (i = 0; i < 89; ++i)
    {
        step = ima_steps[i];
        for (n = 0; n < 16; ++n)
        {
            diff = step >> 3;
            if (n & 4)
                diff += step;
            if (n & 2)
                diff += step >> 1;
            if (n & 1)
                diff += step >> 2;
            // (16 bits: the differences of the 6 highest steps are clamped, up to 61436 else; the samples differ from
            // the exact decoder only when such a difference crosses the whole range, a full scale square wave)
            if (diff > 32767)
                diff = 32767;
            if (n & 8)
                diff = -diff;
            next = (short)i + ((n & 4) ? (short)(((n & 3) + 1) * 2) : -1);
            if (next < 0)
                next = 0;
            else if (next > 88)
                next = 88;
            *table++ = ((unsigned long)(unsigned short)diff << 16) | (unsigned short)JO_DRIVER_IMA_STEP(next);
        }
    }
}

/** @brief The state of a channel of a stream (read and written by ima_pairs() in ima.S: keep the layout) */
typedef struct
{
    short                           sample;
    unsigned short                  entries;    /**< The address of the entries of its step index (JO_DRIVER_IMA_STEP()) */
    unsigned short                  group;      /**< WAV: the bytes before the end of the group of 4 bytes */
}                                   ima_channel;

/** @brief Decode codes 2 by 2 (ima.S): returns the next code */
const volatile unsigned char        *ima_pairs(const volatile unsigned char *src, volatile short *out, unsigned long bytes,
                                               ima_channel *state, unsigned long low_first, unsigned long skip);

static ima_channel                  ima_state[2][2];

/** @brief The job being decoded (0: none) */
static volatile unsigned short      *job;
static unsigned short               job_left;
static unsigned short               job_flags;
static unsigned short               job_mask;
static unsigned short               job_place;
static unsigned short               job_odd;
static const volatile unsigned char *job_src[2];
static volatile short               *job_ring[2];
static ima_channel                  *job_state;

/** @brief Decode a code alone (an odd count of codes, or the end of the ring between the 2 codes of a byte) */
static void                         ima_one(ima_channel * const state, volatile short * const out, const unsigned short code)
{
    unsigned long                   e;
    long                            sample;

    e = ((const volatile unsigned long *)RAM_AT((unsigned long)state->entries))[code];
    state->entries = (unsigned short)e;
    sample = state->sample + (short)(e >> 16);
    if (sample > 32767)
        sample = 32767;
    else if (sample < -32768)
        sample = -32768;
    *out = (short)(state->sample = (short)sample);
}

/** @brief Decode codes of a channel, at job_place in the ring (job_odd: the first code is the 2nd one of a byte)
 *  @param c Channel
 *  @param count Codes
 */
static void                         ima_decode(const unsigned short c, unsigned short count)
{
    const volatile unsigned char    *src;
    volatile short                  *ring;
    ima_channel                     *state;
    unsigned long                   low;
    unsigned long                   skip;
    unsigned short                  place;
    unsigned short                  n;
    unsigned short                  b;

    src = job_src[c];
    ring = job_ring[c];
    state = &job_state[c];
    low = !(job_flags & JO_DRIVER_JOB_CHUNK);
    skip = low && (job_flags & JO_DRIVER_JOB_STEREO) ? 4 : 0;
    place = job_place;
    n = job_odd;
    while (count != 0)
    {
        if (n)
        {
            // The 2nd code of the last byte
            b = src[-1 - (low && state->group == 4 ? skip : 0)];
            ima_one(state, ring + place, low ? (b >> 4) : (b & 0xF));
            place = (place + 1) & job_mask;
            --count;
            n = 0;
            continue;
        }
        // (the codes 2 by 2 up to the end of the ring)
        n = (unsigned short)(job_mask + 1 - place);
        if (n > count)
            n = count;
        if (n >= 2)
        {
            src = ima_pairs(src, ring + place, n >> 1, state, low, skip);
            place = (place + (n & ~1)) & job_mask;
            count -= n & ~1;
        }
        if ((n & 1) == 0)
        {
            n = 0;
            continue;
        }
        // (a code alone: the 1st code of a byte)
        b = *src++;
        if (low && --state->group == 0)
        {
            src += skip;
            state->group = 4;
        }
        ima_one(state, ring + place, low ? (b & 0xF) : (b >> 4));
        place = (place + 1) & job_mask;
        --count;
        n = 1;
    }
    // (the copy of the first sample after the ring, for the interpolation of the SCSP)
    if (place <= job_place || job_place == 0)
        ring[job_mask + 1] = ring[0];
    job_src[c] = src;
}

/** @brief The next job of the queue: its header */
static void                         ima_job_start(void)
{
    unsigned short                  tail;
    unsigned short                  c;
    unsigned short                  channels;
    const volatile unsigned char    *src;
    unsigned long                   ring;

    tail = RAM16(JO_DRIVER_JOB_TAIL);
    if (tail == RAM16(JO_DRIVER_JOB_HEAD))
        return;
    job = (volatile unsigned short *)RAM_AT(JO_DRIVER_JOBS + (tail & (JO_DRIVER_JOB_LENGTH - 1)) * JO_DRIVER_JOB_SIZE);
    job_flags = job[0];
    job_left = job[1];
    src = (const volatile unsigned char *)RAM_AT(((unsigned long)job[2] << 16) | job[3]);
    ring = ((unsigned long)job[4] << 16) | job[5];
    job_mask = job[6];
    job_place = job[7];
    channels = (job_flags & JO_DRIVER_JOB_STEREO) ? 2 : 1;
    job_state = ima_state[(job_flags >> 3) & 1];
    job_odd = 0;
    job_ring[0] = (volatile short *)RAM_AT(ring);
    job_ring[1] = (volatile short *)RAM_AT(ring + (unsigned long)(job_mask + 1) * 2 + 4);
    if (job_flags & JO_DRIVER_JOB_CHUNK)
    {
        // For each channel: its header, then its codes
        for (c = 0; c < channels; ++c)
        {
            job_state[c].sample = (short)((src[0] << 8) | src[1]);
            job_state[c].entries = (unsigned short)JO_DRIVER_IMA_STEP(src[2] > 88 ? 88 : src[2]);
            job_src[c] = src + 4;
            src += 4 + ((job_left + 1) >> 1);
        }
        return;
    }
    if (job_flags & JO_DRIVER_JOB_BLOCK_START)
    {
        // The header of a WAV block: its sample is the first one
        for (c = 0; c < channels; ++c, src += 4)
        {
            job_state[c].sample = (short)(src[0] | (src[1] << 8));
            job_state[c].entries = (unsigned short)JO_DRIVER_IMA_STEP(src[2] > 88 ? 88 : src[2]);
            job_ring[c][job_place] = (short)job_state[c].sample;
            if (job_place == 0)
                job_ring[c][job_mask + 1] = (short)job_state[c].sample;
        }
        job_place = (job_place + 1) & job_mask;
        --job_left;
    }
    job_src[0] = src;
    job_src[1] = src + 4;
    job_state[0].group = 4;
    job_state[1].group = 4;
}

/** @brief Decode a slice of the job (start the next one) */
static void                         ima_work(void)
{
    unsigned short                  n;

    if (job == 0)
    {
        ima_job_start();
        if (job == 0)
            return;
    }
    n = job_left < JOB_SLICE ? job_left : JOB_SLICE;
    ima_decode(0, n);
    if (job_flags & JO_DRIVER_JOB_STEREO)
        ima_decode(1, n);
    job_odd ^= n & 1;
    job_place = (job_place + n) & job_mask;
    job_left -= n;
    if (job_left != 0)
        return;
    job = 0;
    RAM16(JO_DRIVER_JOB_TAIL) = RAM16(JO_DRIVER_JOB_TAIL) + 1;
}

#ifndef JO_PC // (pc/pc_sound_driver.c calls each part when its time has come)
void                                driver_main(void)
{
    job = 0;
    glide_active = 0;
    SCSP_COMMON(COMMON_TIMER_A) = TIMER_A_RELOAD;
    SCSP_COMMON(COMMON_SCIRE) = SCIPD_TIMER_A;
#ifdef JO_DRIVER_TRACKER
    song_init();
#endif
    RAM16(JO_DRIVER_STATE) = JO_DRIVER_MAGIC;
    // (then the table of the decoder: about 35 ms, the commands wait meanwhile)
    ima_table();
    for (;;)
    {
        run_commands();
        if (SCSP_COMMON(COMMON_SCIPD) & SCIPD_TIMER_A)
            tick();
#ifdef JO_DRIVER_TRACKER
        if (SCSP_COMMON(COMMON_SCIPD) & SCIPD_TIMER_B)
            song_time();
#endif
        ima_work();
    }
}
#endif

/*
** END OF FILE
*/
