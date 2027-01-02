/** @file pc_sound.c
 *  @brief The sound chip (SCSP) in software: reads its registers and its sound RAM, and makes the sound.
 *
 *  The chip has 32 "slots": each one plays samples from the sound RAM, over and over or once, at its own speed (its
 *  pitch), loudness and place between left and right. The sound is their sum, 44100 times a second. A slot can also:
 *    - fade by itself after its start (its envelope: attack, then two decays, one after the other)
 *    - tremble (its LFO: the loudness, the pitch)
 *    - play a noise instead of samples
 *    - bend another one: what a slot gives moves the place where another one reads its samples (FM: bells, metal)
 *    - send its sound to the DSP, a small processor of the chip: jo's program for it is a reverberation (pc_sound_dsp.c)
 *  And the CD's music is mixed with them (pc_cd_audio.c).
 *
 *  jo writes a slot's registers, then "executes the keys": the slots with their key bit set start, the others stop. In
 *  the memory of a PC nothing happens by itself when a register is written, so jo calls __jo_pc_sound_keys() there
 *  (JO_SOUND_KEYS() in jo/pc.h). The other registers are read as the sound is made: a pitch or a loudness changed while
 *  a sound plays is heard at once, as the engine's is.
 *
 *  The samples stay as they are on the disc: 8 bits, or 16 bits with the high byte first.
 *
 *  Not done: the 68000 with a program of the game's own (jo's driver: pc_sound_driver.c), MIDI, a loop played backwards.
 */
#include <math.h>
#include <stdbool.h>
#include <string.h>
#include "pc_internal.h"
#include "pc_saturn.h"

#define SOUND_RAM       ((const unsigned char *)0x25A00000)
#define SOUND_RAM_MASK  0x7FFFFu
#define SLOTS           32
#define SLOT_AT(S, OFFSET) PC_AT(0x25B00000 + (S) * 32 + (OFFSET))
#define SLOT(S, OFFSET) pc_get16(SLOT_AT(S, OFFSET))
/* (jo writes this register by bytes: the memory's size, then the loudness of the whole) */
#define MASTER_VOLUME   (*(const volatile unsigned char *)0x25B00401 & 15)
#define MONITOR         PC_AT(0x25B00408)

/* The slots where the CD's left and right sides come in */
#define CD_SLOT         16

/* The position in a sound: 18 bits after the point. The pitch register has 10, and up to 8 octaves down */
#define POINT           18

/* The envelope: how far down from the slot's loudness, in octaves here: each one is half as loud (6 dB) */
enum { ATTACK, DECAY, SUSTAIN };
#define SILENT          16.0f

typedef struct
{
    int                 keyed;          // the last key executed: a second "on" does nothing until an "off"
    int                 playing;
    float               release;        // 1, or falling to 0 after the key off
    unsigned int        start, loop_start, end, control;
    unsigned long long  position;
    unsigned int        step;
    float               left, right;
    float               send;           // to the DSP, on its input
    unsigned int        input;
    int                 stage;          // of the envelope
    float               down;
    float               attack, decay, decay_to, sustain;   // octaves a sample; octaves
    bool                fades;          // the envelope changes something
    unsigned int        since;          // `rendered` when it was started
    float               loudness, quiet;    // of the slot, as a factor, and in octaves down
    unsigned int        lfo, lfo_step;  // the place in a turn: 2^32 for the whole turn
    int                 tremolo_wave, vibrato_wave;
    float               tremolo, vibrato;   // octaves, and the part of the pitch
    unsigned int        from_x, from_y; // FM: the outputs that move the reading, how far they do
    float               depth;
    float               noise;          // the LFO's own, a value for each turn
} slot;

static slot             slots[SLOTS];
static float            level_of[256];  // TL: the loudness, 0 the loudest
static float            release_step;   // the factor for each sample
static float            fall_of[32];    // the envelope's rates: octaves a sample

/* What the slots gave, this sample and the one before: 32 each. A slot names another by its distance from itself */
static float            outputs[64];
static unsigned int     output_at;
static unsigned int     random_bits = 1;
static unsigned int     rendered;       // samples since the program started

pc_sound_clock          pc_sound_driver;    // jo's driver for the 68000, when the game has it

static float            decibels(float db) { return powf(10.0f, db / 20.0f); }

/* The chip's own way from octaves down to a factor: half as loud each octave, and a straight line between */
static float            quieter(float octaves)
{
    const int           whole = (int)octaves;

    return ldexpf(1 - (octaves - (float)whole) / 2, -whole);
}

