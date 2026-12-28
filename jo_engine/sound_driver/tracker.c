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
** The songs of the trackers (JO_COMPILE_WITH_AUDIO_TRACKER_MODULE): the sequencer of the sound driver, included by
** driver.c. It reads the song (.JOT, see Compiler/COMMON/jo_tracker.py) in the sound RAM and plays it on the slots
** given by the SH-2 (JO_DRIVER_SONG_PLAY), with the rules of FastTracker 2 (XM) and of ProTracker (MOD).
**
** Its clock is timer B of the SCSP, never written again after its start: an overflow each 256 samples, the ticks of the
** song are counted from them (no drift, a tick starts up to 5.8 ms late).
**
** The pitches are counted in 1/768 of an octave (64 per semitone, the linear periods of FastTracker 2): the value of a
** slot is its frequency over 44100 Hz, octave (OCT) and fraction (FNS) of the SCSP.
*/

#define SONG_LINEAR                 (1)
#define SONG_PROTRACKER             (2)
#define SONG_HEADER_ORDERS          (16)
#define SONG_HEADER_PATTERNS        (20)
#define SONG_HEADER_INSTRUMENTS     (24)
#define SONG_HEADER_SAMPLES         (28)
#define SONG_HEADER_PITCH           (32)
#define SONG_HEADER_PANNING         (64)
#define INSTRUMENT_SIZE             (212)
#define INSTRUMENT_VOLUME_ENVELOPE  (96)
#define INSTRUMENT_PANNING_ENVELOPE (150)
#define INSTRUMENT_FADEOUT          (204)
#define INSTRUMENT_VIBRATO          (206)
#define ENVELOPE_POINTS_AT          (6)
#define ENVELOPE_ON                 (1)
#define ENVELOPE_SUSTAIN            (2)
#define ENVELOPE_LOOP               (4)
#define SAMPLE_SIZE                 (16)
#define SAMPLE_16BITS               (1)
#define NOTE_KEY_OFF                (97)
#define EVENT_END                   (0xFF)
#define EVENT_NOTE                  (1)
#define EVENT_INSTRUMENT            (2)
#define EVENT_VOLUME                (4)
#define EVENT_EFFECT                (8)
#define EVENT_PARAMETER             (16)
#define PITCH_PER_OCTAVE            (768)
#define PITCH_PER_SEMITONE          (64)
/** @brief 768 x log2(1712): the period of the middle C (C-4 of FastTracker 2, x 4 like its Amiga periods) */
#define PITCH_LOG_1712              (8249)
/** @brief The linear period of the middle C (C-4 of FastTracker 2) */
#define LINEAR_PERIOD_C4            (4608)
#define LINEAR_PERIOD_TOP           (7680)
#define MIDDLE_C_NOTE               (48)
/** @brief The octaves of the SCSP: -8 to 7 */
#define SCSP_OCTAVE_LOW             (8)
#define SCSP_OCTAVES                (16)
#define FADEOUT_FULL                (32768)
#define VOLUME_FULL                 (64)
#define PANNING_CENTER              (128)
#define PANNING_ROUND               (4)
/** @brief The panning key of a channel without panning envelope (the values of an envelope: 0 to 64) */
#define PANNING_NO_ENVELOPE         (0x80)
/** @brief A level key that no volume gives (see song_mix_changed()) */
#define LEVEL_KEY_NONE              (0xFFFFFFFFUL)
#define SONG_VOLUME_FULL            (127)
/** @brief Samples counted by the clock (timer B) between 2 overflows (x 16: the ticks of the song in 1/16 of a sample) */
#define CLOCK_STEP                  (256 * 16)
/** @brief A tick of the song lasts 2.5 / tempo seconds: 110250 samples / tempo (x 16) */
#define TICK_SAMPLES_TEMPO          (110250UL * 16)
#define COMMON_TIMER_B              (0x1A)
#define SCIPD_TIMER_B               (0x0080)
/** @brief SCSP slot registers */
#define SLOT_LOOP_START             (0x04)
#define SLOT_LOOP_END               (0x06)
#define SLOT_ENVELOPE               (0x08)
#define SLOT_RELEASE                (0x0A)
#define SLOT_TOTAL_LEVEL            (0x0C)
#define SLOT_MODULATION             (0x0E)
#define SLOT_LFO                    (0x12)
#define SLOT_DSP_INPUT              (0x14)
#define SLOT_MIXER                  (0x16)
#define SLOT_ATTACK_MAX             (0x1F)
#define SLOT_RELEASE_MAX            (0x1F)
#define SLOT_PCM8                   (0x0010)
#define SLOT_LOOP_SHIFT             (5)
#define SLOT_DIRECT_MAX             (0xE000)
#define SLOT_EFFECT_MASK            (0x00FF)
#define SLOT_PAN_LEFT_SIDE          (0x10)
#define SLOT_PAN_SHIFT              (8)
#define TOTAL_LEVEL_SILENT          (255)
#define TRACKER_CHANNELS            (28)
#define SONG_STOPPED                (0)
#define SONG_PLAYING                (1)
#define SONG_PAUSED                 (2)
#define SONG_ENDED                  (3)

static const unsigned short         pitch_fns[193] =
{
    0, 4, 7, 11, 15, 19, 22, 26, 30, 34, 38, 41, 45, 49, 53, 57,
    61, 65, 69, 73, 77, 81, 85, 89, 93, 97, 101, 105, 109, 113, 117, 121,
    125, 129, 134, 138, 142, 146, 150, 155, 159, 163, 167, 172, 176, 180, 185, 189,
    193, 198, 202, 206, 211, 215, 220, 224, 229, 233, 238, 242, 247, 251, 256, 260,
    265, 270, 274, 279, 284, 288, 293, 298, 302, 307, 312, 317, 322, 326, 331, 336,
    341, 346, 351, 356, 361, 366, 371, 376, 381, 386, 391, 396, 401, 406, 411, 417,
    422, 427, 432, 437, 443, 448, 453, 459, 464, 469, 475, 480, 486, 491, 497, 502,
    508, 513, 519, 524, 530, 536, 541, 547, 553, 558, 564, 570, 576, 581, 587, 593,
    599, 605, 611, 617, 623, 629, 635, 641, 647, 653, 659, 665, 671, 677, 683, 690,
    696, 702, 708, 715, 721, 727, 734, 740, 746, 753, 759, 766, 772, 779, 785, 792,
    798, 805, 812, 818, 825, 832, 839, 845, 852, 859, 866, 873, 880, 887, 894, 901,
    908, 915, 922, 929, 936, 943, 950, 958, 965, 972, 979, 987, 994, 1001, 1009, 1016,
    1023
};

static const unsigned short         log_mantissa[257] =
{
    0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 42, 47, 51, 55, 59, 63,
    67, 71, 75, 79, 83, 87, 91, 95, 99, 103, 107, 111, 115, 119, 123, 127,
    131, 135, 138, 142, 146, 150, 154, 157, 161, 165, 169, 172, 176, 180, 183, 187,
    191, 194, 198, 202, 205, 209, 212, 216, 219, 223, 226, 230, 233, 237, 240, 244,
    247, 251, 254, 257, 261, 264, 268, 271, 274, 278, 281, 284, 288, 291, 294, 297,
    301, 304, 307, 310, 314, 317, 320, 323, 326, 329, 333, 336, 339, 342, 345, 348,
    351, 354, 357, 360, 363, 366, 369, 372, 375, 378, 381, 384, 387, 390, 393, 396,
    399, 402, 405, 408, 411, 414, 416, 419, 422, 425, 428, 431, 433, 436, 439, 442,
    445, 447, 450, 453, 456, 458, 461, 464, 466, 469, 472, 475, 477, 480, 483, 485,
    488, 490, 493, 496, 498, 501, 503, 506, 509, 511, 514, 516, 519, 521, 524, 526,
    529, 531, 534, 536, 539, 541, 544, 546, 549, 551, 554, 556, 558, 561, 563, 566,
    568, 571, 573, 575, 578, 580, 582, 585, 587, 589, 592, 594, 596, 599, 601, 603,
    606, 608, 610, 612, 615, 617, 619, 621, 624, 626, 628, 630, 633, 635, 637, 639,
    641, 644, 646, 648, 650, 652, 654, 657, 659, 661, 663, 665, 667, 669, 672, 674,
    676, 678, 680, 682, 684, 686, 688, 690, 692, 694, 696, 698, 700, 702, 704, 706,
    708, 710, 712, 714, 716, 718, 720, 722, 724, 726, 728, 730, 732, 734, 736, 738,
    768
};

/** @brief The attenuation (TL, 0.375 dB steps) of the volumes 0 to 256 */
static const unsigned char          volume_tl[257] =
{
    255, 128, 112, 103, 96, 91, 87, 83, 80, 78, 75, 73, 71, 69, 67, 66,
    64, 63, 62, 60, 59, 58, 57, 56, 55, 54, 53, 52, 51, 50, 50, 49,
    48, 47, 47, 46, 45, 45, 44, 43, 43, 42, 42, 41, 41, 40, 39, 39,
    38, 38, 37, 37, 37, 36, 36, 35, 35, 34, 34, 33, 33, 33, 32, 32,
    32, 31, 31, 30, 30, 30, 29, 29, 29, 28, 28, 28, 27, 27, 27, 26,
    26, 26, 26, 25, 25, 25, 24, 24, 24, 24, 23, 23, 23, 23, 22, 22,
    22, 22, 21, 21, 21, 21, 20, 20, 20, 20, 19, 19, 19, 19, 19, 18,
    18, 18, 18, 18, 17, 17, 17, 17, 17, 16, 16, 16, 16, 16, 15, 15,
    15, 15, 15, 14, 14, 14, 14, 14, 14, 13, 13, 13, 13, 13, 13, 12,
    12, 12, 12, 12, 12, 11, 11, 11, 11, 11, 11, 11, 10, 10, 10, 10,
    10, 10, 10, 9, 9, 9, 9, 9, 9, 9, 8, 8, 8, 8, 8, 8,
    8, 7, 7, 7, 7, 7, 7, 7, 7, 6, 6, 6, 6, 6, 6, 6,
    6, 5, 5, 5, 5, 5, 5, 5, 5, 4, 4, 4, 4, 4, 4, 4,
    4, 4, 3, 3, 3, 3, 3, 3, 3, 3, 3, 2, 2, 2, 2, 2,
    2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0
};

/** @brief Half a sine (ProTracker), 0 to 255 */
static const unsigned char          vibrato_sine[32] =
{
    0, 24, 49, 74, 97, 120, 141, 161, 180, 197, 212, 224, 235, 244, 250, 253,
    255, 253, 250, 244, 235, 224, 212, 197, 180, 161, 141, 120, 97, 74, 49, 24
};

/** @brief The attenuation of the far side (3 dB steps) for a distance to the center in eighths, a linear panning law */
static const unsigned char          panning_steps[17] =
{
    0, 0, 1, 1, 1, 2, 2, 3, 3, 4, 4, 5, 6, 7, 8, 10, 15
};

#define RD16(P)                     (*(const volatile unsigned short *)(P))
#define RD32(P)                     (((unsigned long)RD16(P) << 16) | RD16((P) + 2))

/** @brief An envelope of an instrument played */
typedef struct
{
    const volatile unsigned char    *env;
    unsigned short                  tick;
    unsigned short                  x0;     // The segment played: from (x0, y0) to (x1, y0 + dy)
    unsigned short                  x1;
    unsigned char                   y0;
    signed char                     dy;
    unsigned char                   point;
    unsigned char                   count;  // The points of the envelope
    unsigned char                   flags;  // ENVELOPE_xxx
    unsigned char                   value;
}                                   envelope_state;

/** @brief A channel of the song */
typedef struct
{
    const volatile unsigned char    *instrument;
    const volatile unsigned char    *sample;
    envelope_state                  volume_env;
    envelope_state                  panning_env;
    unsigned short                  period;
    unsigned short                  target;
    unsigned short                  fadeout;
    unsigned short                  autovib_sweep;
    short                           pitch_delta;
    short                           last_pitch;
    unsigned long                   level_key;      // The inputs of the total level computed (tl), of the panning
    unsigned short                  panning_key;    // (pan) and of the pitch (pitch), the same next tick: kept
    short                           pitch_key;
    short                           pitch;
    unsigned short                  start_offset;
    unsigned char                   slot;
    unsigned char                   note;
    unsigned char                   real_note;
    signed char                     finetune;
    unsigned char                   volume;
    unsigned char                   panning;
    unsigned char                   key_off;
    unsigned char                   trigger;
    unsigned char                   audible;
    unsigned char                   last_tl;
    unsigned char                   last_pan;
    unsigned char                   tl;
    unsigned char                   pan;
    unsigned char                   pitch_arpeggio;
    unsigned char                   effect;
    unsigned char                   param;
    unsigned char                   volume_column;
    unsigned char                   delay_note;
    unsigned char                   delay_instrument;
    unsigned char                   delay_volume;
    unsigned char                   delay_tick;
    unsigned char                   porta_up;
    unsigned char                   porta_down;
    unsigned char                   porta_speed;
    unsigned char                   fine_up;
    unsigned char                   fine_down;
    unsigned char                   extra_up;
    unsigned char                   extra_down;
    unsigned char                   volume_slide;
    unsigned char                   fine_volume_up;
    unsigned char                   fine_volume_down;
    unsigned char                   global_slide;
    unsigned char                   panning_slide;
    unsigned char                   sample_offset;
    unsigned char                   vibrato_speed;
    unsigned char                   vibrato_depth;
    unsigned char                   vibrato_pos;
    unsigned char                   vibrato_wave;
    unsigned char                   tremolo_speed;
    unsigned char                   tremolo_depth;
    unsigned char                   tremolo_pos;
    unsigned char                   tremolo_wave;
    signed char                     tremolo_delta;
    unsigned char                   retrig;
    unsigned char                   retrig_count;
    unsigned char                   tremor;
    unsigned char                   tremor_count;
    unsigned char                   tremor_mute;
    unsigned char                   tremor_on;
    unsigned short                  loop_row;
    unsigned char                   loop_count;
    unsigned char                   autovib_pos;
    unsigned char                   arpeggio;
}                                   tracker_channel;