static void             make_tables(void)
{
    /* The milliseconds of a fall by 96 dB at each rate (measured by jo's author on Mednafen's: jo_audio_decay_rate()) */
    static const unsigned int times[31] = {126595, 94970, 63298, 47485, 31649, 23742, 15824, 11871, 7912, 5936, 3956, 2968, 1978,
                                           1484, 989, 742, 495, 371, 247, 186, 124, 93, 62, 46, 31, 23, 15, 12, 8, 6, 6};

    for (int i = 0; i < 256; ++i)
        level_of[i] = quieter((float)i / 16);   // (near 0.375 dB a step, as jo says, but not it)
    release_step = decibels(-96.0f / (0.006f * PC_SOUND_RATE));
    for (int i = 1; i < 32; ++i)
        fall_of[i] = SILENT / ((float)times[i - 1] * 0.001f * PC_SOUND_RATE);
}

/* What can change while a slot plays */
static void             read_live(slot *s, unsigned int n)
{
    /* How many times a second the LFO goes round, what it does at most to the loudness (octaves) and to the pitch (1/100 of a
       semitone) */
    static const float  turns[32] = {0.17f, 0.19f, 0.23f, 0.27f, 0.34f, 0.39f, 0.45f, 0.55f, 0.68f, 0.78f, 0.92f, 1.10f, 1.39f, 1.60f,
                                     1.87f, 2.27f, 2.87f, 3.31f, 3.92f, 4.79f, 6.15f, 7.18f, 8.60f, 10.8f, 14.4f, 17.2f, 21.5f, 28.7f,
                                     43.1f, 57.4f, 86.1f, 172.3f};
    static const float  tremolos[8] = {0, 0.0625f, 0.125f, 0.25f, 0.5f, 1, 2, 4}, vibratos[8] = {0, 7, 13.5f, 27, 55, 112, 230, 494};
    const unsigned int  pitch = SLOT(n, 0x10), mixer = SLOT(n, 0x16), lfo = SLOT(n, 0x12), dsp = SLOT(n, 0x14);
    const unsigned int  envelope = SLOT(n, 0x08), release = SLOT(n, 0x0A), modulation = SLOT(n, 0x0E);
    const int           octave = (int)((pitch >> 11) & 15) - ((pitch & 0x4000) ? 16 : 0);   // -8 to 7
    const unsigned int  step = (1024 + (pitch & 1023)) << (POINT - 10);
    const int           direct = (int)(mixer >> 13), pan = (int)(mixer >> 8) & 31;
    const float         loudness = level_of[SLOT(n, 0x0C) & 255];
    float               level = direct == 0 ? 0 : loudness * decibels(-6.02f * (float)(7 - direct));
    /* The pan makes one side quieter, 3 dB a step (15: silent); its bit 4 says which */
    const float         other = (pan & 15) == 15 ? 0 : decibels(-3.01f * (float)(pan & 15));

    s->step = octave >= 0 ? step << octave : step >> -octave;
    s->left = level * ((pan & 16) ? 1 : other);
    s->right = level * ((pan & 16) ? other : 1);
    s->loudness = loudness;
    s->quiet = (float)(SLOT(n, 0x0C) & 255) / 16;
    s->send = (dsp & 7) == 0 ? 0 : loudness * decibels(-6.02f * (float)(7 - (dsp & 7)));
    s->input = (dsp >> 3) & 15;
    s->tremolo = tremolos[lfo & 7];
    s->attack = (envelope & 31) == 31 ? SILENT : fall_of[envelope & 31] * 14;
    s->decay = fall_of[(envelope >> 6) & 31];
    s->sustain = fall_of[envelope >> 11];
    s->decay_to = (float)((release >> 5) & 31) / 2;
    s->fades = s->attack < SILENT || s->tremolo > 0 || s->decay > 0 || s->sustain > 0 || s->down > 0;
    s->lfo_step = (unsigned int)(turns[(lfo >> 10) & 31] * (4294967296.0f / PC_SOUND_RATE));
    s->tremolo_wave = (lfo >> 3) & 3;
    s->vibrato_wave = (lfo >> 8) & 3;
    s->vibrato = vibratos[(lfo >> 5) & 7] * (0.0005778f / 2);    // (2^(1 / 1200) - 1 for each 1/100 of a semitone)
    if (lfo & 0x8000)
        s->lfo = 0;
    s->from_x = (modulation >> 6) & 63;
    s->from_y = modulation & 63;
    /* (under 5: nothing. The sum of the two outputs, 16 bits, over 2^(16 - MDL): samples) */
    s->depth = (modulation >> 12) < 5 ? 0 : ldexpf(1, (int)(modulation >> 12) - 16);
}