/** @brief The envelopes of a channel without instrument: off */
static const unsigned char          no_envelope[ENVELOPE_POINTS_AT + 4];
static const volatile unsigned char *song;
static const volatile unsigned char *song_row;
static tracker_channel              channels[TRACKER_CHANNELS];
static unsigned long                song_clock;
static unsigned long                song_tick_length;
static short                        song_pitch;
static unsigned short               song_state;
static unsigned char                song_channels;
static unsigned char                song_orders;
static unsigned char                song_flags;
static unsigned char                song_loop;
static unsigned char                song_speed;
static unsigned char                song_tempo;
static unsigned char                song_global;
static unsigned char                song_volume;
static unsigned char                song_order;
static unsigned short               song_row_index;
static unsigned short               song_rows;
static unsigned char                song_tick;
static unsigned char                song_jump;
static unsigned char                song_jump_order;
static unsigned char                song_break;
static unsigned short               song_break_row;
static unsigned char                song_row_delay;
static unsigned char                song_row_repeats;

#ifndef JO_PC
/** @brief u32 / u16 with divu (the quotient must fit in 16 bits) */
static inline unsigned short        div_u32_u16(unsigned long n, unsigned short d)
{
    __asm__("divu.w %1, %0" : "+d"(n) : "dm"(d));
    return ((unsigned short)n);
}

/** @brief s32 / s16 with divs (the quotient must fit in 16 bits; the division of libgcc needs a 68020) */
static inline short                 div_s32_s16(long n, short d)
{
    __asm__("divs.w %1, %0" : "+d"(n) : "dm"(d));
    return ((short)n);
}

/** @brief s16 x s16 with muls (the multiplication of libgcc is 32 bits x 32 bits) */
static inline long                  mul_s16(short a, short b)
{
    long                            r;

    r = a;
    __asm__("muls.w %1, %0" : "+d"(r) : "dm"(b));
    return (r);
}

/** @brief u16 x u16 with mulu */
static inline unsigned long         mul_u16(unsigned short a, unsigned short b)
{
    unsigned long                   r;

    r = a;
    __asm__("mulu.w %1, %0" : "+d"(r) : "dm"(b));
    return (r);
}

#else
static inline unsigned short        div_u32_u16(unsigned long n, unsigned short d) { return ((unsigned short)(n / d)); }
static inline short                 div_s32_s16(long n, short d) { return ((short)(n / d)); }
static inline long                  mul_s16(short a, short b) { return ((long)a * b); }
static inline unsigned long         mul_u16(unsigned short a, unsigned short b) { return ((unsigned long)a * b); }
#endif

/** @brief The global volume or the volume of the song changed: the total levels computed again */
static void                         song_mix_changed(void)
{
    tracker_channel                 *c;

    for (c = channels; c < channels + TRACKER_CHANNELS; ++c)
        c->level_key = LEVEL_KEY_NONE;
}

static void                         song_set_tempo(const unsigned char tempo)
{
    song_tempo = tempo;
    song_tick_length = (unsigned long)div_u32_u16(TICK_SAMPLES_TEMPO, tempo);
}

/** @brief The pattern of the current order: its first row */
static void                         song_enter_pattern(unsigned short row)
{
    const volatile unsigned char    *p;
    unsigned short                  pattern;

    pattern = song[RD32(song + SONG_HEADER_ORDERS) + song_order];
    p = song + RD32(song + RD32(song + SONG_HEADER_PATTERNS) + (unsigned long)pattern * 4);
    song_rows = RD16(p);
    p += 2;
    if (row >= song_rows)
        row = 0;
    song_row_index = row;
    while (row != 0)
    {
        while (*p != EVENT_END)
        {
            unsigned char mask = p[1];

            p += 2 + (mask & 1) + ((mask >> 1) & 1) + ((mask >> 2) & 1) + ((mask >> 3) & 1) + ((mask >> 4) & 1);
        }
        ++p;
        --row;
    }
    song_row = p;
}

/** @brief The pitch (1/768 octave, 0: 44100 Hz) of the period of a channel */
static short                        period_pitch(short period)
{
    unsigned short                  m;
    short                           e;
    unsigned short                  i;
    unsigned short                  f;

    if (period < 1)
        period = 1;
    if (song_flags & SONG_LINEAR)
        return ((short)(song_pitch + LINEAR_PERIOD_C4 - period));
    // 768 x log2(period): the octave of its highest bit, then the mantissa (8 bits, interpolated)
    m = (unsigned short)period;
    e = 15;
    while (!(m & 0x8000))
    {
        m <<= 1;
        --e;
    }
    i = (m >> 7) & 0xFF;
    f = m & 0x7F;
    return ((short)(song_pitch + PITCH_LOG_1712 - (e * PITCH_PER_OCTAVE + log_mantissa[i] +
                    (mul_s16((short)(log_mantissa[i + 1] - log_mantissa[i]), (short)f) >> 7))));
}

/** @brief 2^(x / 768) x 1024 for x in 0 to 767 */
static unsigned short               pitch_mantissa(const unsigned short x)
{
    unsigned short                  i;

    i = x >> 2;
    return ((unsigned short)(1024 + pitch_fns[i] + (mul_s16((short)(pitch_fns[i + 1] - pitch_fns[i]), (short)(x & 3)) >> 2)));
}

/** @brief The period of a note (1 to 96, its relative note in) and a finetune (1/128 semitone) */
static unsigned short               note_period(const short note, const signed char finetune)
{
    short                           l;
    short                           e;

    if (song_flags & SONG_LINEAR)
        return ((unsigned short)(LINEAR_PERIOD_TOP - note * PITCH_PER_SEMITONE - (finetune >> 1)));
    // 2^((768 x log2(1712) - (note - 48) x 64 - finetune / 2) / 768)
    l = (short)(PITCH_LOG_1712 - (note - MIDDLE_C_NOTE) * PITCH_PER_SEMITONE - (finetune >> 1));
    if (l < 0)
        return (1);
    e = l / PITCH_PER_OCTAVE;
    return ((unsigned short)(((unsigned long)pitch_mantissa((unsigned short)(l - e * PITCH_PER_OCTAVE)) << e) >> 10));
}

/** @brief The pitch register of the SCSP (octave, fraction) of a pitch */
static unsigned short               pitch_register(short pitch)
{
    unsigned short                  octave;
    unsigned short                  x;

    pitch += SCSP_OCTAVE_LOW * PITCH_PER_OCTAVE;
    if (pitch < 0)
        return ((unsigned short)(SCSP_OCTAVE_LOW << 11));
    octave = div_u32_u16((unsigned long)pitch, PITCH_PER_OCTAVE);
    if (octave >= SCSP_OCTAVES)
        return ((unsigned short)(((SCSP_OCTAVE_LOW - 1) << 11) | 0x3FF));
    x = (unsigned short)(pitch - octave * PITCH_PER_OCTAVE);
    return ((unsigned short)((((octave - SCSP_OCTAVE_LOW) & 0xF) << 11) | ((pitch_mantissa(x) - 1024) & 0x3FF)));
}

/** @brief The segment of an envelope from a point to the next one (the last point: a segment of length 0) */
static void                         envelope_segment(envelope_state * const s, const unsigned char p)
{
    const volatile unsigned char    *pts;

    pts = s->env + ENVELOPE_POINTS_AT + p * 4;
    s->point = p;
    s->x0 = RD16(pts);
    s->y0 = (unsigned char)RD16(pts + 2);
    if (p + 1 < s->count)
    {
        s->x1 = RD16(pts + 4);
        s->dy = (signed char)((short)RD16(pts + 6) - s->y0);
    }
    else
    {
        s->x1 = s->x0;
        s->dy = 0;
    }
}

/** @brief The value of an envelope at its tick, then the next tick */
static void                         envelope_step(envelope_state * const s, const unsigned char key_off)
{
    while (s->point + 1 < s->count && s->tick >= s->x1)
        envelope_segment(s, (unsigned char)(s->point + 1));
    if ((s->flags & ENVELOPE_LOOP) && s->point == s->env[3] && s->tick == s->x0 && s->env[3] < s->count)
    {
        envelope_segment(s, s->env[2]);
        s->tick = s->x0;
    }
    if (s->dy == 0 || s->tick <= s->x0)
        s->value = s->y0;
    else
        s->value = (unsigned char)(s->y0 + div_s32_s16(mul_s16(s->dy, (short)(s->tick - s->x0)), (short)(s->x1 - s->x0)));
    if ((s->flags & ENVELOPE_SUSTAIN) && !key_off && s->point == s->env[1] && s->tick == s->x0)
        return;
    ++s->tick;
}

static void                         envelope_start(envelope_state * const s, const volatile unsigned char * const env,
                                                   const unsigned short tick)
{
    s->env = env;
    s->tick = tick;
    s->count = env[0];
    s->flags = env[4];
    envelope_segment(s, 0);
    s->value = (s->flags & ENVELOPE_ON) ? s->y0 : 0;
}

/** @brief The waveform of a vibrato or tremolo: -255 to 255 */
static short                        wave_value(const unsigned char wave, const unsigned char pos)
{
    short                           v;

    switch (wave & 3)
    {
        case 1:
            v = (short)(255 - (pos & 63) * 8);
            if (v < -255)
                v = -255;
            return (v);
        case 2:
            return ((pos & 32) ? -255 : 255);
        default:
            v = vibrato_sine[pos & 31];
            return ((pos & 32) ? -v : v);
    }
}

static void                         volume_slide(tracker_channel * const c, const unsigned char param)
{
    short                           v;

    v = c->volume;
    if (param & 0xF0)
        v += param >> 4;
    else
        v -= param & 0xF;
    c->volume = (unsigned char)(v < 0 ? 0 : (v > VOLUME_FULL ? VOLUME_FULL : v));
    c->tremor_mute = 0;
}

static void                         period_slide(tracker_channel * const c, const short amount)
{
    long                            p;

    p = (long)c->period + amount;
    if (p < 1)
        p = 1;
    else if (p > LINEAR_PERIOD_TOP * 4)
        p = LINEAR_PERIOD_TOP * 4;
    c->period = (unsigned short)p;
}

static void                         tone_portamento(tracker_channel * const c)
{
    short                           d;

    if (c->target == 0)
        return;
    d = (short)c->porta_speed * 4;
    if (c->period < c->target)
    {
        c->period = (unsigned short)(c->period + d > c->target ? c->target : c->period + d);
        return;
    }
    c->period = (unsigned short)((short)c->period - d < (short)c->target ? c->target : c->period - d);
}

static void                         vibrato_hold(tracker_channel * const c)
{
    c->pitch_delta = (short)(mul_s16(wave_value(c->vibrato_wave, c->vibrato_pos), c->vibrato_depth) >> 5);
}

static void                         vibrato(tracker_channel * const c)
{
    vibrato_hold(c);
    c->vibrato_pos = (unsigned char)((c->vibrato_pos + c->vibrato_speed) & 63);
}

static void                         tremolo(tracker_channel * const c)
{
    c->tremolo_delta = (signed char)(mul_s16(wave_value(c->tremolo_wave, c->tremolo_pos), c->tremolo_depth) >> 6);
    c->tremolo_pos = (unsigned char)((c->tremolo_pos + c->tremolo_speed) & 63);
    c->tremor_mute = 0;
}

/** @brief A sample starts (its instrument and its note) */
static void                         channel_note(tracker_channel * const c, const unsigned char note)
{
    const volatile unsigned char    *s;
    unsigned char                   index;

    if (c->instrument == 0)
        return;
    index = c->instrument[note - 1];
    if (index == 0)
        return;
    s = song + RD32(song + SONG_HEADER_SAMPLES) + (unsigned long)(index - 1) * SAMPLE_SIZE;
    c->sample = s;
    c->real_note = (unsigned char)(note + (signed char)s[13]);
    c->finetune = (signed char)s[14];
    c->note = note;
}

static void                         channel_reset_instrument(tracker_channel * const c)
{
    const volatile unsigned char    *s;

    s = c->sample;
    if (s == 0)
        return;
    c->volume = s[11];
    c->panning = s[12];
    if (song_flags & SONG_PROTRACKER)
        c->panning = song[SONG_HEADER_PANNING + (c - channels)];
    envelope_start(&c->volume_env, c->instrument + INSTRUMENT_VOLUME_ENVELOPE, 0);
    envelope_start(&c->panning_env, c->instrument + INSTRUMENT_PANNING_ENVELOPE, 0);
    c->fadeout = FADEOUT_FULL;
    c->key_off = 0;
    c->autovib_pos = 0;
    c->autovib_sweep = 0;
    c->tremor_mute = 0;
}

static void                         channel_key_off(tracker_channel * const c)
{
    c->key_off = 1;
    if (c->instrument == 0 || !(c->instrument[INSTRUMENT_VOLUME_ENVELOPE + 4] & ENVELOPE_ON))
        c->volume = 0;
}

/** @brief The volume column on the first tick */
static void                         volume_column_first(tracker_channel * const c, const unsigned char v)
{
    c->tremor_mute = 0;
    switch (v >> 4)
    {
        case 1: case 2: case 3: case 4:
            c->volume = (unsigned char)(v - 0x10);
            break;
        case 5:
            if (v == 0x50)
                c->volume = VOLUME_FULL;
            break;
        case 8:
            volume_slide(c, v & 0xF);
            break;
        case 9:
            volume_slide(c, (unsigned char)((v & 0xF) << 4));
            break;
        case 0xA:
            c->vibrato_speed = v & 0xF;
            break;
        case 0xB:
            if (v & 0xF)
                c->vibrato_depth = v & 0xF;
            vibrato_hold(c);
            break;
        case 0xC:
            c->panning = (unsigned char)((v & 0xF) << 4);
            break;
        case 0xF:
            if (v & 0xF)
                c->porta_speed = (unsigned char)((v & 0xF) << 4);
            break;
    }
}