/* (the sound card's lock is held) */
void                    pc_sound_keys(void)
{
    for (unsigned int n = 0; n < SLOTS; ++n)
    {
        slot            *s = &slots[n];
        const unsigned int control = SLOT(n, 0);

        pc_put16(SLOT_AT(n, 0), control & ~0x1000u);
        if ((control & 0x0800) && !s->keyed)
        {
            s->keyed = s->playing = 1;
            s->control = control;
            s->start = (control & 15) << 16 | SLOT(n, 2);
            s->loop_start = SLOT(n, 4);
            s->end = SLOT(n, 6);
            s->position = 0;
            s->since = rendered;
            s->release = 1;
            s->stage = (SLOT(n, 0x08) & 31) == 31 ? DECAY : ATTACK;
            s->down = s->stage == ATTACK ? SILENT : 0;
        }
        else if (!(control & 0x0800) && s->keyed)
        {
            /* (it fades with the settings it had: its registers are about to be another sound's) */
            read_live(s, n);
            s->keyed = 0;
        }
    }
}

void                    __jo_pc_sound_keys(void)
{
    pc_audio_lock();
    pc_sound_keys();
    pc_audio_unlock();
}

_Bool                   pc_sound_plays(void)
{
    bool                plays = pc_cd_plays();

    pc_audio_lock();
    for (int n = 0; n < SLOTS; ++n)
        plays |= slots[n].playing;
    pc_audio_unlock();
    return plays;
}

/* The sound card goes on when a picture is late: the time of a slot isn't the one of the VBLANKs then */
int                     __jo_pc_sound_played(int slot_number, unsigned int samples_a_second)
{
    unsigned int        played;

    if (!pc_audio_live)
        return -1;
    pc_audio_lock();
    played = rendered - slots[slot_number].since;
    pc_audio_unlock();
    return (int)((unsigned long long)played * samples_a_second / PC_SOUND_RATE);
}

/* The chip can say where a slot is in its sound, in blocks of 4096 samples: jo's music from the CD follows it */
void                    __jo_pc_sound_monitor(void)
{
    const unsigned int  asked = pc_get16(MONITOR);

    pc_audio_lock();
    pc_put16(MONITOR, (asked & 0xF800) | (unsigned int)((slots[(asked >> 11) & 31].position >> (POINT + 12)) & 15) << 7);
    pc_audio_unlock();
}

static float            sample(const slot *s, unsigned int n)
{
    if (s->control & 0x10)
        return (float)((signed char)SOUND_RAM[(s->start + n) & SOUND_RAM_MASK] * 256);
    n = s->start + n * 2;
    return (float)(short)(SOUND_RAM[n & SOUND_RAM_MASK] << 8 | SOUND_RAM[(n + 1) & SOUND_RAM_MASK]);
}

static float            noise(void)
{
    random_bits = (random_bits >> 1) ^ (-(random_bits & 1) & 0xB4BCD35Cu);
    return (float)(short)random_bits;
}

/* The wave of an LFO at its place, 0 to 1: a saw, a square, a triangle, a noise */
static float            lfo_wave(const slot *s, int wave)
{
    const float         at = (float)(s->lfo >> 8) / 16777216.0f;

    return wave == 0 ? at : wave == 1 ? (at < 0.5f ? 0.0f : 1.0f) : wave == 2 ? (at < 0.5f ? at * 2 : 2 - at * 2) : s->noise;
}

/* A sample further in the envelope: up at once or slowly, down to a level, then down at another speed */
static void             envelope_step(slot *s)
{
    if (s->stage == ATTACK)
    {
        if ((s->down -= s->attack) <= 0)
        {
            s->down = 0;
            s->stage = DECAY;
        }
    }
    else if (s->stage == DECAY)
    {
        if ((s->down += s->decay) >= s->decay_to && s->decay_to > 0)
            s->stage = SUSTAIN;
        else if (s->decay_to <= 0)      // (no first decay: at once the second one)
        {
            s->down -= s->decay;
            s->stage = SUSTAIN;
        }
    }
    else
        s->down += s->sustain;
    if (s->down > SILENT)
        s->down = SILENT;
}