/** @brief The volume column on the other ticks */
static void                         volume_column_tick(tracker_channel * const c, const unsigned char v)
{
    short                           p;

    switch (v >> 4)
    {
        case 6:
            volume_slide(c, v & 0xF);
            break;
        case 7:
            volume_slide(c, (unsigned char)((v & 0xF) << 4));
            break;
        case 0xB:
            vibrato(c);
            break;
        case 0xD:
            p = c->panning - (v & 0xF);
            c->panning = (unsigned char)(p < 0 ? 0 : p);
            break;
        case 0xE:
            p = c->panning + (v & 0xF);
            c->panning = (unsigned char)(p > 255 ? 255 : p);
            break;
        case 0xF:
            tone_portamento(c);
            break;
    }
}

/** @brief An event of a row (or delayed by EDx) */
static void                         channel_event(tracker_channel * const c, const unsigned char note, const unsigned char ins,
                                                  const unsigned char vol)
{
    unsigned char                   porta;

    porta = c->effect == 3 || c->effect == 5 || (vol >> 4) == 0xF;
    if (ins != 0 && ins <= song[11])
    {
        c->instrument = song + RD32(song + SONG_HEADER_INSTRUMENTS) + (unsigned long)(ins - 1) * INSTRUMENT_SIZE;
        envelope_start(&c->volume_env, c->instrument + INSTRUMENT_VOLUME_ENVELOPE, 0);
        envelope_start(&c->panning_env, c->instrument + INSTRUMENT_PANNING_ENVELOPE, 0);
    }
    if (note == NOTE_KEY_OFF)
        channel_key_off(c);
    else if (note != 0)
    {
        if (porta && c->sample != 0 && c->audible)
        {
            const volatile unsigned char *s = c->sample;

            channel_note(c, note);
            c->sample = s;
            c->target = note_period((short)(note + (signed char)s[13] - 1), c->finetune);
        }
        else
        {
            channel_note(c, note);
            if (c->sample != 0)
            {
                c->period = note_period((short)(c->real_note - 1), c->finetune);
                c->target = 0;
                c->trigger = 1;
                c->start_offset = 0;
                if (!(c->vibrato_wave & 4))
                    c->vibrato_pos = 0;
                if (!(c->tremolo_wave & 4))
                    c->tremolo_pos = 0;
                c->retrig_count = 0;
            }
        }
    }
    if (ins != 0 && c->sample != 0 && note != NOTE_KEY_OFF)
        channel_reset_instrument(c);
    if (vol != 0)
        volume_column_first(c, vol);
}

/** @brief The effect of a channel on the first tick of its row */
static void                         effect_first(tracker_channel * const c)
{
    unsigned char                   p;
    unsigned char                   x;
    unsigned char                   y;

    p = c->param;
    x = p >> 4;
    y = p & 0xF;
    switch (c->effect)
    {
        case 0x1:
            if (p || (song_flags & SONG_PROTRACKER))
                c->porta_up = p;
            break;
        case 0x2:
            if (p || (song_flags & SONG_PROTRACKER))
                c->porta_down = p;
            break;
        case 0x3:
        case 0x5:
            if (c->effect == 0x3 && p)
                c->porta_speed = p;
            if (c->effect == 0x5 && (p || (song_flags & SONG_PROTRACKER)))
                c->volume_slide = p;
            break;
        case 0x4:
        case 0x6:
            if (c->effect == 0x4)
            {
                if (x)
                    c->vibrato_speed = x;
                if (y)
                    c->vibrato_depth = y;
            }
            else if (p || (song_flags & SONG_PROTRACKER))
                c->volume_slide = p;
            if (!(song_flags & SONG_PROTRACKER))
                vibrato_hold(c);
            break;
        case 0x7:
            if (x)
                c->tremolo_speed = x;
            if (y)
                c->tremolo_depth = y;
            break;
        case 0x8:
            c->panning = p;
            break;
        case 0x9:
            if (p)
                c->sample_offset = p;
            c->start_offset = (unsigned short)c->sample_offset << 8;
            break;
        case 0xA:
            if (p || (song_flags & SONG_PROTRACKER))
                c->volume_slide = p;
            break;
        case 0xB:
            song_jump = 1;
            song_jump_order = p;
            if (!song_break)
                song_break_row = 0;
            break;
        case 0xC:
            c->volume = p > VOLUME_FULL ? VOLUME_FULL : p;
            c->tremor_mute = 0;
            break;
        case 0xD:
            song_break = 1;
            song_break_row = (unsigned short)(x * 10 + y);
            break;
        case 0xE:
            switch (x)
            {
                case 0x1:
                    if (y)
                        c->fine_up = y;
                    period_slide(c, (short)(-(short)c->fine_up * 4));
                    break;
                case 0x2:
                    if (y)
                        c->fine_down = y;
                    period_slide(c, (short)(c->fine_down * 4));
                    break;
                case 0x4:
                    c->vibrato_wave = y;
                    break;
                case 0x5:
                    c->finetune = (signed char)((y << 4) - (y & 8 ? 256 : 0));
                    break;
                case 0x6:
                    if (y == 0)
                        c->loop_row = song_row_index;
                    else if (c->loop_count == 0)
                    {
                        c->loop_count = y;
                        song_break = 2;
                        song_break_row = c->loop_row;
                    }
                    else if (--c->loop_count != 0)
                    {
                        song_break = 2;
                        song_break_row = c->loop_row;
                    }
                    break;
                case 0x7:
                    c->tremolo_wave = y;
                    break;
                case 0xA:
                    if (y)
                        c->fine_volume_up = y;
                    volume_slide(c, (unsigned char)(c->fine_volume_up << 4));
                    break;
                case 0xB:
                    if (y)
                        c->fine_volume_down = y;
                    volume_slide(c, c->fine_volume_down);
                    break;
                case 0xC:
                    if (y == 0)
                        c->volume = 0;
                    break;
                case 0xE:
                    if (song_row_delay == 0)
                        song_row_delay = (unsigned char)(y + 1);
                    break;
            }
            break;
        case 0xF:
            if (p == 0)
                break;
            if (p < 32)
                song_speed = p;
            else
                song_set_tempo(p);
            break;
        case 16:
            song_global = p > VOLUME_FULL ? VOLUME_FULL : p;
            song_mix_changed();
            break;
        case 17:
            if (p)
                c->global_slide = p;
            break;
        case 20:
            if (p == 0)
                channel_key_off(c);
            break;
        case 21:
            if (c->instrument != 0)
            {
                envelope_start(&c->volume_env, c->instrument + INSTRUMENT_VOLUME_ENVELOPE, p);
                if (c->instrument[INSTRUMENT_VOLUME_ENVELOPE + 4] & ENVELOPE_SUSTAIN)
                    envelope_start(&c->panning_env, c->instrument + INSTRUMENT_PANNING_ENVELOPE, p);
            }
            break;
        case 25:
            if (p)
                c->panning_slide = p;
            break;
        case 27:
            if (p)
                c->retrig = p;
            break;
        case 29:
            if (p)
                c->tremor = p;
            break;
        case 33:
            if (x == 1)
            {
                if (y)
                    c->extra_up = y;
                period_slide(c, (short)-(short)c->extra_up);
            }
            else if (x == 2)
            {
                if (y)
                    c->extra_down = y;
                period_slide(c, c->extra_down);
            }
            break;
    }
}

/** @brief The effect of a channel on the ticks after the first one */
static void                         effect_tick(tracker_channel * const c)
{
    unsigned char                   p;
    unsigned char                   x;
    unsigned char                   y;
    short                           v;

    p = c->param;
    x = p >> 4;
    y = p & 0xF;
    switch (c->effect)
    {
        case 0x0:
            if (p)
            {
                v = (song_flags & SONG_PROTRACKER) ? song_tick % 3 : (unsigned char)(song_speed - song_tick) % 3u;
                c->arpeggio = (unsigned char)(v == 1 ? x : (v == 2 ? y : 0));
            }
            break;
        case 0x1:
            period_slide(c, (short)(-(short)c->porta_up * 4));
            break;
        case 0x2:
            period_slide(c, (short)(c->porta_down * 4));
            break;
        case 0x3:
            tone_portamento(c);
            break;
        case 0x4:
            vibrato(c);
            break;
        case 0x5:
            tone_portamento(c);
            volume_slide(c, c->volume_slide);
            break;
        case 0x6:
            vibrato(c);
            volume_slide(c, c->volume_slide);
            break;
        case 0x7:
            tremolo(c);
            break;
        case 0xA:
            volume_slide(c, c->volume_slide);
            break;
        case 0xE:
            if (x == 0x9 && y != 0 && song_tick % y == 0)
                c->trigger = 1;
            else if (x == 0xC && song_tick == y)
                c->volume = 0;
            break;
        case 17:
            v = song_global;
            if (c->global_slide & 0xF0)
                v += c->global_slide >> 4;
            else
                v -= c->global_slide & 0xF;
            song_global = (unsigned char)(v < 0 ? 0 : (v > VOLUME_FULL ? VOLUME_FULL : v));
            song_mix_changed();
            break;
        case 20:
            if (song_tick == p)
                channel_key_off(c);
            break;
        case 25:
            v = c->panning;
            if (c->panning_slide & 0xF0)
                v += c->panning_slide >> 4;
            else
                v -= c->panning_slide & 0xF;
            c->panning = (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v));
            break;
        case 27:
            if (++c->retrig_count >= (c->retrig & 0xF) && (c->retrig & 0xF))
            {
                c->retrig_count = 0;
                c->trigger = 1;
                v = c->volume;
                switch (c->retrig >> 4)
                {
                    case 1: v -= 1; break;
                    case 2: v -= 2; break;
                    case 3: v -= 4; break;
                    case 4: v -= 8; break;
                    case 5: v -= 16; break;
                    case 6: v = div_s32_s16((long)v * 2, 3); break;
                    case 7: v >>= 1; break;
                    case 9: v += 1; break;
                    case 0xA: v += 2; break;
                    case 0xB: v += 4; break;
                    case 0xC: v += 8; break;
                    case 0xD: v += 16; break;
                    case 0xE: v = (short)((v * 3) >> 1); break;
                    case 0xF: v <<= 1; break;
                }
                c->volume = (unsigned char)(v < 0 ? 0 : (v > VOLUME_FULL ? VOLUME_FULL : v));
            }
            break;
        case 29:
            if (c->tremor_count == 0)
            {
                c->tremor_on = (unsigned char)!c->tremor_on;
                c->tremor_count = (unsigned char)((c->tremor_on ? (c->tremor >> 4) : (c->tremor & 0xF)) + 1);
            }
            --c->tremor_count;
            c->tremor_mute = (unsigned char)!c->tremor_on;
            break;
    }
    if (c->volume_column)
        volume_column_tick(c, c->volume_column);
}

/** @brief Read the events of the row: the first tick */
static void                         song_row_first(void)
{
    const volatile unsigned char    *p;
    tracker_channel                 *c;
    tracker_channel                 *end;
    unsigned char                   k;
    unsigned char                   mask;
    unsigned char                   note;
    unsigned char                   ins;
    unsigned char                   vol;

    end = channels + song_channels;
    for (c = channels; c < end; ++c)
    {
        c->effect = 0;
        c->param = 0;
        c->volume_column = 0;
        c->arpeggio = 0;
        c->pitch_delta = 0;
        c->tremolo_delta = 0;
        c->delay_tick = 0;
    }
    p = song_row;
    while (*p != EVENT_END)
    {
        k = p[0];
        mask = p[1];
        p += 2;
        note = (mask & EVENT_NOTE) ? *p++ : 0;
        ins = (mask & EVENT_INSTRUMENT) ? *p++ : 0;
        vol = (mask & EVENT_VOLUME) ? *p++ : 0;
        if (k >= song_channels)
        {
            p += ((mask >> 3) & 1) + ((mask >> 4) & 1);
            continue;
        }
        c = &channels[k];
        c->effect = (mask & EVENT_EFFECT) ? *p++ : 0;
        c->param = (mask & EVENT_PARAMETER) ? *p++ : 0;
        c->volume_column = vol;
        if (c->effect == 0xE && (c->param >> 4) == 0xD && (c->param & 0xF) != 0)
        {
            c->delay_tick = c->param & 0xF;
            c->delay_note = note;
            c->delay_instrument = ins;
            c->delay_volume = vol;
            continue;
        }
        if (note || ins || vol)
            channel_event(c, note, ins, vol);
    }
    for (c = channels; c < end; ++c)
        if (c->delay_tick == 0)
            effect_first(c);
    song_row = p + 1;
}

/** @brief The next row (an order further at the end of the pattern, a jump, a break, a loop) */
static void                         song_next_row(void)
{
    unsigned short                  row;

    if (song_row_delay != 0 && --song_row_delay != 0)
    {
        song_row_repeats = 1;
        return;
    }
    song_row_repeats = 0;
    if (song_break == 2)
    {
        song_break = 0;
        song_jump = 0;
        song_enter_pattern(song_break_row);
        return;
    }
    if (song_jump || song_break)
    {
        row = song_break_row;
        song_order = song_jump ? song_jump_order : (unsigned char)(song_order + 1);
        song_jump = 0;
        song_break = 0;
    }
    else
    {
        if (++song_row_index < song_rows)
            return;
        row = 0;
        ++song_order;
    }
    if (song_order >= song_orders)
    {
        if (!song_loop)
        {
            song_state = SONG_ENDED;
            return;
        }
        song_order = song[6] < song_orders ? song[6] : 0;
        RAM16(JO_DRIVER_SONG_LOOPS) = RAM16(JO_DRIVER_SONG_LOOPS) + 1;
    }
    song_enter_pattern(row);
}