/* The next sample of a slot, before its place between left and right */
static float            play(slot *s, const unsigned int number)
{
    const int           loops = (s->control & 0x60) != 0 && s->loop_start < s->end;
    unsigned int        n = (unsigned int)(s->position >> POINT), next;
    float               a, between;

    if (n >= s->end)
    {
        if (!loops)
        {
            s->playing = 0;
            return 0;
        }
        n = s->loop_start + (n - s->loop_start) % (s->end - s->loop_start);
        s->position = (unsigned long long)n << POINT | (s->position & ((1 << POINT) - 1));
    }
    if (((s->control >> 7) & 3) == 1)
        a = noise();
    else if (((s->control >> 7) & 3) > 1)
        a = 0;
    else if (s->depth > 0)
    {
        /* Bent by others: it reads before or after its place (the sound RAM must have the wave there too) */
        const float moved = (outputs[(output_at + number + s->from_x) & 63] + outputs[(output_at + number + s->from_y) & 63]) * s->depth;
        const float at = (float)(s->position & ((1 << POINT) - 1)) / (1 << POINT) + moved, whole = floorf(at);

        n += (unsigned int)(int)whole;
        a = sample(s, n);
        a += (sample(s, n + 1) - a) * (at - whole);
    }
    else
    {
        next = n + 1 < s->end || !loops ? n + 1 : s->loop_start;
        /* Between two samples: on the straight line from one to the other, as the chip does */
        between = (float)(s->position & ((1 << POINT) - 1)) / (1 << POINT);
        a = sample(s, n);
        a = a + (sample(s, next) - a) * between;
    }
    a = a * s->release;
    if (s->fades)
    {
        /* (all that makes it quieter added up, then the factor. The slot's own loudness is in it, and comes later too) */
        envelope_step(s);
        a *= s->down >= SILENT ? 0 : quieter(s->quiet + s->down + s->tremolo * lfo_wave(s, s->tremolo_wave)) / s->loudness;
    }
    if (s->vibrato > 0)
        s->position += (unsigned long long)((float)s->step * (1 + s->vibrato * (2 * lfo_wave(s, s->vibrato_wave) - 1)));
    else
        s->position += s->step;
    if (s->lfo + s->lfo_step < s->lfo)
        s->noise = (noise() + 32768) / 65536;
    s->lfo += s->lfo_step;
    if (!s->keyed)
    {
        /* The key off: silent in 6 ms rather than at once, which would click */
        s->release *= release_step;
        if (s->release < 0.0001f)
            s->playing = 0;
    }
    return a;
}

/* An outside sound, or one of the DSP's: a slot's other loudness and place */
static void             mix_effect(unsigned int n, float a, float *out)
{
    const unsigned int  mixer = SLOT(n, 0x16), level = (mixer >> 5) & 7, pan = mixer & 31;
    const float         other = (pan & 15) == 15 ? 0 : decibels(-3.01f * (float)(pan & 15));

    if (level == 0)
        return;
    a *= decibels(-6.02f * (float)(7 - level));
    out[0] += a * ((pan & 16) ? 1 : other);
    out[1] += a * ((pan & 16) ? other : 1);
}

#define SOME            256

/* The next samples, left and right */
void                    pc_sound_render(short *out, int count)
{
    static float        sum[2 * SOME], sends[SOME][16], effects[SOME][2];
    static short        cd[2 * SOME];

    if (release_step == 0)
        make_tables();
    while (count > 0)
    {
        /* (with the driver: a millisecond at a time, it changes the slots that often) */
        const int       most = pc_sound_driver != NULL ? 44 : SOME, some = count < most ? count : most;
        bool            sent = false;
        float           master;

        memset(sum, 0, sizeof(sum));
        pc_audio_lock();
        if (pc_sound_driver != NULL)
            pc_sound_driver(some);
        master = MASTER_VOLUME == 0 ? 0 : decibels(-3.01f * (float)(15 - MASTER_VOLUME));
        for (unsigned int n = 0; n < SLOTS; ++n)
            if (slots[n].playing)
            {
                if (slots[n].keyed)
                    read_live(&slots[n], n);
                sent |= slots[n].send > 0;
            }
        if (sent)
            memset(sends, 0, sizeof(sends));
        /* Sample by sample, all the slots each time: one can bend another */
        for (int i = 0; i < some; ++i)
        {
            for (unsigned int n = 0; n < SLOTS; ++n)
            {
                slot    *s = &slots[n];
                float   a;

                if (!s->playing)
                {
                    outputs[(output_at + n) & 63] = 0;
                    continue;
                }
                a = play(s, n);
                outputs[(output_at + n) & 63] = a * s->loudness;
                sum[i * 2] += a * s->left;
                sum[i * 2 + 1] += a * s->right;
                if (sent)
                    sends[i][s->input] += a * s->send;
            }
            output_at ^= 32;
        }
        /* The reverberation (it goes on after the last sound), then the CD: through the other half of some slots' mixer */
        if (pc_sound_dsp(sent ? sends : NULL, effects, some))
            for (int i = 0; i < some; ++i)
            {
                mix_effect(0, effects[i][0], sum + i * 2);
                mix_effect(1, effects[i][1], sum + i * 2);
            }
        if (pc_cd_audio(cd, some))
            for (int i = 0; i < some; ++i)
            {
                mix_effect(CD_SLOT, cd[i * 2], sum + i * 2);
                mix_effect(CD_SLOT + 1, cd[i * 2 + 1], sum + i * 2);
            }
        rendered += (unsigned int)some;
        pc_audio_unlock();
        for (int i = 0; i < some * 2; ++i)
        {
            const float v = sum[i] * master;

            *out++ = (short)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
        count -= some;
    }
}