/** @brief The registers of the slot of a channel (its volume, its pitch, its panning) */
static void                         channel_output(tracker_channel * const c, unsigned short * const keys)
{
    const volatile unsigned char    *s;
    unsigned long                   start;
    unsigned short                  length;
    unsigned short                  loop_start;
    unsigned short                  loop_end;
    unsigned short                  offset;
    unsigned short                  v;
    unsigned short                  tl;
    unsigned char                   pan;
    unsigned char                   slot;
    short                           pitch;
    short                           p;
    unsigned long                   key;

    slot = c->slot;
    s = c->sample;
    if (s == 0)
        return;
    p = (short)c->volume + c->tremolo_delta;
    p = p < 0 ? 0 : (p > VOLUME_FULL ? VOLUME_FULL : p);
    if (c->tremor_mute)
        p = 0;
    key = ((unsigned long)p << 24) | ((unsigned long)((c->volume_env.flags & ENVELOPE_ON) ? c->volume_env.value : VOLUME_FULL) << 16) |
          c->fadeout;
    if (c->trigger || key != c->level_key)
    {
        c->level_key = key;
        v = (unsigned short)mul_u16((unsigned short)p, (c->volume_env.flags & ENVELOPE_ON) ? c->volume_env.value : VOLUME_FULL);
        v = (unsigned short)(mul_u16(v, (unsigned short)(c->fadeout >> 8)) >> 7);
        v = (unsigned short)(mul_u16(v, song_global) >> 6);
        v = (unsigned short)(mul_u16(v, song_volume) >> 7);
        c->tl = volume_tl[v >> 4];
    }
    tl = c->tl;
    key = ((unsigned short)c->panning << 8) | ((c->panning_env.flags & ENVELOPE_ON) ? c->panning_env.value : PANNING_NO_ENVELOPE);
    if (c->trigger || (unsigned short)key != c->panning_key)
    {
        c->panning_key = (unsigned short)key;
        pan = c->panning;
        if (c->panning_env.flags & ENVELOPE_ON)
        {
            p = (short)(pan > PANNING_CENTER ? 255 - pan : pan);
            p = (short)(pan + div_s32_s16(mul_s16((short)c->panning_env.value - 32, p), 32));
            pan = (unsigned char)(p < 0 ? 0 : (p > 255 ? 255 : p));
        }
        p = (short)pan - PANNING_CENTER;
        if (p < 0)
            c->pan = (unsigned char)(SLOT_PAN_LEFT_SIDE | panning_steps[(PANNING_ROUND - p) >> 3]);
        else
            c->pan = panning_steps[(p + PANNING_ROUND) >> 3];
    }
    pan = c->pan;
    p = (short)(c->period + c->pitch_delta);
    if (c->trigger || p != c->pitch_key || c->arpeggio != c->pitch_arpeggio)
    {
        c->pitch_key = p;
        c->pitch_arpeggio = c->arpeggio;
        c->pitch = (short)(period_pitch(p) + c->arpeggio * PITCH_PER_SEMITONE + s[15] * PITCH_PER_OCTAVE);
    }
    pitch = c->pitch;
    if (c->instrument != 0 && c->instrument[INSTRUMENT_VIBRATO + 2] != 0)
    {
        const volatile unsigned char *vib = c->instrument + INSTRUMENT_VIBRATO;
        unsigned short depth = vib[2];

        if (vib[1] != 0 && c->autovib_sweep < vib[1])
            depth = (unsigned short)div_u32_u16(mul_u16(depth, ++c->autovib_sweep), vib[1]);
        pitch += (short)(mul_s16(wave_value(vib[0], (unsigned char)(c->autovib_pos >> 2)), (short)depth) >> 6);
        c->autovib_pos = (unsigned char)(c->autovib_pos + vib[3]);
    }
    if (c->trigger)
    {
        c->trigger = 0;
        length = RD16(s + 4);
        offset = c->start_offset;
        if (offset >= length)
        {
            c->audible = 0;
            SCSP_SLOT(slot, 0) = SCSP_SLOT(slot, 0) & KEY_MASK;
            *keys |= 1;
            return;
        }
        start = (unsigned long)song + RD32(s) + ((unsigned long)offset << (s[10] & SAMPLE_16BITS));
        loop_start = RD16(s + 6);
        loop_end = RD16(s + 8);
        loop_start = loop_start > offset ? loop_start - offset : 0;
        loop_end = (unsigned short)(loop_end - offset);
        if (((s[10] >> 1) & 3) == 0)
            loop_end = (unsigned short)(length - offset - 1);
        c->last_pitch = (short)~pitch;
        c->last_tl = (unsigned char)~tl;
        c->last_pan = (unsigned char)~pan;
        c->audible = 1;
        SCSP_SLOT(slot, 0) = (unsigned short)((((s[10] >> 1) & 3) << SLOT_LOOP_SHIFT) |
                                              ((s[10] & SAMPLE_16BITS) ? 0 : SLOT_PCM8) | ((start >> 16) & 0xF));
        SCSP_SLOT(slot, 2) = (unsigned short)start;
        SCSP_SLOT(slot, SLOT_LOOP_START) = loop_start;
        SCSP_SLOT(slot, SLOT_LOOP_END) = loop_end;
        SCSP_SLOT(slot, SLOT_ENVELOPE) = SLOT_ATTACK_MAX;
        SCSP_SLOT(slot, SLOT_RELEASE) = SLOT_RELEASE_MAX;
        SCSP_SLOT(slot, SLOT_MODULATION) = 0;
        SCSP_SLOT(slot, SLOT_LFO) = 0;
        SCSP_SLOT(slot, SLOT_DSP_INPUT) = 0;
        *keys |= 2;
    }
    if (!c->audible)
        return;
    if (pitch != c->last_pitch)
    {
        c->last_pitch = pitch;
        SCSP_SLOT(slot, SLOT_PITCH) = pitch_register(pitch);
    }
    if (tl != c->last_tl)
    {
        c->last_tl = (unsigned char)tl;
        SCSP_SLOT(slot, SLOT_TOTAL_LEVEL) = tl;
    }
    if (pan != c->last_pan)
    {
        c->last_pan = pan;
        SCSP_SLOT(slot, SLOT_MIXER) = (unsigned short)(SLOT_DIRECT_MAX | ((unsigned short)pan << SLOT_PAN_SHIFT) |
                                                       (SCSP_SLOT(slot, SLOT_MIXER) & SLOT_EFFECT_MASK));
    }
}

/** @brief Count an overflow of timer B during a long tick (many channels): the song keeps its tempo */
static void                         song_clock_poll(void)
{
    if (SCSP_COMMON(COMMON_SCIPD) & SCIPD_TIMER_B)
    {
        SCSP_COMMON(COMMON_SCIRE) = SCIPD_TIMER_B;
        song_clock += CLOCK_STEP;
    }
}

/** @brief A tick of the song */
static void                         song_tick_run(void)
{
    tracker_channel                 *c;
    tracker_channel                 *end;
    unsigned short                  keys;
    unsigned short                  triggered;

    end = channels + song_channels;
    if (song_tick == 0)
    {
        if (!song_row_repeats)
            song_row_first();
        else
            for (c = channels; c < end; ++c)
                effect_first(c);
    }
    else
        for (c = channels; c < end; ++c)
        {
            if (c->delay_tick != 0 && song_tick == c->delay_tick)
            {
                c->delay_tick = 0;
                channel_event(c, c->delay_note, c->delay_instrument, c->delay_volume);
                effect_first(c);
                continue;
            }
            if (c->delay_tick == 0)
                effect_tick(c);
        }
    song_clock_poll();
    for (c = channels; c < end; ++c)
    {
        if (c->instrument == 0)
            continue;
        if (c->volume_env.flags & ENVELOPE_ON)
            envelope_step(&c->volume_env, c->key_off);
        if (c->panning_env.flags & ENVELOPE_ON)
            envelope_step(&c->panning_env, c->key_off);
        if (c->key_off)
        {
            unsigned short fade = RD16(c->instrument + INSTRUMENT_FADEOUT);

            c->fadeout = c->fadeout > fade ? c->fadeout - fade : 0;
        }
    }
    // The slots retriggered: off first, then programmed and on together (the SCSP runs the keys at a sample)
    triggered = 0;
    for (c = channels; c < end; ++c)
        if (c->trigger)
        {
            SCSP_SLOT(c->slot, 0) = SCSP_SLOT(c->slot, 0) & KEY_MASK;
            triggered = 1;
        }
    if (triggered)
    {
        key_execute();
        wait_samples();
    }
    keys = 0;
    for (c = channels; c < end; ++c)
    {
        song_clock_poll();
        triggered = c->trigger;
        channel_output(c, &keys);
        if (triggered && c->audible)
            SCSP_SLOT(c->slot, 0) = (SCSP_SLOT(c->slot, 0) & KEY_MASK) | KEY_ON;
    }
    if (keys)
        key_execute();
    if (++song_tick >= song_speed)
    {
        song_tick = 0;
        song_next_row();
    }
    RAM16(JO_DRIVER_SONG_ORDER) = song_order;
    RAM16(JO_DRIVER_SONG_ROW) = song_row_index;
}

static void                         song_silence(void)
{
    unsigned char                   k;

    for (k = 0; k < song_channels; ++k)
    {
        channels[k].audible = 0;
        SCSP_SLOT(channels[k].slot, 0) = SCSP_SLOT(channels[k].slot, 0) & KEY_MASK;
    }
    key_execute();
}

/** @brief JO_DRIVER_SONG_PLAY: the song, the slots of its channels (a mask: the channel n on the n-th slot set) */
static void                         song_start(const unsigned long address, const unsigned long slots, const unsigned short flags)
{
    tracker_channel                 *c;
    unsigned char                   k;
    unsigned char                   slot;
    unsigned short                  i;

    if (song_state == SONG_PLAYING || song_state == SONG_PAUSED)
        song_silence();
    song = (const volatile unsigned char *)RAM_AT(address);
    song_channels = song[4] > TRACKER_CHANNELS ? TRACKER_CHANNELS : song[4];
    song_orders = song[5];
    song_flags = song[7];
    song_speed = song[8] ? song[8] : 1;
    song_global = song[10];
    song_pitch = (short)RD16(song + SONG_HEADER_PITCH);
    song_loop = (unsigned char)(flags & 1);
    song_set_tempo(song[9] ? song[9] : 125);
    slot = 0;
    for (k = 0; k < song_channels; ++k)
    {
        c = &channels[k];
        for (i = 0; i < sizeof(tracker_channel); ++i)
            ((unsigned char *)c)[i] = 0;
        while (slot < SLOTS && !(slots & (1UL << slot)))
            ++slot;
        c->slot = slot < SLOTS ? slot : SLOTS - 1;
        ++slot;
        c->panning = song[SONG_HEADER_PANNING + k];
        c->volume_env.env = no_envelope;
        c->panning_env.env = no_envelope;
    }
    song_order = 0;
    song_tick = 0;
    song_jump = 0;
    song_break = 0;
    song_row_delay = 0;
    song_row_repeats = 0;
    song_clock = 0;
    RAM16(JO_DRIVER_SONG_LOOPS) = 0;
    if (song_orders == 0)
    {
        song_state = SONG_ENDED;
        return;
    }
    song_enter_pattern(0);
    song_state = SONG_PLAYING;
}

/** @brief The commands of the songs (JO_DRIVER_SONG_xxx) */
static void                         song_command(const volatile unsigned short * const cmd)
{
    switch (cmd[0] >> 8)
    {
        case JO_DRIVER_SONG_PLAY:
            song_volume = (unsigned char)(cmd[6] > SONG_VOLUME_FULL ? SONG_VOLUME_FULL : cmd[6]);
            song_start(((unsigned long)cmd[1] << 16) | cmd[2], ((unsigned long)cmd[3] << 16) | cmd[4], cmd[5]);
            break;
        case JO_DRIVER_SONG_STOP:
            if (song_state != SONG_STOPPED)
                song_silence();
            song_state = SONG_STOPPED;
            break;
        case JO_DRIVER_SONG_PAUSE:
            if (song_state == SONG_PLAYING)
            {
                song_silence();
                song_state = SONG_PAUSED;
            }
            break;
        case JO_DRIVER_SONG_RESUME:
            if (song_state == SONG_PAUSED)
            {
                unsigned char k;

                // (the notes start again on their next trigger: the samples were stopped)
                for (k = 0; k < song_channels; ++k)
                    channels[k].audible = 0;
                song_state = SONG_PLAYING;
            }
            break;
        case JO_DRIVER_SONG_VOLUME:
            song_volume = (unsigned char)(cmd[1] > SONG_VOLUME_FULL ? SONG_VOLUME_FULL : cmd[1]);
            song_mix_changed();
            break;
    }
    RAM16(JO_DRIVER_SONG_STATE) = song_state;
}

/** @brief Timer B overflowed (256 samples): the ticks of the song due */
static void                         song_time(void)
{
    SCSP_COMMON(COMMON_SCIRE) = SCIPD_TIMER_B;
    if (song_state != SONG_PLAYING)
        return;
    song_clock += CLOCK_STEP;
    while (song_clock >= song_tick_length && song_state == SONG_PLAYING)
    {
        song_clock -= song_tick_length;
        song_tick_run();
    }
    if (song_state == SONG_ENDED)
        song_silence();
    RAM16(JO_DRIVER_SONG_STATE) = song_state;
}

static void                         song_init(void)
{
    song_state = SONG_STOPPED;
    song_volume = SONG_VOLUME_FULL;
    // (timer B counts each sample from 0: it overflows each 256 samples, never written again)
    SCSP_COMMON(COMMON_TIMER_B) = 0;
    SCSP_COMMON(COMMON_SCIRE) = SCIPD_TIMER_B;
}

/*
** END OF FILE
*/
