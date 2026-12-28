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
** INCLUDES
*/
#include <stdbool.h>
#include "jo/conf.h"
#include "jo/types.h"
#include "jo/sega_saturn.h"
#include "jo/smpc.h"
#include "jo/core.h"
#include "jo/audio.h"
#include "jo/tools.h"
#include "jo/malloc.h"
#include "jo/fs.h"
#include "jo/math.h"
#include "internal/sega_saturn.h"
#include "internal/fs.h"
#include "internal/audio.h"

#ifdef JO_COMPILE_WITH_AUDIO_SUPPORT

/*
** By default the sound CPU (68000) runs an idle loop: sounds are played by programming the SCSP slots directly from the
** SH-2. PCM data are copied in sound RAM.
**
** Options (makefile of the game):
**   JO_COMPILE_WITH_AUDIO_DRIVER_MODULE = 1   the 68000 runs a driver (sound_driver/driver.c): the SH-2 writes commands
**                                             in the sound RAM and the 68000 programs the slots (no wait on the SH-2
**                                             between a key off and a key on), the pitches glide (each millisecond),
**                                             the tones (FM, noise: jo_audio_play_tone())
**   JO_COMPILE_WITH_AUDIO_DSP_MODULE = 1      the DSP of the SCSP runs a reverberation (dsp/reverb.scsp):
**                                             jo_audio_set_reverb(), the reverb field of the sounds; its ring buffer
**                                             takes the last 16 KB of the sound RAM
**   JO_COMPILE_WITH_AUDIO_TRACKER_MODULE = 1  the driver (enabled with it) also plays the songs of the trackers (MOD
**                                             and XM converted to .JOT by Compiler/COMMON/jo_tracker.py):
**                                             jo_audio_play_song(), its tempo independent of the frame rate
*/

#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
# ifdef JO_COMPILE_WITH_AUDIO_TRACKER_SUPPORT
#  define JO_DRIVER_TRACKER
# endif
# include "sound_driver/protocol.h"
# include "audio_driver_68k.h"
#endif
#ifdef JO_COMPILE_WITH_AUDIO_DSP_SUPPORT
# include "scsp_dsp_reverb.h"
#endif

/*
** INTERNAL MACROS
*/
#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
/** @brief The waveform of the tones: a sine of 1024 samples (16 bits), with 256 samples before and after (the FM moves
 *  the reads around the sample played) */
# define JO_AUDIO_TONE_SAMPLES              (1024)
# define JO_AUDIO_TONE_GUARD                (256)
# define JO_AUDIO_TONE_WAVE                 (JO_DRIVER_AREA_END)
/** @brief The first sample of the loop of the tones (offset in sound RAM) */
# define JO_AUDIO_TONE_START                (JO_AUDIO_TONE_WAVE + JO_AUDIO_TONE_GUARD * 2)
/** @brief Sound RAM area used for PCM data (the driver and the waveform of the tones are below) */
# define JO_AUDIO_PCM_AREA_START            (JO_AUDIO_TONE_WAVE + (JO_AUDIO_TONE_SAMPLES + 2 * JO_AUDIO_TONE_GUARD) * 2)
#else
/** @brief Sound RAM area used for PCM data (the 68000 program is below) */
# define JO_AUDIO_PCM_AREA_START            (0x01000)
#endif
#ifdef JO_COMPILE_WITH_AUDIO_DSP_SUPPORT
/** @brief The ring buffer of the DSP: the end of the sound RAM (8 KB aligned) */
# define JO_AUDIO_DSP_RING                  (0x80000 - JO_SCSP_DSP_REVERB_RING_WORDS * 2)
# define JO_AUDIO_PCM_AREA_END              (JO_AUDIO_DSP_RING)
#else
# define JO_AUDIO_PCM_AREA_END              (0x80000)
#endif
/** @brief Milliseconds in a second (the times of the notes of the tunes) */
# define JO_AUDIO_MS_PER_SECOND             (1000)
/** @brief The room of the sound RAM kept for the sounds copied when they play (not resident: jo_audio_make_resident()) */
# define JO_AUDIO_COPIED_ROOM               (0x8000)
/** @brief Sounds are copied in sound RAM by 32 bits words */
# define JO_AUDIO_ALIGN(SIZE)               (((SIZE) + 3) & ~3)
/** @brief Sounds kept in sound RAM (more sounds than entries: a sound played again is copied again, over the oldest one,
 *  maybe still playing: a loop (the engine of a vehicle) then played the new data, a strident noise) */
# define JO_AUDIO_CACHE_ENTRIES             (64)
/** @brief Maximum sample count of a sound (the loop end register is 16 bits) */
# define JO_AUDIO_MAX_SAMPLES               (0xFFFF)
/** @brief A loop plays until its channel is stopped (VBLANK count: about 6 months at 60 Hz) */
# define JO_AUDIO_LOOP_VBLANKS              (0x3FFFFFFF)
/** @brief CD audio volume (0 to 7) */
# define JO_AUDIO_CDDA_LEVEL                (JO_AUDIO_CD_VOLUME_MAX)
/** @brief CD audio endless repeat (ST-38-R1-121093 page 24) */
# define JO_AUDIO_CD_ENDLESS_REPEAT         (0x0f)
/** @brief CD audio: no repeat */
# define JO_AUDIO_CD_NO_REPEAT              (0x00)
/** @brief The 12 registers of a slot (0x00 to 0x16) */
# define JO_AUDIO_SLOT_REGISTERS            (12)

typedef struct
{
    const void                      *data;
    unsigned int                    size;
    unsigned int                    offset; // In sound RAM
}                                   jo_audio_cache_entry;

typedef struct
{
    unsigned int                    end_vblank; // Playback end (VBLANK count)
    unsigned int                    offset;     // Its sound in the sound RAM (an upload doesn't overwrite it while it plays)
    unsigned int                    size;
    bool                            active;
    bool                            stereo;
    bool                            tone;       // A tone (jo_audio_play_tone()): its second slot is the FM modulator
    bool                            loop;
    unsigned int                    rate;       // Sample rate played (see jo_audio_set_channel_sample_rate())
    const jo_sound                  *sound;     // The sound played (see jo_audio_stop_sound())
}                                   jo_audio_channel;

static jo_audio_cache_entry         __jo_audio_cache[JO_AUDIO_CACHE_ENTRIES];
static unsigned int                 __jo_audio_cache_next;
static unsigned int                 __jo_audio_alloc_next = JO_AUDIO_PCM_AREA_START;
/** @brief The resident sounds (jo_audio_make_resident()) fill the sound RAM from its end down to there: the sounds
 *  copied when they play stay before */
static unsigned int                 __jo_audio_resident_start = JO_AUDIO_PCM_AREA_END;
/** @brief The samples of the music streamed from the CD (0: not reserved yet, see jo_audio_play_music()) */
static unsigned int                 __jo_audio_music_sound_ram = 0;
#ifdef JO_COMPILE_WITH_VIDEO_SUPPORT
/** @brief The samples of a movie (0: none, see __jo_audio_reserve_movie()) and the start of the resident sounds before */
static unsigned int                 __jo_audio_movie_sound_ram = 0;
static unsigned int                 __jo_audio_movie_resident_start;
#endif
static jo_audio_channel             __jo_audio_channels[JO_SOUND_MAX_CHANNEL];
#ifdef JO_COMPILE_WITH_AUDIO_TRACKER_SUPPORT
/** @brief The channels from this one to the last are taken by the song (JO_SOUND_MAX_CHANNEL: no song) */
static unsigned int                 __jo_audio_song_first_channel = JO_SOUND_MAX_CHANNEL;
#endif

#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
/** @brief The tunes (see jo_audio_play_tune()): one per channel, __jo_audio_tunes_playing of them on */
typedef struct
{
    const jo_audio_note             *notes;
    unsigned int                    start_vblank;
    unsigned char                   count;
    unsigned char                   next;
    bool                            on;
}                                   jo_audio_tune;

static jo_audio_tune                __jo_audio_tunes[JO_SOUND_MAX_CHANNEL];
static unsigned int                 __jo_audio_tunes_playing = 0;
extern void                         (*__jo_core_tunes_update)(void);

static  __jo_force_inline void      jo_audio_tune_off(const unsigned int channel)
{
    if (!__jo_audio_tunes[channel].on)
        return;
    __jo_audio_tunes[channel].on = false;
    if (--__jo_audio_tunes_playing == 0)
        __jo_core_tunes_update = JO_NULL;
}
#endif
/** @brief The direct level and pan of the slots 0 and 1 (their mixer register also sends the outputs of the DSP: the
 *  reverberation, see __jo_audio_effect_mix) */
static unsigned short               __jo_audio_direct_mix[2];
/** @brief The effect level and pan of the slots 0 and 1: the left and right outputs of the DSP (EFREG 0 and 1) */
static unsigned short               __jo_audio_effect_mix[2];
/** @brief Slots programmed together without the driver (the 2 slots of a stereo sound or of a tone) */
# define JO_AUDIO_PENDING_SLOTS             (2)
/** @brief The slots programmed and not started yet, without the driver (see jo_audio_start_slots()) */
static unsigned short               __jo_audio_pending_regs[JO_AUDIO_PENDING_SLOTS][JO_AUDIO_SLOT_REGISTERS];
static unsigned char                __jo_audio_pending_slot[JO_AUDIO_PENDING_SLOTS];
static unsigned int                 __jo_audio_pending_count;

#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT

/** @brief The driver of the 68000 runs (otherwise the SH-2 programs the slots, as without the driver) */
static bool                         __jo_audio_driver_running;
/** @brief The next command written in the queue, not yet given to the 68000 (see jo_audio_driver_flush()) */
static unsigned int                 __jo_audio_driver_head;
/** @brief Reads of the tail before the queue is said to be stuck (the driver doesn't run any more: the SH-2 programs
 *  the slots) */
# define JO_AUDIO_DRIVER_TIMEOUT            (200000)

/** @brief The highest frequency of a tone (Hz) */
# define JO_AUDIO_TONE_MAX_FREQUENCY        (8000)

static void                         jo_audio_tone_init(void);

/** @brief A word of the sound RAM */
# define JO_AUDIO_RAM16(OFFSET)             (*(volatile unsigned short *)(JO_SOUND_RAM + (OFFSET)))

/** @brief Write a command in the queue of the driver (given to the 68000 by jo_audio_driver_flush(): the commands of a
 *  batch start together)
 *  @param words Words of the command (word 0: command << 8 | slot)
 *  @param count Word count (16 at most)
 */
static void                         jo_audio_driver_post(const unsigned short * const words, const int count)
{
    volatile unsigned short         *cmd;
    unsigned int                    next;
    int                             k;

    next = (__jo_audio_driver_head + 1) & (JO_DRIVER_QUEUE_LENGTH - 1);
    // (the queue full: the 68000 runs the commands given before; a batch longer than the queue is given in parts)
    if (next == JO_AUDIO_RAM16(JO_DRIVER_TAIL))
    {
        JO_AUDIO_RAM16(JO_DRIVER_HEAD) = (unsigned short)__jo_audio_driver_head;
        JO_SOUND_DRIVER();
        for (JO_ZERO(k); next == JO_AUDIO_RAM16(JO_DRIVER_TAIL); ++k)
            if (k > JO_AUDIO_DRIVER_TIMEOUT)
            {
                __jo_audio_driver_running = false;
                return;
            }
    }
    cmd = (volatile unsigned short *)(JO_SOUND_RAM + JO_DRIVER_QUEUE + __jo_audio_driver_head * JO_DRIVER_COMMAND_SIZE);
    for (JO_ZERO(k); k < count; ++k)
        cmd[k] = words[k];
    __jo_audio_driver_head = next;
}

/** @brief The commands written by jo_audio_driver_post() given to the 68000 */
static  __jo_force_inline void      jo_audio_driver_flush(void)
{
    if (__jo_audio_driver_running)
    {
        JO_AUDIO_RAM16(JO_DRIVER_HEAD) = (unsigned short)__jo_audio_driver_head;
        JO_SOUND_DRIVER();
    }
}

/*
** The jobs of the driver: IMA ADPCM decoded by the 68000 (see JO_DRIVER_JOBS)
*/

/** @brief The next job written (the head of the queue) */
static unsigned int                 __jo_audio_job_head;
/** @brief The compressed bytes of each job in the queue (their place in the sound RAM, their size): the bytes of the
 *  jobs not done are not overwritten */
static unsigned int                 __jo_audio_job_bytes_at[JO_DRIVER_JOB_LENGTH];
static unsigned int                 __jo_audio_job_bytes_size[JO_DRIVER_JOB_LENGTH];
/** @brief The VBLANKs without the end of a job, some of them waiting, before the driver is said to be stuck */
# define JO_AUDIO_JOB_STUCK_VBLANKS         (120)
/** @brief The last end of a job seen: the tail of the queue and its VBLANK (see jo_audio_driver_stuck()) */
static unsigned int                 __jo_audio_job_seen_tail;
static unsigned int                 __jo_audio_job_seen_vblank;

/** @brief An area of the sound RAM for the compressed bytes of the jobs of a stream */
typedef struct
{
    unsigned int                    start;
    unsigned int                    size;
    unsigned int                    head;
}                                   jo_audio_job_area;

/** @brief Jobs not done by the 68000 */
static  __jo_force_inline unsigned int jo_audio_jobs_pending(void)
{
    return ((__jo_audio_job_head - JO_AUDIO_RAM16(JO_DRIVER_JOB_TAIL)) & 0xFFFF);
}

/** @brief Wait for the end of the jobs given to the 68000 (the samples are in the sound RAM)
 *  @return false if the driver doesn't run any more (the SH-2 programs the slots then)
 */
static bool                         jo_audio_jobs_wait(void)
{
    unsigned int                    k;

    for (JO_ZERO(k); jo_audio_jobs_pending() != 0; ++k)
    {
        if (k > JO_AUDIO_DRIVER_TIMEOUT * 8)
        {
            __jo_audio_driver_running = false;
            return (false);
        }
        jo_cpu_pause();
    }
    return (true);
}

/** @brief A job is pending with its bytes at [at, at + size) of the sound RAM */
static bool                         jo_audio_job_bytes_used(const unsigned int at, const unsigned int size)
{
    unsigned int                    tail;
    unsigned int                    i;
    unsigned int                    j;

    tail = JO_AUDIO_RAM16(JO_DRIVER_JOB_TAIL);
    for (i = tail; ((__jo_audio_job_head - i) & 0xFFFF) != 0; i = (i + 1) & 0xFFFF)
    {
        j = i & (JO_DRIVER_JOB_LENGTH - 1);
        if (__jo_audio_job_bytes_at[j] < at + size && at < __jo_audio_job_bytes_at[j] + __jo_audio_job_bytes_size[j])
            return (true);
    }
    return (false);
}

/** @brief The size of the bytes of a job in the sound RAM */
# define JO_AUDIO_JOB_ALIGN(BYTES)          (((BYTES) + 3) & ~3U)

/** @brief The place of the bytes of the next job in the area of a stream
 *  @param size Their size (JO_AUDIO_JOB_ALIGN())
 */
static  __jo_force_inline unsigned int jo_audio_job_place(const jo_audio_job_area * const area, const unsigned int size)
{
    return (area->head + size <= area->size ? area->head : 0);
}

/** @brief Whether a job can be given to the 68000 now, without waiting for it: a place in the queue, and its bytes not over
 *  the bytes of a pending job
 */
static bool                         jo_audio_job_has_room(const jo_audio_job_area * const area, const unsigned int bytes)
{
    const unsigned int              size = JO_AUDIO_JOB_ALIGN(bytes);

    return (jo_audio_jobs_pending() < JO_DRIVER_JOB_LENGTH &&
            !jo_audio_job_bytes_used(area->start + jo_audio_job_place(area, size), size));
}

/** @brief Whether the 68000 does not run any more: jobs wait and none ended for JO_AUDIO_JOB_STUCK_VBLANKS (the SH-2
 *  programs the slots and decodes the music then)
 *  @remarks Called at each frame or VBLANK that finds the 68000 late
 */
static bool                         jo_audio_driver_stuck(void)
{
    const unsigned int              tail = JO_AUDIO_RAM16(JO_DRIVER_JOB_TAIL);

    if (tail != __jo_audio_job_seen_tail)
    {
        __jo_audio_job_seen_tail = tail;
        __jo_audio_job_seen_vblank = __jo_core_vblank_count;
    }
    else if (__jo_core_vblank_count - __jo_audio_job_seen_vblank > JO_AUDIO_JOB_STUCK_VBLANKS)
        __jo_audio_driver_running = false;
    return (!__jo_audio_driver_running);
}

/** @brief Whether the 68000 decodes IMA ADPCM at this rate (JO_AUDIO_DRIVER_IMA_MAX_RATE), else the SH-2
 *  @param rate Samples per second of a channel
 *  @param channels Channels
 */
static bool                         jo_audio_ima_on_68k(const unsigned int rate, const unsigned int channels)
{
    return (__jo_audio_driver_running && rate * channels <= JO_AUDIO_DRIVER_IMA_MAX_RATE);
}

/** @brief Give IMA ADPCM bytes to the 68000: they are copied in the sound RAM, then decoded into a ring of samples
 *  @param area The area of the stream for the compressed bytes
 *  @param flags JO_DRIVER_JOB_xxx
 *  @param samples Samples per channel
 *  @param data The compressed bytes
 *  @param bytes Their size
 *  @param ring The ring of the first channel (sound RAM offset)
 *  @param ring_samples Ring samples (a power of 2)
 *  @param place The place of the first sample in the ring
 *  @return false if the driver doesn't run (nothing done: the SH-2 decodes them)
 */
static bool                         jo_audio_job_post(jo_audio_job_area * const area, const unsigned int flags,
                                                      const unsigned int samples, const unsigned char * const data,
                                                      const unsigned int bytes, const unsigned int ring,
                                                      const unsigned int ring_samples, const unsigned int place)
{
    volatile unsigned short         *job;
    volatile unsigned int           *dst32;
    volatile unsigned short         *dst16;
    unsigned int                    size;
    unsigned int                    full;
    unsigned int                    tail;
    unsigned int                    at;
    unsigned int                    i;
    unsigned int                    k;

    if (!__jo_audio_driver_running || bytes > area->size)
        return (false);
    size = JO_AUDIO_JOB_ALIGN(bytes);
    at = jo_audio_job_place(area, size);
    // (never in an interrupt: see jo_audio_job_has_room())
    for (JO_ZERO(k); !jo_audio_job_has_room(area, bytes); ++k)
    {
        if (k > JO_AUDIO_DRIVER_TIMEOUT * 8)
        {
            __jo_audio_driver_running = false;
            return (false);
        }
        jo_cpu_pause();
    }
#ifdef JO_PC
    jo_memcpy((void *)(JO_SOUND_RAM + area->start + at), data, bytes);
    JO_UNUSED_ARG(full); JO_UNUSED_ARG(tail); JO_UNUSED_ARG(dst32); JO_UNUSED_ARG(dst16);
#else
    // The bytes (by 32 bits when the data is aligned: the writes on the B bus are slow), the last word completed with zeros
    full = bytes & ~(sizeof(unsigned int) - 1);
    if (JO_MOD_POW2((unsigned int)data, sizeof(unsigned int)) == 0)
    {
        dst32 = (volatile unsigned int *)(JO_SOUND_RAM + area->start + at);
        for (JO_ZERO(i); i < full; i += sizeof(unsigned int))
            *dst32++ = *(const unsigned int *)(data + i);
    }
    else
    {
        dst16 = (volatile unsigned short *)(JO_SOUND_RAM + area->start + at);
        for (JO_ZERO(i); i < full; i += sizeof(unsigned short))
            *dst16++ = (unsigned short)((data[i] << 8) | data[i + 1]);
    }
    if (full < bytes)
    {
        JO_ZERO(tail);
        for (i = full; i < bytes; ++i)
            tail |= (unsigned int)data[i] << JO_MULT_BY_8(sizeof(unsigned int) - 1 - (i - full));
        *(volatile unsigned int *)(JO_SOUND_RAM + area->start + at + full) = tail;
    }
#endif
    area->head = at + size;
    i = __jo_audio_job_head & (JO_DRIVER_JOB_LENGTH - 1);
    __jo_audio_job_bytes_at[i] = area->start + at;
    __jo_audio_job_bytes_size[i] = size;
    // (the queue was empty: the 68000 is late from now at the earliest)
    if (jo_audio_jobs_pending() == 0)
        __jo_audio_job_seen_vblank = __jo_core_vblank_count;
    job = (volatile unsigned short *)(JO_SOUND_RAM + JO_DRIVER_JOBS + i * JO_DRIVER_JOB_SIZE);
    job[0] = (unsigned short)flags;
    job[1] = (unsigned short)samples;
    job[2] = (unsigned short)((area->start + at) >> 16);
    job[3] = (unsigned short)(area->start + at);
    job[4] = (unsigned short)(ring >> 16);
    job[5] = (unsigned short)ring;
    job[6] = (unsigned short)(ring_samples - 1);
    job[7] = (unsigned short)(place & (ring_samples - 1));
    __jo_audio_job_head = (__jo_audio_job_head + 1) & 0xFFFF;
    JO_AUDIO_RAM16(JO_DRIVER_JOB_HEAD) = (unsigned short)__jo_audio_job_head;
    JO_SOUND_DRIVER();
    return (true);
}

/** @brief Load the driver in the sound RAM and start the 68000
 *  @return true if the driver runs
 */
static bool                         jo_audio_driver_start(void)
{
    register unsigned int           i;

    __jo_smpc_command(DisableSoundCPU);
    for (JO_ZERO(i); i < JO_DRIVER_AREA_END; i += 4)
        *(volatile unsigned int *)(JO_SOUND_RAM + i) = 0;
    for (JO_ZERO(i); i < sizeof(jo_audio_driver_68k); i += 2)
        JO_AUDIO_RAM16(i) = (unsigned short)((jo_audio_driver_68k[i] << 8) | jo_audio_driver_68k[i + 1]);
    JO_ZERO(__jo_audio_driver_head);
    JO_ZERO(__jo_audio_job_head);
    __jo_smpc_command(EnableSoundCPU);
    __jo_pc_sound_driver_start();
    // (the driver writes its state when it runs: a few microseconds)
    for (JO_ZERO(i); i < JO_AUDIO_DRIVER_TIMEOUT; ++i)
        if (JO_AUDIO_RAM16(JO_DRIVER_STATE) == JO_DRIVER_MAGIC)
            return (true);
    return (false);
}

#endif

/** @brief Write a register of a slot (the 68000 writes it when its driver runs)
 *  @param slot Slot (0 to 31)
 *  @param reg Register offset (JO_SCSP_SLOT_xxx, not JO_SCSP_SLOT_CONTROL)
 *  @param value Value
 */
static void                         jo_audio_slot_write(const unsigned int slot, const unsigned int reg, const unsigned short value)
{
#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
    unsigned short                  cmd[3];

    if (__jo_audio_driver_running)
    {
        cmd[0] = (unsigned short)((JO_DRIVER_WRITE << 8) | slot);
        cmd[1] = (unsigned short)reg;
        cmd[2] = value;
        jo_audio_driver_post(cmd, 3);
        jo_audio_driver_flush();
        return;
    }
#endif
    JO_SCSP_SLOT(slot, reg) = value;
}

#ifdef JO_COMPILE_WITH_FS_SUPPORT

/** @brief State of the CD audio (for jo_audio_pause_cd() and jo_audio_resume_cd()) */
static struct
{
    bool                            paused;
    bool                            restart;        // Resumed in a repeat: the tracks again from their start at the end
    bool                            played;         // The rest of the tracks seen playing since the resume
    unsigned char                   wait;           // Frames before the next look at the drive
    unsigned char                   checks;         // Plays sent again at most before the drive is seen playing
    unsigned int                    fad;
    int                             from_track;
    int                             to_track;
    unsigned char                   play_mode;
}                                   __jo_audio_cd;

/** @brief Drive status: the drive is in standby (stopped) */
# define JO_AUDIO_CD_DRIVE_STANDBY          (0x02)
/** @brief The frames between 2 looks at the drive, and before the first look after a play (the seek of the drive) */
# define JO_AUDIO_CD_LOOK_FRAMES            (15)
# define JO_AUDIO_CD_FIRST_LOOK_FRAMES      (60)
/** @brief The plays sent again when the drive is still paused after a play (the command lost, or the play stopped by
 *  a read of a file done just after it) */
# define JO_AUDIO_CD_START_CHECKS           (8)

/** @brief The files read in the background (fs.c): they have the drive, it is looked at after them */
extern unsigned int                 __jo_fs_background_job_count;

/** @brief Called at each frame by jo_core_run() (see jo_audio_play_music()) */
extern void                         (*__jo_core_music_update)(void);

/** @brief The end of the rest of the tracks after a resume: they are played again from their start, in a repeat (the
 *  CD block repeats the range it plays: resumed with a repeat, it repeated from the pause position, the range shorter
 *  at each pause, at last the 8 seconds of the end); the drive looked at every 15 frames */
static void                         jo_audio_cd_update(void)
{
    int                             status;

    if ((!__jo_audio_cd.restart && __jo_audio_cd.checks == 0) || __jo_audio_cd.paused)
        return;
    if (__jo_audio_cd.wait > 0)
    {
        --__jo_audio_cd.wait;
        return;
    }
    __jo_audio_cd.wait = JO_AUDIO_CD_LOOK_FRAMES;
    if (__jo_fs_background_job_count != 0)
        return;
    status = __jo_cd_get_status(JO_NULL);
    // (a play not seen yet: sent again while the drive stays paused; given up after JO_AUDIO_CD_START_CHECKS)
    if (__jo_audio_cd.checks > 0)
    {
        if (status == JO_CD_DRIVE_PLAY)
            JO_ZERO(__jo_audio_cd.checks);
        else if (status == JO_CD_DRIVE_PAUSE || status == JO_AUDIO_CD_DRIVE_STANDBY)
        {
            --__jo_audio_cd.checks;
            __jo_audio_cd.wait = JO_AUDIO_CD_FIRST_LOOK_FRAMES;
            __jo_cd_play_tracks(__jo_audio_cd.from_track, __jo_audio_cd.to_track, __jo_audio_cd.play_mode);
        }
        if (__jo_audio_cd.checks == 0 && !__jo_audio_cd.restart)
            __jo_core_music_update = JO_NULL;
        return;
    }
    if (status == JO_CD_DRIVE_PLAY)
        __jo_audio_cd.played = true;
    else if (__jo_audio_cd.played && (status == JO_CD_DRIVE_PAUSE || status == JO_AUDIO_CD_DRIVE_STANDBY))
    {
        __jo_audio_cd.restart = false;
        __jo_core_music_update = JO_NULL;
        __jo_cd_play_tracks(__jo_audio_cd.from_track, __jo_audio_cd.to_track, __jo_audio_cd.play_mode);
    }
}

/** @brief No restart and no check of a play pending (a new play, a stop) */
static void                         jo_audio_cd_no_restart(void)
{
    if ((__jo_audio_cd.restart || __jo_audio_cd.checks > 0) && __jo_core_music_update == jo_audio_cd_update)
        __jo_core_music_update = JO_NULL;
    __jo_audio_cd.restart = false;
    JO_ZERO(__jo_audio_cd.checks);
}

void			    jo_audio_play_cd_track(const int from_track, const int to_track, const bool repeat_infinitely)
{
    jo_audio_cd_no_restart();
    __jo_audio_cd.paused = false;
    __jo_audio_cd.from_track = from_track;
    __jo_audio_cd.to_track = to_track;
    __jo_audio_cd.play_mode = repeat_infinitely ? JO_AUDIO_CD_ENDLESS_REPEAT : JO_AUDIO_CD_NO_REPEAT;
    __jo_cd_play_tracks(from_track, to_track, __jo_audio_cd.play_mode);
    // (the drive looked at until it plays (the hook of jo_core_run() free: not with a music streamed from the CD))
    if (__jo_core_music_update != JO_NULL)
        return;
    __jo_audio_cd.checks = JO_AUDIO_CD_START_CHECKS;
    __jo_audio_cd.wait = JO_AUDIO_CD_FIRST_LOOK_FRAMES;
    __jo_core_music_update = jo_audio_cd_update;
}

void		        jo_audio_stop_cd(void)
{
    jo_audio_cd_no_restart();
    __jo_audio_cd.paused = false;
    __jo_cd_pause();
}

void		        jo_audio_pause_cd(void)
{
    if (__jo_audio_cd.paused || __jo_cd_get_status(&__jo_audio_cd.fad) != JO_CD_DRIVE_PLAY)
        return ;
    __jo_cd_pause();
    __jo_audio_cd.paused = true;
}

void		        jo_audio_resume_cd(void)
{
    if (!__jo_audio_cd.paused)
        return ;
    jo_audio_cd_no_restart();
    __jo_audio_cd.paused = false;
    // (the rest of the tracks once, then the tracks from their start in a repeat, see jo_audio_cd_update(); the hook of
    // jo_core_run() taken by a music streamed from the CD: the repeat from the pause position, as before)
    if (__jo_audio_cd.play_mode == JO_AUDIO_CD_ENDLESS_REPEAT &&
        (__jo_core_music_update == JO_NULL || __jo_core_music_update == jo_audio_cd_update))
    {
        __jo_cd_play_from_fad(__jo_audio_cd.fad, __jo_audio_cd.from_track, __jo_audio_cd.to_track, JO_AUDIO_CD_NO_REPEAT);
        __jo_audio_cd.restart = true;
        __jo_audio_cd.played = false;
        __jo_audio_cd.wait = JO_AUDIO_CD_LOOK_FRAMES;
        __jo_core_music_update = jo_audio_cd_update;
        return;
    }
    __jo_cd_play_from_fad(__jo_audio_cd.fad, __jo_audio_cd.from_track, __jo_audio_cd.to_track, __jo_audio_cd.play_mode);
}

bool		        jo_audio_is_cd_paused(void)
{
    return (__jo_audio_cd.paused);
}

bool		        jo_audio_is_cd_playing(void)
{
    return (!__jo_audio_cd.paused && __jo_cd_get_status(JO_NULL) == JO_CD_DRIVE_PLAY);
}

#endif

void		        jo_audio_set_cd_volume(const unsigned char level)
{
    unsigned short                  effect_level;

    // The level of the EXTS inputs of the slots that take the CD audio (EFSDL: 0 off, 7 full, -6 dB per step)
    effect_level = JO_SCSP_EFFECT_LEVEL(level > JO_AUDIO_CD_VOLUME_MAX ? JO_AUDIO_CD_VOLUME_MAX : level);
    jo_audio_slot_write(JO_SCSP_CDDA_LEFT_SLOT, JO_SCSP_SLOT_MIXER, effect_level | JO_SCSP_EFFECT_PAN(JO_SCSP_PAN_LEFT));
    jo_audio_slot_write(JO_SCSP_CDDA_RIGHT_SLOT, JO_SCSP_SLOT_MIXER, effect_level | JO_SCSP_EFFECT_PAN(JO_SCSP_PAN_RIGHT));
}

/** @brief The register 0x400 of the SCSP: the sound RAM of 4 Mbits and the master volume
 *  @param volume Master volume (0 to 15)
 *  @remarks Written by bytes: Yabause 0.9.15 takes the memory size of a write of the high byte only (with a write of the
 *  whole register, the sounds above 256 KB stayed silent); not read back (it reads 0 there)
 */
static void                         jo_audio_set_memory_and_volume(const unsigned int volume)
{
    *(volatile unsigned char *)&JO_SCSP_COMMON(JO_SCSP_COMMON_MASTER_VOLUME) = (unsigned char)(JO_SCSP_MEMORY_4MBITS >> 8);
    *((volatile unsigned char *)&JO_SCSP_COMMON(JO_SCSP_COMMON_MASTER_VOLUME) + 1) = (unsigned char)(volume & JO_SCSP_MASTER_VOLUME_MASK);
}

void		        jo_audio_set_volume(const unsigned char vol)
{
    // 0-127 volume to 0-15 master volume
    jo_audio_set_memory_and_volume(vol >> 3);
}

#ifdef JO_COMPILE_WITH_AUDIO_DSP_SUPPORT

/** @brief Write a coefficient of the DSP
 *  @param index Coefficient (JO_SCSP_DSP_REVERB_COEF_xxx)
 *  @param value 13 bits signed (4096 = 1)
 */
static  __jo_force_inline void      jo_audio_dsp_coef(const unsigned int index, const int value)
{
    *(volatile unsigned short *)(JO_SCSP_DSP_AREA + JO_SCSP_DSP_COEF + index * 2) = (unsigned short)((value & 0x1FFF) << 3);
}

/** @brief Load the reverberation in the DSP (silent: its levels at 0, see jo_audio_set_reverb()) */
static void                         jo_audio_dsp_init(void)
{
    register unsigned int           i;

    // The ring buffer filled with 0 in the float format of the DSP (0x0000 is +0.5)
    for (JO_ZERO(i); i < JO_SCSP_DSP_REVERB_RING_WORDS * 2; i += 2)
        *(volatile unsigned short *)(JO_SOUND_RAM + JO_AUDIO_DSP_RING + i) = JO_SCSP_DSP_FLOAT_ZERO;
    JO_SCSP_COMMON(JO_SCSP_COMMON_RING_BUFFER) = JO_SCSP_RING_BUFFER(JO_SCSP_DSP_REVERB_RING_WORDS, JO_AUDIO_DSP_RING);
    for (JO_ZERO(i); i < sizeof(jo_scsp_dsp_reverb_addresses) / sizeof(jo_scsp_dsp_reverb_addresses[0]); ++i)
        *(volatile unsigned short *)(JO_SCSP_DSP_AREA + JO_SCSP_DSP_ADDRESS + i * 2) = jo_scsp_dsp_reverb_addresses[i];
    for (JO_ZERO(i); i < JO_SCSP_DSP_REVERB_COEF_COUNT; ++i)
        jo_audio_dsp_coef(i, jo_scsp_dsp_reverb_coefs[i]);
    for (JO_ZERO(i); i < JO_SCSP_DSP_REVERB_STEPS * 4; ++i)
        *(volatile unsigned short *)(JO_SCSP_DSP_AREA + JO_SCSP_DSP_PROGRAM + i * 2) = jo_scsp_dsp_reverb_program[i];
}

#endif

void		                    jo_audio_init(void)
{
    register unsigned int       i;
#ifndef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
    // 68000 program: reset vectors then an infinite loop
    static const unsigned char  idle_program[] =
    {
        0x00, 0x00, 0x10, 0x00,     // Initial stack pointer (0x1000)
        0x00, 0x00, 0x00, 0x08,     // Initial program counter (0x0008)
        0x60, 0xFE                  // 0x0008: bra.s * (branch to itself)
    };

    // Load the idle loop (the sound CPU must be stopped only while loading)
    __jo_smpc_command(DisableSoundCPU);
    for (JO_ZERO(i); i < JO_AUDIO_PCM_AREA_START; i += 4)
        *(volatile unsigned int *)(JO_SOUND_RAM + i) = 0;
    jo_memcpy((void *)JO_SOUND_RAM, idle_program, sizeof(idle_program));
    __jo_smpc_command(EnableSoundCPU);
#else
    // (the driver is loaded at the end: the SH-2 programs the SCSP alone until then)
    __jo_audio_driver_running = false;
#endif
    // 4 Mbits sound RAM (the bit was missing: the SCSP of Yabause and Kronos addressed 256 KB, the sounds above were
    // silent), 16 bits DAC, master volume max
    jo_audio_set_memory_and_volume(JO_SCSP_MASTER_VOLUME_MAX);
    // The DSP of the SCSP stopped: the BIOS leaves the program of the echo of its startup sound running, its ring buffer
    // (16 to 128 KB of the sound RAM) written all the time: it wrote over the sounds there (noise, glitches). Its program
    // cleared (no step writes the ring buffer), its coefficients and addresses cleared, the ring buffer at 0, 16 KB
    for (JO_ZERO(i); i < JO_SCSP_DSP_AREA_SIZE; i += 2)
        *(volatile unsigned short *)(JO_SCSP_DSP_AREA + i) = 0;
    JO_SCSP_COMMON(JO_SCSP_COMMON_RING_BUFFER) = 0;
    // Key off all slots
    for (JO_ZERO(i); i < JO_SCSP_SLOT_COUNT; ++i)
    {
        JO_SCSP_SLOT(i, JO_SCSP_SLOT_CONTROL) = 0;
        JO_SCSP_SLOT(i, JO_SCSP_SLOT_ENVELOPE_RELEASE) = JO_SCSP_RELEASE_RATE_MAX;
        JO_SCSP_SLOT(i, JO_SCSP_SLOT_MIXER) = 0;
        JO_SCSP_SLOT(i, JO_SCSP_SLOT_DSP_INPUT) = 0;
    }
    JO_SCSP_SLOT(0, JO_SCSP_SLOT_CONTROL) = JO_SCSP_KEY_ON_EXECUTE;
    JO_SOUND_KEYS();
    for (JO_ZERO(i); i < JO_AUDIO_CACHE_ENTRIES; ++i)
        __jo_audio_cache[i].data = JO_NULL;
    for (JO_ZERO(i); i < JO_SOUND_MAX_CHANNEL; ++i)
        __jo_audio_channels[i].active = false;
#ifdef JO_COMPILE_WITH_AUDIO_TRACKER_SUPPORT
    __jo_audio_song_first_channel = JO_SOUND_MAX_CHANNEL;
#endif
    JO_ZERO(__jo_audio_cache_next);
    JO_ZERO(__jo_audio_pending_count);
    __jo_audio_alloc_next = JO_AUDIO_PCM_AREA_START;
    __jo_audio_resident_start = JO_AUDIO_PCM_AREA_END;
    JO_ZERO(__jo_audio_music_sound_ram);
    JO_ZERO(__jo_audio_direct_mix[0]);
    JO_ZERO(__jo_audio_direct_mix[1]);
    JO_ZERO(__jo_audio_effect_mix[0]);
    JO_ZERO(__jo_audio_effect_mix[1]);
    // CD audio enters the mixer through the EXTS inputs of the slots 16 (left) and 17 (right)
    JO_SCSP_SLOT(JO_SCSP_CDDA_LEFT_SLOT, JO_SCSP_SLOT_MIXER) = JO_SCSP_EFFECT_LEVEL(JO_AUDIO_CDDA_LEVEL) | JO_SCSP_EFFECT_PAN(JO_SCSP_PAN_LEFT);
    JO_SCSP_SLOT(JO_SCSP_CDDA_RIGHT_SLOT, JO_SCSP_SLOT_MIXER) = JO_SCSP_EFFECT_LEVEL(JO_AUDIO_CDDA_LEVEL) | JO_SCSP_EFFECT_PAN(JO_SCSP_PAN_RIGHT);
#ifdef JO_COMPILE_WITH_AUDIO_DSP_SUPPORT
    jo_audio_dsp_init();
#endif
#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
    __jo_audio_driver_running = jo_audio_driver_start();
    jo_audio_tone_init();
#endif
}

/** @brief Copy a sound in sound RAM (if it is not already there)
 *  @param data Sound data
 *  @param size Sound size in bytes
 *  @return Offset of the sound in sound RAM
 *  @remarks The last 16 sounds are kept in a cache. The oldest sounds are overwritten when the sound RAM is full
 */
/** @brief Forget a sound in the sound RAM cache
 *  @param data Sound data
 *  @remarks Must be called when the sound data is freed because the memory block can be reused by another sound
 */
static void                         jo_audio_forget_pcm(const void *data)
{
    register unsigned int           i;

    for (JO_ZERO(i); i < JO_AUDIO_CACHE_ENTRIES; ++i)
        if (__jo_audio_cache[i].data == data)
            __jo_audio_cache[i].data = JO_NULL;
}

static bool                         jo_audio_channel_status(const unsigned int channel);

/** @brief The place of a new sound in the sound RAM: after the last one, not over a sound that plays (it would play
 *  the new samples: a shrill noise)
 *  @return Offset (the next place if all the places overlap a sound that plays)
 */
static unsigned int                 jo_audio_place_pcm(const unsigned int size)
{
    unsigned int                    offset;
    unsigned int                    c;
    int                             tries;
    bool                            moved;

    offset = __jo_audio_alloc_next;
    for (tries = 0; tries < 2 * JO_SOUND_MAX_CHANNEL + 2; ++tries)
    {
        if (offset + size > __jo_audio_resident_start)
            offset = JO_AUDIO_PCM_AREA_START;
        moved = false;
        for (JO_ZERO(c); c < JO_SOUND_MAX_CHANNEL; ++c)
            if (jo_audio_channel_status(c) && __jo_audio_channels[c].offset < offset + size &&
                __jo_audio_channels[c].offset + __jo_audio_channels[c].size > offset)
            {
                offset = __jo_audio_channels[c].offset + __jo_audio_channels[c].size;
                moved = true;
                break;
            }
        if (!moved && offset + size <= JO_AUDIO_PCM_AREA_END)
            return (offset);
    }
    // (before the resident sounds and the music, like the places tried above: the copy overwrote them)
    return (__jo_audio_alloc_next + size > __jo_audio_resident_start ? JO_AUDIO_PCM_AREA_START : __jo_audio_alloc_next);
}

static unsigned int                 jo_audio_upload_pcm(const void *data, unsigned int size)
{
    register unsigned int           i;
    unsigned int                    offset;
    unsigned int                    end;

    // The cache stores the aligned size
    size = JO_AUDIO_ALIGN(size);
    if (size > __jo_audio_resident_start - JO_AUDIO_PCM_AREA_START)
        size = __jo_audio_resident_start - JO_AUDIO_PCM_AREA_START;
    for (JO_ZERO(i); i < JO_AUDIO_CACHE_ENTRIES; ++i)
        if (__jo_audio_cache[i].data == data && __jo_audio_cache[i].size == size)
            return (__jo_audio_cache[i].offset);
    offset = jo_audio_place_pcm(size);
    end = offset + size;
    __jo_audio_alloc_next = end;
    // Forget the cached sounds we overwrite
    for (JO_ZERO(i); i < JO_AUDIO_CACHE_ENTRIES; ++i)
        if (__jo_audio_cache[i].data != JO_NULL && __jo_audio_cache[i].offset < end && __jo_audio_cache[i].offset + __jo_audio_cache[i].size > offset)
            __jo_audio_cache[i].data = JO_NULL;
    jo_dma_copy(data, (void *)(JO_SOUND_RAM + offset), size);
    __jo_audio_cache[__jo_audio_cache_next].data = data;
    __jo_audio_cache[__jo_audio_cache_next].size = size;
    __jo_audio_cache[__jo_audio_cache_next].offset = offset;
    __jo_audio_cache_next = (__jo_audio_cache_next + 1) % JO_AUDIO_CACHE_ENTRIES;
    return (offset);
}

/** @brief Most reads of the SCSP between a key off and a key on (about 4 samples in Mednafen: the wait before, when an
 *  emulator doesn't set the bit of each sample, see jo_audio_wait_samples()) */
#define JO_AUDIO_KEY_OFF_WAIT              (96)

/** @brief Wait for the start of 2 samples of the SCSP (between 1 and 2 samples: 23 to 45 microseconds)
 *  @remarks The bit of each sample in MCIPD (not an interrupt: the main CPU doesn't enable it). The 96 reads of the SCSP
 *  done before (about 4 samples, 200 microseconds) at most: an emulator that doesn't set the bit
 */
static void                         jo_audio_wait_samples(void)
{
    unsigned int                    k;
    unsigned int                    n;

    JO_ZERO(k);
    for (JO_ZERO(n); n < 2; ++n)
    {
        JO_SCSP_COMMON(JO_SCSP_COMMON_MAIN_INTERRUPT_RESET) = JO_SCSP_INTERRUPT_SAMPLE;
        while (!(JO_SCSP_COMMON(JO_SCSP_COMMON_MAIN_INTERRUPT_PENDING) & JO_SCSP_INTERRUPT_SAMPLE) && ++k < JO_AUDIO_KEY_OFF_WAIT)
            ;
    }
}

/** @brief Start the slots programmed by jo_audio_program_slot() (without the driver)
 *  @remarks Key off first: a slot that played a sound to its end is still keyed on, and a key on of a keyed on slot is
 *  ignored (the second sound played on the same channel would be silent). The SCSP runs the keys at its next sample: the
 *  key on written at once would replace the key off (the slot stays keyed on, the sound is not started again: shots were
 *  missing). The slots keyed off together, one wait, then keyed on by the same KYONEX: the 2 slots of a stereo sound start
 *  at the same sample (the right one started 10 samples after the left one: recorded in Mednafen)
 */
static void                         jo_audio_start_slots(void)
{
    unsigned int                    i;
    unsigned int                    k;
    unsigned int                    slot;
    unsigned int                    last;

    if (__jo_audio_pending_count == 0)
        return;
    last = __jo_audio_pending_count - 1;
    for (JO_ZERO(i); i <= last; ++i)
    {
        slot = __jo_audio_pending_slot[i];
        JO_SCSP_SLOT(slot, JO_SCSP_SLOT_CONTROL) = (JO_SCSP_SLOT(slot, JO_SCSP_SLOT_CONTROL) & JO_SCSP_KEY_MASK) |
                                                   (i == last ? JO_SCSP_KEY_ON_EXECUTE : 0);
    }
    JO_SOUND_KEYS();
    jo_audio_wait_samples();
    for (JO_ZERO(i); i <= last; ++i)
    {
        slot = __jo_audio_pending_slot[i];
        JO_SCSP_SLOT(slot, JO_SCSP_SLOT_CONTROL) = __jo_audio_pending_regs[i][0] & JO_SCSP_KEY_MASK;
        for (k = 1; k < JO_AUDIO_SLOT_REGISTERS; ++k)
            JO_SCSP_SLOT(slot, k * 2) = __jo_audio_pending_regs[i][k];
        JO_SCSP_SLOT(slot, JO_SCSP_SLOT_CONTROL) = (__jo_audio_pending_regs[i][0] & JO_SCSP_KEY_MASK) | JO_SCSP_KEY_ON |
                                                   (i == last ? JO_SCSP_KEY_ON_EXECUTE : 0);
    }
    JO_SOUND_KEYS();
    JO_ZERO(__jo_audio_pending_count);
}

/** @brief Start the slots programmed (jo_audio_program_slot()) and the commands written for the driver of the 68000 */
static  __jo_force_inline void      jo_audio_flush(void)
{
#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
    if (__jo_audio_driver_running)
    {
        jo_audio_driver_flush();
        return;
    }
#endif
    jo_audio_start_slots();
}

/** @brief Program a slot to key it on
 *  @param slot Slot (0 to 31)
 *  @param regs The 12 registers of the slot (0x00 to 0x16; the key bits of the register 0x00 are ignored)
 *  @remarks Started by jo_audio_flush() (with the driver of the 68000: written in its queue)
 */
static void                         jo_audio_program_slot(const unsigned int slot, const unsigned short * const regs)
{
    int                             k;

#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
    unsigned short                  cmd[1 + JO_AUDIO_SLOT_REGISTERS];

    if (__jo_audio_driver_running)
    {
        cmd[0] = (unsigned short)((JO_DRIVER_KEY_ON << 8) | slot);
        for (JO_ZERO(k); k < JO_AUDIO_SLOT_REGISTERS; ++k)
            cmd[k + 1] = regs[k];
        jo_audio_driver_post(cmd, 1 + JO_AUDIO_SLOT_REGISTERS);
        return;
    }
#endif
    if (__jo_audio_pending_count == JO_AUDIO_PENDING_SLOTS)
        jo_audio_start_slots();
    __jo_audio_pending_slot[__jo_audio_pending_count] = (unsigned char)slot;
    for (JO_ZERO(k); k < JO_AUDIO_SLOT_REGISTERS; ++k)
        __jo_audio_pending_regs[__jo_audio_pending_count][k] = regs[k];
    ++__jo_audio_pending_count;
}

/** @brief The mixer register of a slot: the direct level and pan, and for the slots 0 and 1 the outputs of the DSP
 *  @param slot Slot (0 to 31)
 *  @param direct Direct level and pan (JO_SCSP_DIRECT_LEVEL() | JO_SCSP_DIRECT_PAN())
 */
static unsigned short               jo_audio_mixer(const unsigned int slot, const unsigned short direct)
{
    if (slot >= 2)
        return (direct);
    __jo_audio_direct_mix[slot] = direct;
    return (direct | __jo_audio_effect_mix[slot]);
}

/** @brief Start a sound on a SCSP slot
 *  @param slot Slot (0 to 31)
 *  @param offset Sound offset in sound RAM
 *  @param samples Sample count
 *  @param bits8 true for 8 bits samples
 *  @param pitch Pitch register value (JO_SCSP_PITCH())
 *  @param volume Volume (0 to 127)
 *  @param pan Pan register value (JO_SCSP_PAN_xxx)
 *  @param loop The sound plays again and again
 *  @param reverb Its send to the reverberation of the DSP (0: none, 1 to 7: -36 to 0 dB)
 */
static void                         jo_audio_key_on(const unsigned int slot, const unsigned int offset, const unsigned int samples, const bool bits8,
                                                    const unsigned short pitch, const unsigned int volume, const unsigned int pan,
                                                    const bool loop, const unsigned int reverb)
{
    unsigned short                  regs[JO_AUDIO_SLOT_REGISTERS];

    regs[0] = (unsigned short)((bits8 ? JO_SCSP_PCM_8BITS : 0) | (loop ? JO_SCSP_LOOP_NORMAL : 0) | JO_SCSP_START_ADDRESS_HIGH(offset));
    regs[1] = (unsigned short)JO_SCSP_START_ADDRESS_LOW(offset);
    regs[2] = 0;
    // (the SCSP plays the samples before the loop end: a loop ends after its last sample (a looped sound skipped its last
    // sample at each turn: a click; the music a sample at each turn of its ring: a click every 0.37 s); a sound played once
    // stops before its last sample: the interpolation of the SCSP doesn't read the data after it)
    regs[3] = (unsigned short)(loop ? samples : samples - 1);
    // No attack, no decay
    regs[4] = JO_SCSP_ATTACK_RATE_MAX;
    regs[5] = JO_SCSP_RELEASE_RATE_MAX;
    regs[6] = (unsigned short)JO_SCSP_TOTAL_LEVEL(volume);
    regs[7] = 0;
    regs[8] = pitch;
    regs[9] = 0;
    regs[10] = (unsigned short)JO_SCSP_DSP_SEND(0, reverb);
    regs[11] = jo_audio_mixer(slot, (unsigned short)(JO_SCSP_DIRECT_LEVEL(JO_SCSP_LEVEL_MAX) | JO_SCSP_DIRECT_PAN(pan)));
    jo_audio_program_slot(slot, regs);
}

/** @brief Stop a SCSP slot
 *  @param slot Slot (0 to 31)
 */
static void                         jo_audio_key_off(const unsigned int slot)
{
#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
    unsigned short                  cmd;

    if (__jo_audio_driver_running)
    {
        cmd = (unsigned short)((JO_DRIVER_KEY_OFF << 8) | slot);
        jo_audio_driver_post(&cmd, 1);
        return;
    }
#endif
    JO_SCSP_SLOT(slot, JO_SCSP_SLOT_CONTROL) = (JO_SCSP_SLOT(slot, JO_SCSP_SLOT_CONTROL) & JO_SCSP_KEY_MASK) | JO_SCSP_KEY_ON_EXECUTE;
    JO_SOUND_KEYS();
}

/** @brief Convert a Jo Engine pan to a SCSP pan
 *  @param pan -128 (left) to 127 (right)
 *  @return SCSP pan (JO_SCSP_PAN_xxx)
 */
static unsigned int                 jo_audio_pan(const char pan)
{
    int                             p;

    p = pan;
    if (p == 0)
        return (JO_SCSP_PAN_CENTER);
    // -128 to 127 => attenuation of the other side (0 to 15)
    if (p < 0)
        return (JO_SCSP_PAN_LEFT_SIDE | ((-p) >> 3));
    return (p >> 3);
}

/** @brief The first SCSP slot of a channel (2 slots per channel: left and right of a stereo sound). The slots 16 and
 *  17 take the CD audio (EXTS): the channels 8 and more use the slots from 20
 *  @param channel Channel (0 to JO_SOUND_MAX_CHANNEL - 1)
 */
static  __jo_force_inline unsigned int jo_audio_channel_slot(const unsigned int channel)
{
    return (channel < 8 ? JO_MULT_BY_2(channel) : JO_MULT_BY_2(channel) + 4);
}

/** @brief Check if a channel is playing
 *  @param channel Channel (0 to JO_SOUND_MAX_CHANNEL - 1)
 *  @return true if the sound is not finished
 *  @remarks The end of a sound is computed from its length (the SCSP is not read)
 */
static bool                         jo_audio_channel_status(const unsigned int channel)
{
    jo_audio_channel                *c;

#ifdef JO_COMPILE_WITH_AUDIO_TRACKER_SUPPORT
    if (channel >= __jo_audio_song_first_channel)
        return (true);
#endif
    c = &__jo_audio_channels[channel];
    if (!c->active)
        return (false);
    if ((int)(__jo_core_vblank_count - c->end_vblank) >= 0)
    {
        c->active = false;
        return (false);
    }
    return (true);
}

/** @brief Play a sound on a channel
 *  @param channel Channel (0 to JO_SOUND_MAX_CHANNEL - 1)
 *  @param sound Sound
 *  @remarks A channel uses 2 slots (left and right for a stereo sound)
 */
static void                         jo_audio_channel_on(const unsigned int channel, const jo_sound * const sound, const bool loop)
{
    unsigned int                    slot;
    unsigned int                    offset;
    unsigned int                    samples;
    unsigned int                    rate;
    unsigned int                    bytes_per_channel;
    unsigned int                    length;
    unsigned short                  pitch;
    bool                            bits8;
    bool                            stereo;

    if (sound->data_length == 0 || (sound->data == JO_NULL && sound->resident == 0))
        return;
#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
    jo_audio_tune_off(channel);
#endif
    slot = jo_audio_channel_slot(channel);
    bits8 = (sound->mode & JoSoundMono8Bit) == JoSoundMono8Bit;
    stereo = (sound->mode & JoSoundStereo16Bit) == JoSoundStereo16Bit;
    rate = sound->sample_rate ? sound->sample_rate : JO_SCSP_BASE_SAMPLING_RATE;
    pitch = __jo_scsp_pitch(rate);
    offset = sound->resident != 0 ? sound->resident - 1 : jo_audio_upload_pcm(sound->data, sound->data_length);
    // (the bytes copied: less than the sound when the resident sounds take the sound RAM, the rest played the next data)
    length = sound->data_length;
    if (sound->resident == 0 && length > __jo_audio_resident_start - JO_AUDIO_PCM_AREA_START)
    {
        length = __jo_audio_resident_start - JO_AUDIO_PCM_AREA_START;
        // (a stereo sound cut: its right channel was not copied, its left one played alone; the start of the right one
        // was played after it)
        if (stereo)
            length = JO_MIN(length, JO_DIV_BY_2(sound->data_length));
        stereo = false;
    }
    // Stereo data: left channel samples, then right channel samples
    bytes_per_channel = stereo ? JO_DIV_BY_2(length) : length;
    samples = bits8 ? bytes_per_channel : JO_DIV_BY_2(bytes_per_channel);
    if (samples > JO_AUDIO_MAX_SAMPLES)
        samples = JO_AUDIO_MAX_SAMPLES;
    if (stereo)
    {
        jo_audio_key_on(slot, offset, samples, bits8, pitch, sound->volume, JO_SCSP_PAN_LEFT, loop, sound->reverb & 7);
        jo_audio_key_on(slot + 1, offset + bytes_per_channel, samples, bits8, pitch, sound->volume, JO_SCSP_PAN_RIGHT, loop,
                        sound->reverb & 7);
    }
    else
        jo_audio_key_on(slot, offset, samples, bits8, pitch, sound->volume, jo_audio_pan(sound->pan), loop, sound->reverb & 7);
    // (the 2 slots of a stereo sound start together)
    jo_audio_flush();
    __jo_audio_channels[channel].active = true;
    __jo_audio_channels[channel].stereo = stereo;
    __jo_audio_channels[channel].tone = false;
    __jo_audio_channels[channel].sound = sound;
    __jo_audio_channels[channel].offset = offset;
    __jo_audio_channels[channel].size = JO_AUDIO_ALIGN(sound->data_length);
    __jo_audio_channels[channel].loop = loop;
    __jo_audio_channels[channel].rate = rate;
    // A loop plays until the channel is stopped
    __jo_audio_channels[channel].end_vblank = __jo_core_vblank_count +
                                              (loop ? JO_AUDIO_LOOP_VBLANKS : ((samples * jo_core_get_refresh_rate()) / rate) + 1);
}

/** @brief Stop a channel
 *  @param channel Channel (0 to JO_SOUND_MAX_CHANNEL - 1)
 */
static void                         jo_audio_channel_off(const unsigned int channel)
{
    jo_audio_key_off(jo_audio_channel_slot(channel));
    if (__jo_audio_channels[channel].stereo || __jo_audio_channels[channel].tone)
        jo_audio_key_off(jo_audio_channel_slot(channel) + 1);
    jo_audio_flush();
    __jo_audio_channels[channel].active = false;
}

/** @brief Stop the channels that play a sound copied in an area of the sound RAM taken now by a resident sound or by the
 *  music (the copy is overwritten: a loop, the engine of a vehicle, played the new data, a strident noise)
 *  @param start Start of the area (offset in sound RAM)
 *  @param end End of the area (excluded)
 */
static void                         jo_audio_stop_channels_in(const unsigned int start, const unsigned int end)
{
    register unsigned int           c;

    for (JO_ZERO(c); c < JO_SOUND_MAX_CHANNEL; ++c)
        if (jo_audio_channel_status(c) && __jo_audio_channels[c].offset < end &&
            __jo_audio_channels[c].offset + __jo_audio_channels[c].size > start)
            jo_audio_channel_off(c);
}

bool                jo_audio_is_channel_playing(const unsigned char channel)
{
#ifdef JO_DEBUG
    if (channel >= JO_SOUND_MAX_CHANNEL)
    {
        jo_core_error("channel (%d) is too high (max=%d)", channel, JO_SOUND_MAX_CHANNEL - 1);
        return false;
    }
#endif

    // Also checked in the release builds (without JO_DEBUG)
    if (channel >= JO_SOUND_MAX_CHANNEL)
    {
        return false;
    }

    return (jo_audio_channel_status(channel));
}

void	            jo_audio_play_sound_on_channel(jo_sound * const sound, const unsigned char channel)
{
#ifdef JO_DEBUG
    if (sound == JO_NULL)
    {
        jo_core_error("sound is null");
        return;
    }
    if (channel >= JO_SOUND_MAX_CHANNEL)
    {
        jo_core_error("channel (%d) is too high (max=%d)", channel, JO_SOUND_MAX_CHANNEL);
        return;
    }
    if ((sound->data == JO_NULL && sound->resident == 0) || sound->data_length == 0)
    {
        jo_core_error("sound is empty");
        return;
    }
#endif
    // (checked in all the builds: the slot of a channel after the last one is the common registers of the SCSP)
    if (channel >= JO_SOUND_MAX_CHANNEL || jo_audio_channel_status(channel))
        return ;
    sound->current_playing_channel = channel;
    jo_audio_channel_on(channel, sound, false);
}

void	            jo_audio_play_sound_loop_on_channel(jo_sound * const sound, const unsigned char channel)
{
#ifdef JO_DEBUG
    if (sound == JO_NULL || channel >= JO_SOUND_MAX_CHANNEL || (sound->data == JO_NULL && sound->resident == 0) || sound->data_length == 0)
    {
        jo_core_error("Invalid sound or channel (%d)", channel);
        return;
    }
#endif
    if (channel >= JO_SOUND_MAX_CHANNEL || jo_audio_channel_status(channel))
        return ;
    sound->current_playing_channel = channel;
    jo_audio_channel_on(channel, sound, true);
}

void	            jo_audio_set_channel_sample_rate(const unsigned char channel, const unsigned int sample_rate)
{
    unsigned short  pitch;

    if (channel >= JO_SOUND_MAX_CHANNEL || !jo_audio_channel_status(channel))
        return;
    jo_audio_channel                *c;
    int                             left;

    pitch = __jo_scsp_pitch(sample_rate);
    jo_audio_slot_write(jo_audio_channel_slot(channel), JO_SCSP_SLOT_PITCH, pitch);
    c = &__jo_audio_channels[channel];
    if (c->stereo)
        jo_audio_slot_write(jo_audio_channel_slot(channel) + 1, JO_SCSP_SLOT_PITCH, pitch);
    // (the end of a sound played once: at another rate, the channel was free while its sound played, a new sound
    // overwrote it, or busy after it)
    if (c->tone || c->loop || c->rate == 0 || sample_rate == 0)
        return;
    left = (int)(c->end_vblank - __jo_core_vblank_count);
    if (left > 0)
        c->end_vblank = __jo_core_vblank_count + (unsigned int)left * c->rate / sample_rate + 1;
    c->rate = sample_rate;
}

/** @brief A whole sampling rate in percent (jo_audio_random_sample_rate()) */
# define JO_AUDIO_RATE_PERCENT              (100)

unsigned int        jo_audio_random_sample_rate(const jo_sound * const sound, const int percent)
{
    unsigned int    rate;
    int             range;

    rate = sound->sample_rate ? sound->sample_rate : JO_SCSP_BASE_SAMPLING_RATE;
    if (percent <= 0)
        return (rate);
    range = JO_MIN(percent, JO_AUDIO_RATE_PERCENT - 1);
    return (rate * (unsigned int)(JO_AUDIO_RATE_PERCENT + jo_random_range(-range, range)) / JO_AUDIO_RATE_PERCENT);
}

void	            jo_audio_set_channel_volume(const unsigned char channel, const unsigned char volume)
{
    if (channel >= JO_SOUND_MAX_CHANNEL || !jo_audio_channel_status(channel))
        return;
    jo_audio_slot_write(jo_audio_channel_slot(channel), JO_SCSP_SLOT_TOTAL_LEVEL, (unsigned short)JO_SCSP_TOTAL_LEVEL(volume));
    if (__jo_audio_channels[channel].stereo)
        jo_audio_slot_write(jo_audio_channel_slot(channel) + 1, JO_SCSP_SLOT_TOTAL_LEVEL, (unsigned short)JO_SCSP_TOTAL_LEVEL(volume));
}

void	            jo_audio_set_channel_reverb(const unsigned char channel, const unsigned char level)
{
    if (channel >= JO_SOUND_MAX_CHANNEL || !jo_audio_channel_status(channel))
        return;
    jo_audio_slot_write(jo_audio_channel_slot(channel), JO_SCSP_SLOT_DSP_INPUT, (unsigned short)JO_SCSP_DSP_SEND(0, level & 7));
    if (__jo_audio_channels[channel].stereo)
        jo_audio_slot_write(jo_audio_channel_slot(channel) + 1, JO_SCSP_SLOT_DSP_INPUT, (unsigned short)JO_SCSP_DSP_SEND(0, level & 7));
}

#ifdef JO_COMPILE_WITH_AUDIO_DSP_SUPPORT

/** @brief 2^(-x / 1024) (1 = 4096)
 *  @param x 0 to 32767
 */
static int                          jo_audio_exp2_neg(const unsigned int x)
{
    // 2^(-k / 16), k = 0 to 16 (32768 = 1)
    static const unsigned short     table[17] =
    {
        32768, 31379, 30048, 28774, 27554, 26386, 25268, 24196, 23170, 22188, 21247, 20347, 19484, 18658, 17867, 17110, 16384
    };
    unsigned int                    k;
    unsigned int                    f;
    int                             v;

    k = (x & 1023) >> 6;
    f = x & 63;
    v = table[k] - (int)(((table[k] - table[k + 1]) * f) >> 6);
    return ((v >> (x >> 10)) >> 3);
}

const jo_audio_reverb                jo_audio_reverb_presets[JO_AUDIO_REVERB_PRESET_COUNT] =
{
    // (decay ms, damping, early reflections, tail)
    {600, 95, 70, 80},      // Furnished room: the furniture and the fabrics absorb the high frequencies
    {850, 60, 100, 100},    // Tiles: RT60 0.85 s under 1 kHz, 0.4 s over 4 kHz
    {650, 75, 90, 90},      // Concrete
    {350, 25, 127, 70},     // Steel: short, the close walls reflect everything
    {1400, 55, 60, 110},    // Large hall
    {3000, 40, 45, 118},    // Cave
    {5500, 50, 35, 122},    // Cathedral
};

/*
** The reverberation of dsp/reverb.scsp: the early reflections are taps of its pre-delay line, the tail comes out of 4 combs
** (their mean length: 1234 samples at 44.1 kHz) that start after the pre-delay of the tail (353 samples) and the shortest
** comb (1116 samples)
*/
/** @brief A coefficient of the DSP at 1 (Q12) */
# define JO_AUDIO_REVERB_ONE                (4096)
# define JO_AUDIO_REVERB_ONE_BITS           (12)
/** @brief The feedback of the combs: 60 dB lower after the decay time, 10^(-3 * 1234 / (44100 * decay)) =
 *  2^(-278.9 / decay (ms)): the exponent in 1024th is this divided by the decay (ms) */
# define JO_AUDIO_REVERB_COMB_LOG2          (285614)
# define JO_AUDIO_REVERB_COMB_LOG2_BITS     (10)
/** @brief The low pass filter of the combs at the damping 127 (0.6, Q12) */
# define JO_AUDIO_REVERB_DAMP_MAX           (2458)
/** @brief The level of the tail at its maximum (Q12, just under 1) */
# define JO_AUDIO_REVERB_WET_MAX            (4095)
/** @brief The tail starts after the pre-delay and the shortest comb (ms) */
# define JO_AUDIO_REVERB_TAIL_START_MS      (33)
/** @brief From a send to the output of the DSP: the input divided by 4, the output doubled (dB) */
# define JO_AUDIO_REVERB_PATH_DB            (-6)
/** @brief 20 log10(2): dB per octave (jo_fixed) */
# define JO_AUDIO_REVERB_DB_PER_OCTAVE      JO_FLOAT_TO_FIXED(6.0206f)
/** @brief The taps of the early reflections (ms at 44.1 kHz: 397, 573, 750, 1014 samples) and their gain at the early
 *  level 127 (Q12), the left ones (ER1, ER3) and the right ones (ER2, ER4) */
static const unsigned short         __jo_audio_reverb_early_ms[JO_AUDIO_REVERB_EARLY_COUNT] = {9, 13, 17, 23};
static const unsigned short         __jo_audio_reverb_early_gain[JO_AUDIO_REVERB_EARLY_COUNT] = {1843, 1638, 1229, 1147};
static const unsigned char          __jo_audio_reverb_early_coef[JO_AUDIO_REVERB_EARLY_COUNT] =
{
    JO_SCSP_DSP_REVERB_COEF_ER1, JO_SCSP_DSP_REVERB_COEF_ER2, JO_SCSP_DSP_REVERB_COEF_ER3, JO_SCSP_DSP_REVERB_COEF_ER4
};

static unsigned int                 jo_audio_reverb_decay(const jo_audio_reverb * const reverb)
{
    return (JO_CLAMP(reverb->decay_ms, JO_AUDIO_REVERB_DECAY_MIN, JO_AUDIO_REVERB_DECAY_MAX));
}

static int                          jo_audio_reverb_damp(const jo_audio_reverb * const reverb)
{
    return ((reverb->damping & JO_AUDIO_REVERB_SETTING_MAX) * JO_AUDIO_REVERB_DAMP_MAX / JO_AUDIO_REVERB_SETTING_MAX);
}

static int                          jo_audio_reverb_early_gain(const jo_audio_reverb * const reverb, const int tap)
{
    return ((reverb->early & JO_AUDIO_REVERB_SETTING_MAX) * __jo_audio_reverb_early_gain[tap] / JO_AUDIO_REVERB_SETTING_MAX);
}

static int                          jo_audio_reverb_wet(const jo_audio_reverb * const reverb)
{
    return ((reverb->tail & JO_AUDIO_REVERB_SETTING_MAX) * JO_AUDIO_REVERB_WET_MAX / JO_AUDIO_REVERB_SETTING_MAX);
}

/** @brief A gain of the DSP in dB (Q12, 0: JO_AUDIO_REVERB_SILENT_DB) */
static int                          jo_audio_reverb_db(const int gain)
{
    if (gain <= 0)
        return (JO_AUDIO_REVERB_SILENT_DB);
    return (jo_fixed2int(jo_fixed_mult(jo_fixed_log2(jo_int2fixed(gain) >> JO_AUDIO_REVERB_ONE_BITS), JO_AUDIO_REVERB_DB_PER_OCTAVE)));
}

void                                jo_audio_get_reverb_response(const jo_audio_reverb * const reverb, const unsigned char send,
                                                                 jo_audio_reverb_response * const response)
{
    jo_fixed                        turn;
    jo_fixed                        filter;
    int                             path_db;
    int                             damp;
    int                             i;

    response->tail_start_ms = JO_AUDIO_REVERB_TAIL_START_MS;
    response->bass_decay_ms = (unsigned short)jo_audio_reverb_decay(reverb);
    // The highest frequencies: the low pass filter of the combs takes (1 - d) / (1 + d) more at each turn
    damp = jo_audio_reverb_damp(reverb);
    turn = (jo_fixed)((JO_AUDIO_REVERB_COMB_LOG2 << (16 - JO_AUDIO_REVERB_COMB_LOG2_BITS)) / response->bass_decay_ms);
    filter = jo_fixed_log2(jo_fixed_div(JO_AUDIO_REVERB_ONE + damp, JO_AUDIO_REVERB_ONE - damp));
    response->treble_decay_ms = (unsigned short)((long long)response->bass_decay_ms * turn / (turn + filter));
    path_db = JO_AUDIO_REVERB_PATH_DB - (JO_AUDIO_REVERB_SEND_MAX - JO_MIN(send, JO_AUDIO_REVERB_SEND_MAX)) * JO_AUDIO_REVERB_SEND_STEP_DB;
    for (JO_ZERO(i); i < JO_AUDIO_REVERB_EARLY_COUNT; ++i)
    {
        response->early_ms[i] = __jo_audio_reverb_early_ms[i];
        response->early_db[i] = (short)(send == 0 || reverb->early == 0 ? JO_AUDIO_REVERB_SILENT_DB :
                                        path_db + jo_audio_reverb_db(jo_audio_reverb_early_gain(reverb, i)));
    }
    response->tail_db = (short)(send == 0 || reverb->tail == 0 ? JO_AUDIO_REVERB_SILENT_DB :
                                path_db + jo_audio_reverb_db(jo_audio_reverb_wet(reverb)));
}

void                                jo_audio_set_reverb(const jo_audio_reverb * const reverb)
{
    int                             feedback;
    int                             damp;
    int                             i;

    if (reverb == JO_NULL)
    {
        JO_ZERO(__jo_audio_effect_mix[0]);
        JO_ZERO(__jo_audio_effect_mix[1]);
    }
    else
    {
        feedback = jo_audio_exp2_neg(JO_AUDIO_REVERB_COMB_LOG2 / jo_audio_reverb_decay(reverb));
        damp = jo_audio_reverb_damp(reverb);
        jo_audio_dsp_coef(JO_SCSP_DSP_REVERB_COEF_DAMP, damp);
        jo_audio_dsp_coef(JO_SCSP_DSP_REVERB_COEF_DAMP1, JO_AUDIO_REVERB_ONE - damp);
        jo_audio_dsp_coef(JO_SCSP_DSP_REVERB_COEF_FBD1, (feedback * (JO_AUDIO_REVERB_ONE - damp)) >> JO_AUDIO_REVERB_ONE_BITS);
        jo_audio_dsp_coef(JO_SCSP_DSP_REVERB_COEF_FBD, (feedback * damp) >> JO_AUDIO_REVERB_ONE_BITS);
        for (JO_ZERO(i); i < JO_AUDIO_REVERB_EARLY_COUNT; ++i)
            jo_audio_dsp_coef(__jo_audio_reverb_early_coef[i], jo_audio_reverb_early_gain(reverb, i));
        jo_audio_dsp_coef(JO_SCSP_DSP_REVERB_COEF_WET, jo_audio_reverb_wet(reverb));
        // The outputs of the DSP: left (EFREG 0) through the slot 0, right (EFREG 1) through the slot 1
        __jo_audio_effect_mix[0] = JO_SCSP_EFFECT_LEVEL(JO_SCSP_LEVEL_MAX) | JO_SCSP_EFFECT_PAN(JO_SCSP_PAN_LEFT);
        __jo_audio_effect_mix[1] = JO_SCSP_EFFECT_LEVEL(JO_SCSP_LEVEL_MAX) | JO_SCSP_EFFECT_PAN(JO_SCSP_PAN_RIGHT);
    }
    jo_audio_slot_write(0, JO_SCSP_SLOT_MIXER, __jo_audio_direct_mix[0] | __jo_audio_effect_mix[0]);
    jo_audio_slot_write(1, JO_SCSP_SLOT_MIXER, __jo_audio_direct_mix[1] | __jo_audio_effect_mix[1]);
}

#endif

#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT

/** @brief The waveform of the tones: a sine (16 bits) */
static void                         jo_audio_tone_init(void)
{
    // (a sine by its recurrence: s(n + 1) = 2 cos(w) s(n) - s(n - 1), Q30; 2 cos(2 pi / 1024) = 1.99996235)
    const long long                 c = 2147443143LL;
    long long                       s0;
    long long                       s1;
    long long                       s2;
    int                             n;
    int                             v;
    volatile short                  *wave;

    wave = (volatile short *)(JO_SOUND_RAM + JO_AUDIO_TONE_WAVE);
    s0 = 0;
    // sin(2 pi / 1024) in Q30
    s1 = 6588356LL;
    for (n = 0; n < JO_AUDIO_TONE_SAMPLES; ++n)
    {
        // (32000: a little lower than the maximum, the interpolation of the SCSP doesn't overflow)
        v = (int)((s0 * 32000) >> 30);
        wave[JO_AUDIO_TONE_GUARD + n] = (short)v;
        if (n < JO_AUDIO_TONE_GUARD)
            wave[JO_AUDIO_TONE_GUARD + JO_AUDIO_TONE_SAMPLES + n] = (short)v;
        if (n >= JO_AUDIO_TONE_SAMPLES - JO_AUDIO_TONE_GUARD)
            wave[n - (JO_AUDIO_TONE_SAMPLES - JO_AUDIO_TONE_GUARD)] = (short)v;
        s2 = ((c * s1) >> 30) - s0;
        s0 = s1;
        s1 = s2;
    }
}

/** @brief The pitch register of a tone (the waveform: 1024 samples per period)
 *  @param frequency Hz (the sine played 1024 x frequency samples per second)
 */
static unsigned short               jo_audio_tone_pitch(unsigned int frequency)
{
    int                             oct;
    unsigned int                    base;

    // (44100 x 2^oct x (1 + fns / 1024) = 1024 x frequency: base = 44100 / 1024 x 2^oct; the frequency in 1/256 Hz)
    frequency = JO_MAX(20, JO_MIN(JO_AUDIO_TONE_MAX_FREQUENCY, frequency)) << 8;
    base = (JO_SCSP_BASE_SAMPLING_RATE << 8) / JO_AUDIO_TONE_SAMPLES;
    oct = 0;
    while (frequency < base && oct > -8)
    {
        base >>= 1;
        --oct;
    }
    while (frequency >= (base << 1) && oct < 7)
    {
        base <<= 1;
        ++oct;
    }
    return ((unsigned short)JO_SCSP_PITCH(oct, JO_MIN(JO_SCSP_FNS_MAX, ((frequency - base) << 10) / base)));
}

/** @brief The decay rate of the envelope of the SCSP (D1R) for a decay time
 *  @param ms Time (ms) to fall by 60 dB
 *  @return Rate (1 to 31)
 */
static unsigned int                 jo_audio_decay_rate(const unsigned int ms)
{
    // The time (ms) of a fall by 96 dB (the whole range of the envelope) at each rate (measured on the envelope generator
    // of Mednafen: about 2 times faster every 2 rates)
    static const unsigned int       times[31] =
    {
        126595, 94970, 63298, 47485, 31649, 23742, 15824, 11871, 7912, 5936, 3956, 2968, 1978, 1484, 989, 742, 495, 371,
        247, 186, 124, 93, 62, 46, 31, 23, 15, 12, 8, 6, 6
    };
    unsigned int                    full;
    unsigned int                    r;

    full = ms * 8 / 5;
    for (JO_ZERO(r); r < 30 && times[r + 1] >= full; ++r)
        ;
    // (the closer of the 2 rates)
    if (r < 30 && times[r] - full > full - times[r + 1])
        ++r;
    return (r + 1);
}

/** @brief The attenuation (TL: 0.375 dB steps) of an amplitude
 *  @param amplitude 1 to 32767 (32767: 0 dB)
 */
static unsigned int                 jo_audio_attenuation(unsigned int amplitude)
{
    unsigned int                    steps;

    // (16 steps per 6 dB: 16 x log2(32768 / amplitude), the fraction by the 4 bits below the highest bit)
    if (amplitude == 0)
        return (255);
    JO_ZERO(steps);
    while (amplitude < 16384)
    {
        amplitude <<= 1;
        steps += 16;
    }
    // amplitude: 16384 to 32767; 16 x log2(32768 / amplitude) ~ 16 x (32768 - amplitude) / 16384 x 0.9
    steps += ((32768 - amplitude) * 15) >> 14;
    return (JO_MIN(255, steps));
}

/** @brief Play a tone on a channel (see jo_audio_play_tone()): the tune of the channel goes on */
static void                         jo_audio_tone_on(const jo_audio_tone * const tone, const unsigned char channel)
{
    unsigned short                  regs[JO_AUDIO_SLOT_REGISTERS];
    unsigned short                  cmd[4];
    unsigned short                  pitch;
    unsigned short                  modulator_pitch;
    unsigned int                    slot;
    unsigned int                    rate;
    unsigned int                    offset;
    bool                            fm;

#ifdef JO_DEBUG
    if (tone == JO_NULL || channel >= JO_SOUND_MAX_CHANNEL)
    {
        jo_core_error("Invalid tone or channel (%d)", channel);
        return;
    }
#endif
    if (channel >= JO_SOUND_MAX_CHANNEL || jo_audio_channel_status(channel))
        return;
    slot = jo_audio_channel_slot(channel);
    fm = tone->modulation != 0 && tone->waveform == JoToneSine;
    pitch = jo_audio_tone_pitch(tone->frequency);
    JO_ZERO(modulator_pitch);
    rate = tone->decay_ms ? jo_audio_decay_rate(tone->decay_ms) : 0;
    offset = JO_AUDIO_TONE_START;
    // The modulator (the second slot): not heard, its output modulates the carrier (the first slot reads it in the stack
    // of the outputs of the slots, one sample before: MDXSL = MDYSL = 32 + 1). The modulation in samples: 2 x its output
    // / 2^(16 - MDL); MDL 10: the output / 32. An index of 1 radian: 1024 / (2 pi) = 163 samples, an output of 5215
    if (fm)
    {
        modulator_pitch = jo_audio_tone_pitch((tone->frequency * JO_MAX(1, tone->modulator_ratio)) >> 2);
        regs[0] = (unsigned short)(JO_SCSP_LOOP_NORMAL | JO_SCSP_START_ADDRESS_HIGH(offset));
        regs[1] = (unsigned short)JO_SCSP_START_ADDRESS_LOW(offset);
        regs[2] = 0;
        regs[3] = JO_AUDIO_TONE_SAMPLES;
        regs[4] = (unsigned short)JO_SCSP_ENVELOPE_ATTACK(JO_SCSP_ATTACK_RATE_MAX, rate, rate);
        regs[5] = (unsigned short)JO_SCSP_ENVELOPE_RELEASE(JO_SCSP_RELEASE_RATE_MAX);
        regs[6] = (unsigned short)jo_audio_attenuation(JO_MIN(32767, tone->modulation * 326));
        regs[7] = 0;
        regs[8] = modulator_pitch;
        regs[9] = 0;
        regs[10] = 0;
        regs[11] = 0;
        jo_audio_program_slot(slot + 1, regs);
    }
    // The carrier
    regs[0] = (unsigned short)((tone->waveform == JoToneNoise ? JO_SCSP_SOURCE_NOISE : 0) | JO_SCSP_LOOP_NORMAL |
                               JO_SCSP_START_ADDRESS_HIGH(offset));
    regs[1] = (unsigned short)JO_SCSP_START_ADDRESS_LOW(offset);
    regs[2] = 0;
    regs[3] = JO_AUDIO_TONE_SAMPLES;
    regs[4] = (unsigned short)JO_SCSP_ENVELOPE_ATTACK(JO_SCSP_ATTACK_RATE_MAX, rate, rate);
    regs[5] = (unsigned short)JO_SCSP_ENVELOPE_RELEASE(JO_SCSP_RELEASE_RATE_MAX);
    regs[6] = (unsigned short)JO_SCSP_TOTAL_LEVEL(tone->volume);
    regs[7] = (unsigned short)(fm ? JO_SCSP_MODULATION(10, 33, 33) : 0);
    regs[8] = pitch;
    regs[9] = (unsigned short)(tone->tremolo ? JO_SCSP_LFO(tone->tremolo_rate, JO_SCSP_LFO_TRIANGLE, tone->tremolo) : 0);
    regs[10] = (unsigned short)JO_SCSP_DSP_SEND(0, tone->reverb & 7);
    regs[11] = jo_audio_mixer(slot, (unsigned short)(JO_SCSP_DIRECT_LEVEL(JO_SCSP_LEVEL_MAX) | JO_SCSP_DIRECT_PAN(jo_audio_pan(tone->pan))));
    jo_audio_program_slot(slot, regs);
    // The glides (the modulator glides by the same ratio)
    if (__jo_audio_driver_running && tone->end_frequency != 0 && tone->end_frequency != tone->frequency)
    {
        cmd[0] = (unsigned short)((JO_DRIVER_GLIDE << 8) | slot);
        cmd[1] = (unsigned short)JO_DRIVER_GLIDE_PITCH(jo_audio_tone_pitch(tone->end_frequency));
        cmd[2] = (unsigned short)(32768 / JO_MAX(2, tone->glide_ms));
        cmd[3] = (unsigned short)JO_DRIVER_GLIDE_PITCH(pitch);
        jo_audio_driver_post(cmd, 4);
        if (fm)
        {
            cmd[0] = (unsigned short)((JO_DRIVER_GLIDE << 8) | (slot + 1));
            cmd[1] = (unsigned short)JO_DRIVER_GLIDE_PITCH(jo_audio_tone_pitch((tone->end_frequency * JO_MAX(1, tone->modulator_ratio)) >> 2));
            cmd[3] = (unsigned short)JO_DRIVER_GLIDE_PITCH(modulator_pitch);
            jo_audio_driver_post(cmd, 4);
        }
    }
    jo_audio_flush();
    __jo_audio_channels[channel].active = true;
    __jo_audio_channels[channel].stereo = false;
    __jo_audio_channels[channel].tone = fm;
    __jo_audio_channels[channel].sound = JO_NULL;
    // (no sound in the sound RAM to keep)
    __jo_audio_channels[channel].offset = JO_AUDIO_PCM_AREA_END;
    JO_ZERO(__jo_audio_channels[channel].size);
    __jo_audio_channels[channel].end_vblank = __jo_core_vblank_count +
                                              (tone->decay_ms ? (tone->decay_ms * 8 / 5 * jo_core_get_refresh_rate()) / 1000 + 1 : JO_AUDIO_LOOP_VBLANKS);
}

/** @brief Start the notes of a tune whose time has come (the time compared in ms x refresh rate: no division) */
static void                         jo_audio_tune_step(const unsigned int channel)
{
    jo_audio_tune                   *t;
    const jo_audio_note             *note;
    unsigned int                    elapsed;

    t = &__jo_audio_tunes[channel];
    elapsed = (__jo_core_vblank_count - t->start_vblank) * JO_AUDIO_MS_PER_SECOND;
    while (t->next < t->count)
    {
        note = &t->notes[t->next];
        if (elapsed < (unsigned int)note->start_ms * jo_core_get_refresh_rate())
            return;
        ++t->next;
        if (jo_audio_channel_status(channel))
            jo_audio_channel_off(channel);
        if (note->tone.volume != 0)
            jo_audio_tone_on(&note->tone, (unsigned char)channel);
    }
    jo_audio_tune_off(channel);
}

static void                         jo_audio_tunes_update(void)
{
    unsigned int                    c;

    for (JO_ZERO(c); c < JO_SOUND_MAX_CHANNEL; ++c)
        if (__jo_audio_tunes[c].on)
            jo_audio_tune_step(c);
}

void                                jo_audio_play_tone(const jo_audio_tone * const tone, const unsigned char channel)
{
    if (channel < JO_SOUND_MAX_CHANNEL)
        jo_audio_tune_off(channel);
    jo_audio_tone_on(tone, channel);
}

void                                jo_audio_play_tune(const jo_audio_note * const notes, const unsigned char count,
                                                       const unsigned char channel)
{
    jo_audio_tune                   *t;

#ifdef JO_DEBUG
    if (notes == JO_NULL || channel >= JO_SOUND_MAX_CHANNEL)
    {
        jo_core_error("Invalid tune or channel (%d)", channel);
        return;
    }
#endif
    if (channel >= JO_SOUND_MAX_CHANNEL || count == 0)
        return;
    t = &__jo_audio_tunes[channel];
    t->notes = notes;
    t->count = count;
    JO_ZERO(t->next);
    t->start_vblank = __jo_core_vblank_count;
    if (!t->on)
        ++__jo_audio_tunes_playing;
    t->on = true;
    __jo_core_tunes_update = jo_audio_tunes_update;
    jo_audio_tune_step(channel);
}

#endif

/*
 Special thanks for VBT for sharing his experience with multiple PCMs.
 https://segaxtreme.net/threads/another-sonic-homebrew-for-saturn.23846/page-2
*/
void                        jo_audio_play_sound_on_next_channel(jo_sound * const sound, const int first, const int count, int * const next)
{
    const int               channel = first + *next;
    int                     after;

    after = *next + 1;
    // (a division only when the group is smaller than at the last call)
    if (after >= count)
        after = after == count ? 0 : after % count;
    *next = after;
    jo_audio_stop_channel((unsigned char)channel);
    jo_audio_play_sound_on_channel(sound, (unsigned char)channel);
}

/** @brief The listener of the sounds (see jo_audio_set_listener()) */
static jo_fixed             __jo_audio_listener_x = 0;
static jo_fixed             __jo_audio_listener_z = 0;
static int                  __jo_audio_listener_yaw = 0;

void                        jo_audio_set_listener(const jo_fixed x, const jo_fixed z, const int yaw)
{
    __jo_audio_listener_x = x;
    __jo_audio_listener_z = z;
    __jo_audio_listener_yaw = yaw;
}

/** @brief The way left to the range of a sound, in 64ths (see jo_audio_distance_steps) */
# define JO_AUDIO_DISTANCE_LEVELS   (64)

/** @brief The steps of volume lost by a sound for the way left to its range: 16 x log2(64 / i), a step is 0.75 dB. The volume is a
 *  number of dB, not a part of the amplitude: lowered in proportion to the distance, a sound was 48 dB lower at half of its
 *  range, not heard */
static const unsigned char  jo_audio_distance_steps[JO_AUDIO_DISTANCE_LEVELS + 1] =
{
    127,  96,  80,  71,  64,  59,  55,  51,  48,  45,  43,  41,  39,  37,  35,  33,
     32,  31,  29,  28,  27,  26,  25,  24,  23,  22,  21,  20,  19,  18,  17,  17,
     16,  15,  15,  14,  13,  13,  12,  11,  11,  10,  10,   9,   9,   8,   8,   7,
      7,   6,   6,   5,   5,   4,   4,   3,   3,   3,   2,   2,   1,   1,   1,   0,
      0
};

void                        jo_audio_set_sound_position(jo_sound * const sound, const jo_fixed x, const jo_fixed z, const int volume,
                                                        const int range)
{
    const int               dx = jo_fixed2int(x - __jo_audio_listener_x);
    const int               dz = jo_fixed2int(z - __jo_audio_listener_z);
    const int               distance = (int)jo_sqrt((unsigned int)(dx * dx + dz * dz));
    unsigned int            left;

    // (the right of the listener: (cos yaw, -sin yaw); a sound on his right louder in the right speaker)
    sound->pan = (char)(distance > 0 ? jo_fixed2int(dx * jo_cos(__jo_audio_listener_yaw) - dz * jo_sin(__jo_audio_listener_yaw)) *
                                       JO_AUDIO_SIDE_PAN / distance : 0);
    sound->volume = JO_MIN_AUDIO_VOLUME;
    if (distance >= range)
        return;
    left = (unsigned int)jo_fixed_div(range - distance, range) / (JO_FIXED_1 / JO_AUDIO_DISTANCE_LEVELS);
    sound->volume = (unsigned char)JO_CLAMP(volume - jo_audio_distance_steps[left], JO_MIN_AUDIO_VOLUME, JO_MAX_AUDIO_VOLUME);
}

void	                    jo_audio_play_sound(jo_sound * const sound)
{
    register unsigned int   i;

#ifdef JO_DEBUG
    if (sound == JO_NULL)
    {
        jo_core_error("sound is null");
        return;
    }
#endif
    if (sound->volume == JO_MIN_AUDIO_VOLUME)
        return ;
    for (JO_ZERO(i); i < JO_SOUND_MAX_CHANNEL; ++i)
    {
        if (!jo_audio_channel_status(i))
        {
            jo_audio_play_sound_on_channel(sound, i);
            return ;
        }
    }
}

int                         jo_audio_usage_percent(void)
{
    register unsigned int   i;
    int                     free_channel;

    JO_ZERO(free_channel);
    for (JO_ZERO(i); i < JO_SOUND_MAX_CHANNEL; ++i)
    {
        if (!jo_audio_channel_status(i))
            ++free_channel;
    }
    return (JO_PERCENT_USED(JO_SOUND_MAX_CHANNEL, free_channel));
}

void                jo_audio_free_pcm(jo_sound *sound)
{
#ifdef JO_DEBUG
    if (sound == JO_NULL)
    {
        jo_core_error("sound is null");
        return;
    }
#endif
    if (sound->data != JO_NULL)
    {
        jo_audio_forget_pcm(sound->data);
        jo_free(sound->data);
    }
    sound->data = JO_NULL;
    // (a resident sound stays in the sound RAM until jo_audio_free_resident())
    JO_ZERO(sound->resident);
}

/** @brief Take an area at the end of the sound RAM, before the resident sounds (a resident sound, the samples of the
 *  music or of a movie): the copied sounds that were there are forgotten (copied again before when they play) and the
 *  channels that play them stopped
 *  @param size Size (bytes)
 *  @return Offset in the sound RAM (aligned on 32 bytes), 0: no room (a room for the copied sounds stays before)
 */
JO_LOW_WORK_RAM_CODE
static unsigned int                 jo_audio_reserve_sound_ram(const unsigned int size)
{
    unsigned int                    start;
    register unsigned int           i;

    if (__jo_audio_resident_start < JO_AUDIO_PCM_AREA_START + JO_AUDIO_COPIED_ROOM + size)
        return (0);
    start = (__jo_audio_resident_start - size) & ~0x1F;
    for (JO_ZERO(i); i < JO_AUDIO_CACHE_ENTRIES; ++i)
        if (__jo_audio_cache[i].data != JO_NULL && __jo_audio_cache[i].offset + __jo_audio_cache[i].size > start)
            __jo_audio_cache[i].data = JO_NULL;
    if (__jo_audio_alloc_next > start)
        __jo_audio_alloc_next = JO_AUDIO_PCM_AREA_START;
    jo_audio_stop_channels_in(start, __jo_audio_resident_start);
    __jo_audio_resident_start = start;
    return (start);
}

JO_LOW_WORK_RAM_CODE
bool                jo_audio_make_resident(jo_sound *sound)
{
    unsigned int    size;
    unsigned int    start;

#ifdef JO_DEBUG
    if (sound == JO_NULL)
    {
        jo_core_error("sound is null");
        return (false);
    }
#endif
    if (sound->resident != 0)
        return (true);
    if (sound->data == JO_NULL || sound->data_length == 0)
        return (false);
    size = JO_AUDIO_ALIGN(sound->data_length);
    if ((start = jo_audio_reserve_sound_ram(size)) == 0)
        return (false);
    jo_dma_copy(sound->data, (void *)(JO_SOUND_RAM + start), size);
    jo_audio_forget_pcm(sound->data);
    jo_free(sound->data);
    sound->data = JO_NULL;
    sound->resident = start + 1;
    return (true);
}

#ifdef JO_COMPILE_WITH_FS_SUPPORT
static bool                         jo_audio_music_has_buffer(void);
static unsigned int                 __jo_audio_stream_sound_ram(void);
static void                         __jo_audio_stream_keep_place(const unsigned int resident_start);
#endif

void                jo_audio_free_resident(void)
{
#ifdef JO_COMPILE_WITH_AUDIO_TRACKER_SUPPORT
    jo_audio_stop_song();
#endif
#ifdef JO_COMPILE_WITH_FS_SUPPORT
    // (the place of a music stopped too: the next one takes it again at the end of the sound RAM; kept, the music played
    // after the resident sounds of a level was in the middle of the sound RAM, and the next levels had only the room before)
    if (!jo_audio_music_has_buffer())
        JO_ZERO(__jo_audio_music_sound_ram);
#endif
    // (the samples of a music that plays, of a stream and of a movie keep their place)
    __jo_audio_resident_start = __jo_audio_music_sound_ram != 0 ? __jo_audio_music_sound_ram : JO_AUDIO_PCM_AREA_END;
#ifdef JO_COMPILE_WITH_FS_SUPPORT
    if (__jo_audio_stream_sound_ram() != 0 && __jo_audio_stream_sound_ram() < __jo_audio_resident_start)
    {
        __jo_audio_stream_keep_place(__jo_audio_resident_start);
        __jo_audio_resident_start = __jo_audio_stream_sound_ram();
    }
#endif
#ifdef JO_COMPILE_WITH_VIDEO_SUPPORT
    if (__jo_audio_movie_sound_ram != 0 && __jo_audio_movie_sound_ram < __jo_audio_resident_start)
    {
        __jo_audio_movie_resident_start = __jo_audio_resident_start;
        __jo_audio_resident_start = __jo_audio_movie_sound_ram;
    }
#endif
}

#ifdef JO_COMPILE_WITH_VIDEO_SUPPORT

unsigned int        __jo_audio_reserve_movie(const unsigned int size)
{
    jo_audio_channel    *c;

    if (__jo_audio_movie_sound_ram == 0)
    {
        __jo_audio_movie_resident_start = __jo_audio_resident_start;
        if ((__jo_audio_movie_sound_ram = jo_audio_reserve_sound_ram(size)) == 0)
            return (0);
    }
    // The slots of the last channel play the movie: the channel stays busy
    if (jo_audio_channel_status(JO_SOUND_MAX_CHANNEL - 1))
        jo_audio_channel_off(JO_SOUND_MAX_CHANNEL - 1);
    c = &__jo_audio_channels[JO_SOUND_MAX_CHANNEL - 1];
    c->active = true;
    c->end_vblank = __jo_core_vblank_count + JO_AUDIO_LOOP_VBLANKS;
    c->offset = __jo_audio_movie_sound_ram;
    c->size = size;
    c->stereo = true;
    c->tone = false;
    c->loop = true;
    c->rate = 0;
    c->sound = JO_NULL;
    return (__jo_audio_movie_sound_ram);
}

void                __jo_audio_release_movie(void)
{
    if (__jo_audio_movie_sound_ram == 0)
        return;
    __jo_audio_channels[JO_SOUND_MAX_CHANNEL - 1].active = false;
    // (given back if nothing was put before it since)
    if (__jo_audio_resident_start == __jo_audio_movie_sound_ram)
        __jo_audio_resident_start = __jo_audio_movie_resident_start;
    __jo_audio_movie_sound_ram = 0;
}

#endif

void	            jo_audio_stop_sound(const jo_sound * const sound)
{
#ifdef JO_DEBUG
    if (sound == JO_NULL)
    {
        jo_core_error("sound is null");
        return;
    }
    if (sound->current_playing_channel >= JO_SOUND_MAX_CHANNEL)
    {
        jo_core_error("channel (%d) is too high (max=%d)", sound->current_playing_channel, JO_SOUND_MAX_CHANNEL);
        return;
    }
#endif
    // (only if the channel still plays this sound: another sound may play on it now)
    if (sound->current_playing_channel >= JO_SOUND_MAX_CHANNEL || !jo_audio_channel_status(sound->current_playing_channel) ||
        __jo_audio_channels[sound->current_playing_channel].sound != sound)
        return ;
    jo_audio_channel_off(sound->current_playing_channel);
}

void	            jo_audio_stop_channel(const unsigned char channel)
{
#ifdef JO_DEBUG
    if (channel >= JO_SOUND_MAX_CHANNEL)
    {
        jo_core_error("channel (%d) is too high (max=%d)", channel, JO_SOUND_MAX_CHANNEL - 1);
        return;
    }
#endif
    if (channel >= JO_SOUND_MAX_CHANNEL)
        return ;
#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
    jo_audio_tune_off(channel);
#endif
    if (!jo_audio_channel_status(channel))
        return ;
    jo_audio_channel_off(channel);
}

#ifdef JO_COMPILE_WITH_FS_SUPPORT

static void         __jo_audio_load_pcm_async_callback(char *contents, int length, int optional_token)
{
    jo_sound        *sound;

    sound = (jo_sound *)optional_token;
    sound->data_length = length;
    sound->data = contents;
    sound->volume = JO_MAX_AUDIO_VOLUME;
    // (a new sound: not the resident copy of the sound loaded before in this structure, see jo_audio_load_pcm())
    JO_ZERO(sound->resident);
}

bool                jo_audio_load_pcm_async(const char * const filename, const jo_sound_mode mode, jo_sound *sound)
{
#ifdef JO_DEBUG
    if (sound == JO_NULL)
    {
        jo_core_error("sound is null");
        return (false);
    }
#endif
    sound->mode = mode;
    if (!jo_fs_read_file_async(filename, __jo_audio_load_pcm_async_callback, (int)sound))
        return (false);
    return true;
}

JO_LOW_WORK_RAM_CODE
bool                jo_audio_load_pcm(const char * const filename, const jo_sound_mode mode, jo_sound *sound)
{
    char            *pcm;
    int             len;

#ifdef JO_DEBUG
    if (sound == JO_NULL)
    {
        jo_core_error("sound is null");
        return (false);
    }
#endif
    if ((pcm = jo_fs_read_file(filename, &len)) == JO_NULL)
        return (false);
    sound->mode = mode;
    sound->data_length = len;
    sound->data = pcm;
    sound->volume = JO_MAX_AUDIO_VOLUME;
    JO_ZERO(sound->resident);
    return (true);
}

/** @brief A little endian value of a WAV file */
static  __jo_force_inline unsigned int  jo_audio_wav_value(const unsigned char * const p, const int bytes)
{
    return (bytes == 2 ? (unsigned int)(p[0] | (p[1] << 8)) : (unsigned int)(p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned int)p[3] << 24)));
}

/** @brief The format of the samples of a WAV file (1: PCM, 0x11: IMA ADPCM)
 *  @param p The chunk "fmt " (24 bytes in the file at least)
 *  @param end The end of the bytes read
 *  @remarks WAVE_FORMAT_EXTENSIBLE (0xFFFE): the format is the first 2 bytes of its sub format (written by the encoders
 *  for the samples of more than 16 bits or more than 2 channels, by some for any file: such a 16 bits file was refused)
 */
static unsigned int                 jo_audio_wav_format(const unsigned char * const p, const unsigned char * const end)
{
    unsigned int                    format;

    format = jo_audio_wav_value(p + 8, 2);
    if (format == 0xFFFE && jo_audio_wav_value(p + 4, 4) >= 40 && p + 34 <= end)
        format = jo_audio_wav_value(p + 32, 2);
    return (format);
}

JO_LOW_WORK_RAM_CODE
bool                jo_audio_load_wav(const char * const filename, jo_sound *sound)
{
    unsigned char   *file;
    unsigned char   *p;
    unsigned char   *end;
    unsigned char   *data;
    unsigned int    size;
    unsigned int    channels;
    unsigned int    rate;
    unsigned int    bits;
    unsigned int    frames;
    unsigned int    k;
    unsigned int    w;
    int             len;
    unsigned char   c;

#ifdef JO_DEBUG
    if (sound == JO_NULL)
    {
        jo_core_error("sound is null");
        return (false);
    }
#endif
    if ((file = (unsigned char *)jo_fs_read_file(filename, &len)) == JO_NULL)
        return (false);
    // RIFF "WAVE", then the chunks: "fmt " (PCM: format 1), "data"
    channels = rate = bits = size = 0;
    data = JO_NULL;
    end = file + len;
    if (len < 12 || file[0] != 'R' || file[1] != 'I' || file[8] != 'W' || file[9] != 'A')
    {
        jo_free(file);
        return (false);
    }
    for (p = file + 12; end - p >= 8; p += 8 + ((size + 1) & ~1U))
    {
        size = jo_audio_wav_value(p + 4, 4);
        if (p[0] == 'f' && p[1] == 'm' && p[2] == 't' && p + 24 <= end && jo_audio_wav_format(p, end) == 1)
        {
            channels = jo_audio_wav_value(p + 10, 2);
            rate = jo_audio_wav_value(p + 12, 4);
            bits = jo_audio_wav_value(p + 22, 2);
        }
        else if (p[0] == 'd' && p[1] == 'a' && p[2] == 't' && p[3] == 'a')
        {
            data = p + 8;
            // (compared as sizes: a size of 0xFFFFFFFF, written by the encoders of streams, wrapped the pointer around)
            if (size > (unsigned int)(end - data))
                size = (unsigned int)(end - data);
            break;
        }
        // (a chunk after the end of the file: the end, the next chunk would be out of the file or before it)
        if (size > (unsigned int)(end - p) - 8)
            break;
    }
    if (data == JO_NULL || (bits != 8 && bits != 16) || (channels != 1 && channels != 2) || rate == 0)
    {
#ifdef JO_DEBUG
        jo_core_error("%s: not a PCM WAV", filename);
#endif
        jo_free(file);
        return (false);
    }
    // The samples at the start of the block (it is freed by its address), for the SCSP: 16 bits big endian, 8 bits signed
    frames = size / (channels * (bits >> 3));
    size = frames * channels * (bits >> 3);
    if (channels == 1)
        jo_memcpy(file, data, size);
    else
    {
        // (stereo: the left samples, then the right ones; the right ones in a copy)
        p = (unsigned char *)jo_malloc(size >> 1);
        if (p == JO_NULL)
        {
            jo_free(file);
            return (false);
        }
        // (converted on the way: the left samples are written over the ones already read)
        if (bits == 16)
            for (JO_ZERO(k); k < size >> 1; k += 2, data += 4)
            {
                c = data[0];
                file[k] = data[1];
                file[k + 1] = c;
                p[k] = data[3];
                p[k + 1] = data[2];
            }
        else
            for (JO_ZERO(k); k < frames; ++k, data += 2)
            {
                file[k] = data[0] ^ 0x80;
                p[k] = data[1] ^ 0x80;
            }
        jo_memcpy(file + (size >> 1), p, size >> 1);
        jo_free(p);
    }
    // (4 bytes at once: file is the start of a block of jo_malloc(), aligned on 4 bytes; byte by byte, 1.4 % of the loading
    // of a 3D game)
    if (channels == 1 && bits == 16)
    {
        for (JO_ZERO(k); k + 3 < size; k += 4)
        {
            w = *(unsigned int *)(file + k);
            *(unsigned int *)(file + k) = ((w >> 8) & 0x00FF00FFu) | ((w & 0x00FF00FFu) << 8);
        }
        for (; k + 1 < size; k += 2)
        {
            c = file[k];
            file[k] = file[k + 1];
            file[k + 1] = c;
        }
    }
    else if (channels == 1)
    {
        for (JO_ZERO(k); k + 3 < size; k += 4)
            *(unsigned int *)(file + k) ^= 0x80808080u;
        for (; k < size; ++k)
            file[k] ^= 0x80;
    }
    sound->mode = channels == 2 ? (bits == 8 ? JoSoundStereo8Bit : JoSoundStereo16Bit) : (bits == 8 ? JoSoundMono8Bit : JoSoundMono16Bit);
    sound->data = (char *)file;
    sound->data_length = size;
    sound->sample_rate = rate;
    sound->volume = JO_MAX_AUDIO_VOLUME;
    JO_ZERO(sound->pan);
    JO_ZERO(sound->resident);
    return (true);
}

/*
** Music streamed from the CD
*/

/** @brief The slots of the music (free between the slots of the CD audio and the slots of the channels 8 and more) */
# define JO_AUDIO_MUSIC_LEFT_SLOT           (18)
# define JO_AUDIO_MUSIC_RIGHT_SLOT          (19)
/** @brief The samples in sound RAM: a loop of 4 blocks of 4096 samples (16 bits) per side, the SCSP tells the block it plays */
# define JO_AUDIO_MUSIC_BLOCK_SAMPLES       (4096)
# define JO_AUDIO_MUSIC_RING_SAMPLES        (4 * JO_AUDIO_MUSIC_BLOCK_SAMPLES)
# define JO_AUDIO_MUSIC_RING_MASK           (JO_AUDIO_MUSIC_RING_SAMPLES - 1)
# define JO_AUDIO_MUSIC_AHEAD               (3 * JO_AUDIO_MUSIC_BLOCK_SAMPLES)
/** @brief IMA ADPCM decoded by the 68000: the samples decoded before the music plays (the 2 blocks of the margin of
 *  jo_audio_music_decode()), JO_AUDIO_MUSIC_PRIME_STEP more given to it at each frame (it decodes them meanwhile) */
# define JO_AUDIO_MUSIC_PRIME_SAMPLES       (2 * JO_AUDIO_MUSIC_BLOCK_SAMPLES)
# define JO_AUDIO_MUSIC_PRIME_STEP          (JO_AUDIO_MUSIC_BLOCK_SAMPLES / 4)
/** @brief The bytes of a side in sound RAM: its ring, then a copy of its first sample (the SCSP interpolates the last sample
 *  of the loop with the next one in the memory, at a rate other than 44.1 kHz) and 2 bytes (4 bytes aligned) */
# define JO_AUDIO_MUSIC_SIDE_SIZE           (JO_AUDIO_MUSIC_RING_SAMPLES * 2 + 4)
#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
/** @brief The compressed bytes given to the 68000 (IMA ADPCM, see jo_audio_music_post_ima()), after the 2 sides */
# define JO_AUDIO_MUSIC_JOB_AREA_SIZE       (16384)
#else
# define JO_AUDIO_MUSIC_JOB_AREA_SIZE       (0)
#endif
/** @brief The sound RAM taken by the music (left then right side) */
# define JO_AUDIO_MUSIC_SOUND_RAM_SIZE      (2 * JO_AUDIO_MUSIC_SIDE_SIZE + JO_AUDIO_MUSIC_JOB_AREA_SIZE)
/** @brief Samples decoded per side before they are written in the sound RAM (by 32 bits, see jo_audio_music_flush()) */
# define JO_AUDIO_MUSIC_STAGE_SAMPLES       (256)
/** @brief Bytes of the file read in advance in work RAM (a power of 2) */
#ifndef JO_AUDIO_MUSIC_BUFFER_SIZE
# define JO_AUDIO_MUSIC_BUFFER_SIZE         (65536)
#endif
_Static_assert(JO_AUDIO_MUSIC_BUFFER_SIZE >= 16384 && (JO_AUDIO_MUSIC_BUFFER_SIZE & (JO_AUDIO_MUSIC_BUFFER_SIZE - 1)) == 0,
               "JO_AUDIO_MUSIC_BUFFER_SIZE: a power of 2, 16384 or more");
# define JO_AUDIO_MUSIC_BUFFER_MASK         (JO_AUDIO_MUSIC_BUFFER_SIZE - 1)
# define JO_AUDIO_MUSIC_SECTOR_SIZE         (2048)
/** @brief Biggest block of an IMA ADPCM file */
# define JO_AUDIO_MUSIC_MAX_BLOCK           (4096)
/** @brief The reads done while a file is loaded (the buffer of the music below a quarter): the VBLANKs they wait for a
 *  sector at most (a count of tries waited seconds on a console when the drive gave nothing: the game was a slideshow).
 *  More than a seek and than JO_CD_LOST_CHECK of fs.c (a lost read is started again in this time) */
# define JO_AUDIO_MUSIC_URGENT_VBLANKS      (30)
/** @brief After such a read that got nothing, the VBLANKs the file has the drive for itself (otherwise each poll of the
 *  file read started the music again, then the file again: neither got a sector) */
# define JO_AUDIO_MUSIC_URGENT_BACKOFF      (60)
/** @brief A header of a music read wrong (sectors of another read, on the optical drive emulators: no music for the
 *  whole mission) is read again from the start of the file, this many times in all */
# define JO_AUDIO_MUSIC_HEADER_TRIES        (4)
/** @brief No limit to the samples decoded (see jo_audio_music_decode()) */
# define JO_AUDIO_MUSIC_NO_QUOTA            (0xFFFFFFFF)

typedef enum
{
    JoAudioMusicPcm8,
    JoAudioMusicPcm16,
    JoAudioMusicImaAdpcm
}                                   jo_audio_music_format;

static struct
{
    volatile bool                   playing;
    bool                            paused;
    bool                            loop;
    volatile bool                   end_of_data;
    jo_audio_music_format           format;
    unsigned int                    channels;
    unsigned int                    rate;
    unsigned int                    block_align;
    unsigned int                    samples_per_block;
    unsigned int                    frame_size;     // Bytes of a sample of all the channels (PCM)
    unsigned int                    quota;          // Samples decoded at most at each VBLANK (twice the samples played)
    unsigned int                    fad;
    unsigned int                    data_start;
    unsigned int                    data_end;
    unsigned int                    cursor;
    unsigned int                    reading_sector;
    unsigned char                   *buffer;
    volatile unsigned int           in;
    volatile unsigned int           out;
    unsigned int                    written;        // Samples written in the sound RAM (the total count)
    unsigned int                    staged;         // Samples decoded, not written yet (see jo_audio_music_flush())
    unsigned int                    ima_left;       // Samples of the IMA ADPCM block being decoded (0: the next block)
    const unsigned char             *ima_data;      // The next bytes of this block
    int                             ima_sample[2];
    unsigned int                    ima_index[2];   // Step index x 64 (see __jo_audio_ima_table)
    unsigned int                    played_blocks;
    unsigned int                    block;
    unsigned int                    block_vblank;   // The VBLANK when the block played was seen
    unsigned int                    frame_samples;  // Samples played per frame (rounded down)
    unsigned int                    end_written;
    unsigned int                    underruns;
    volatile bool                   ended;
    unsigned char                   volume;
    bool                            starting;       // Read without stopping the game, then played (jo_audio_music_start())
    unsigned char                   header_tries;   // Its header read wrong (JO_AUDIO_MUSIC_HEADER_TRIES)
    bool                            urgent_failed;  // An urgent read got nothing at urgent_vblank (JO_AUDIO_MUSIC_URGENT_BACKOFF)
    unsigned int                    urgent_vblank;
    bool                            priming;        // Its first samples decoded (jo_audio_music_start())
    unsigned int                    file_size;
    const char                      *filename;
}                                   __jo_audio_music = { .volume = JO_DEFAULT_AUDIO_VOLUME };

static unsigned int                 __jo_audio_music_sector[JO_AUDIO_MUSIC_SECTOR_SIZE / 4];
static unsigned int                 __jo_audio_music_block[JO_AUDIO_MUSIC_MAX_BLOCK / 4];
static short                        __jo_audio_music_stage[2][JO_AUDIO_MUSIC_STAGE_SAMPLES] __attribute__((aligned(4)));

extern void                         (*__jo_core_music_vblank)(void);
extern void                         (*__jo_core_music_update)(void);

static const short                  __jo_audio_ima_steps[89] =
{
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
    130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060,
    1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132,
    7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

static const signed char            __jo_audio_ima_index[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

/** @brief IMA ADPCM, for each step index and each code (16): the difference added to the sample (bits 31-16, signed),
 *  computed as the decoder of the format does (step / 8 + the step and its halves selected by the code: the same samples),
 *  and the next step index x 64 (bits 15-0: the offset of its entries in bytes) */
static unsigned int                 __jo_audio_ima_table[89 * 16];

/** @brief A sample of the music in sound RAM */
# define JO_AUDIO_MUSIC_RING(SIDE)          ((volatile short *)(JO_SOUND_RAM + __jo_audio_music_sound_ram + (SIDE) * JO_AUDIO_MUSIC_SIDE_SIZE))
# define JO_AUDIO_MUSIC_SAMPLE(SIDE, INDEX) (JO_AUDIO_MUSIC_RING(SIDE)[(INDEX) & JO_AUDIO_MUSIC_RING_MASK])

static void                         jo_audio_ima_tables(void)
{
    unsigned int                    i;
    unsigned int                    n;
    int                             step;
    int                             diff;
    int                             next;

    if (__jo_audio_ima_table[88 * 16 + 15] != 0)
        return;
    for (JO_ZERO(i); i < 89; ++i)
        // (a code and the one with its sign: the last word of the table is the last one written)
        for (JO_ZERO(n); n < 8; ++n)
        {
            step = __jo_audio_ima_steps[i];
            diff = (step >> 3) + ((n & 4) ? step : 0) + ((n & 2) ? step >> 1 : 0) + ((n & 1) ? step >> 2 : 0);
            diff = JO_MIN(diff, 32767);     // (16 bits: the 6 highest steps reach 61436)
            next = JO_MAX(0, JO_MIN(88, (int)i + __jo_audio_ima_index[n]));
            __jo_audio_ima_table[i * 16 + n] = ((unsigned int)diff << 16) | (unsigned int)(next * 64);
            __jo_audio_ima_table[i * 16 + 8 + n] = ((unsigned int)-diff << 16) | (unsigned int)(next * 64);
        }
}

/** @brief Decode a code of IMA ADPCM
 *  @param CODE4 Code x 4 (bits 5-2, the other bits ignored)
 *  @param SAMPLE Last sample (updated)
 *  @param INDEX Step index x 64 (updated)
 */
# define JO_AUDIO_IMA_DECODE(CODE4, SAMPLE, INDEX) \
    do \
    { \
        unsigned int                _e = *(const unsigned int *)((const unsigned char *)__jo_audio_ima_table + (INDEX) + ((CODE4) & 0x3C)); \
        (INDEX) = _e & 0xFFFF; \
        (SAMPLE) += (short)(_e >> 16); \
        if ((SAMPLE) > 32767) \
            (SAMPLE) = 32767; \
        else if ((SAMPLE) < -32768) \
            (SAMPLE) = -32768; \
    } while (0)

/** @brief Write the samples decoded (__jo_audio_music_stage) in the rings of the sound RAM, after the samples written
 *  @remarks By 32 bits (the 16 bits writes on the B bus cost a sixth more) */
static void                         jo_audio_music_flush(void)
{
    volatile short                  *ring;
    volatile unsigned int           *ring32;
    const short                     *src;
    unsigned int                    count;
    unsigned int                    c;
    unsigned int                    i;
    unsigned int                    n;
    unsigned int                    w;

    if ((count = __jo_audio_music.staged) == 0)
        return;
    for (JO_ZERO(c); c < __jo_audio_music.channels; ++c)
    {
        ring = JO_AUDIO_MUSIC_RING(c);
        src = __jo_audio_music_stage[c];
        w = __jo_audio_music.written & JO_AUDIO_MUSIC_RING_MASK;
        // (the copy of the first sample of the ring after its end)
        i = (JO_AUDIO_MUSIC_RING_SAMPLES - w) & JO_AUDIO_MUSIC_RING_MASK;
        if (i < count)
            ring[JO_AUDIO_MUSIC_RING_SAMPLES] = src[i];
        JO_ZERO(i);
        while (i < count)
        {
            n = JO_MIN(count - i, JO_AUDIO_MUSIC_RING_SAMPLES - w);
            if (w & 1)
            {
                ring[w++] = src[i++];
                --n;
            }
            ring32 = (volatile unsigned int *)(ring + w);
            for (; n >= 2; n -= 2, i += 2, w += 2)
                *ring32++ = ((unsigned int)(unsigned short)src[i] << 16) | (unsigned short)src[i + 1];
            if (n != 0)
                ring[w++] = src[i++];
            w &= JO_AUDIO_MUSIC_RING_MASK;
        }
    }
    __jo_audio_music.written += count;
    JO_ZERO(__jo_audio_music.staged);
}

/** @brief The whole PCM samples (of all the channels) in some bytes: 1, 2 or 4 bytes each, no division */
static  __jo_force_inline unsigned int  jo_audio_music_pcm_frames(const unsigned int bytes)
{
    if (__jo_audio_music.frame_size == 4)
        return (bytes >> 2);
    return (__jo_audio_music.frame_size == 2 ? bytes >> 1 : bytes);
}

/** @brief Decode PCM samples of the buffer
 *  @param frames Samples of all the channels (in the buffer)
 */
static void                         jo_audio_music_decode_pcm(unsigned int frames)
{
    const unsigned char             *p;
    short                           *left;
    short                           *right;
    unsigned int                    position;
    unsigned int                    value;
    unsigned int                    n;
    unsigned int                    k;
    bool                            cut;

    while (frames != 0)
    {
        position = __jo_audio_music.out & JO_AUDIO_MUSIC_BUFFER_MASK;
        // (a sample is never cut by the end of the buffer, a multiple of 4: the data start at an even place. But the 4 bytes ones, below)
        n = JO_MIN(frames, JO_AUDIO_MUSIC_STAGE_SAMPLES - __jo_audio_music.staged);
        cut = __jo_audio_music.frame_size == 4 && (position & 3) != 0;
        if (!cut)
        {
            k = jo_audio_music_pcm_frames(JO_AUDIO_MUSIC_BUFFER_SIZE - position);
            n = JO_MIN(n, k);
        }
        p = __jo_audio_music.buffer + position;
        left = __jo_audio_music_stage[0] + __jo_audio_music.staged;
        right = __jo_audio_music_stage[1] + __jo_audio_music.staged;
        if (cut)
            // (a chunk of another size before the data, a LIST one for instance: each side read alone, the right one of the last sample of the buffer
            // is at its start)
            for (JO_ZERO(k); k < n; ++k)
            {
                left[k] = (short)__builtin_bswap16(*(const unsigned short *)(__jo_audio_music.buffer + position));
                position = (position + 2) & JO_AUDIO_MUSIC_BUFFER_MASK;
                right[k] = (short)__builtin_bswap16(*(const unsigned short *)(__jo_audio_music.buffer + position));
                position = (position + 2) & JO_AUDIO_MUSIC_BUFFER_MASK;
            }
        else if (__jo_audio_music.format == JoAudioMusicPcm16)
        {
            if (__jo_audio_music.channels == 2)
                // (a word per sample: the buffer and its samples are 4 bytes aligned)
                for (JO_ZERO(k); k < n; ++k, p += 4)
                {
                    value = *(const unsigned int *)p;
                    left[k] = (short)__builtin_bswap16((unsigned short)(value >> 16));
                    right[k] = (short)__builtin_bswap16((unsigned short)value);
                }
            else
                for (JO_ZERO(k); k < n; ++k, p += 2)
                    left[k] = (short)(p[0] | (p[1] << 8));
        }
        else if (__jo_audio_music.channels == 2)
            for (JO_ZERO(k); k < n; ++k, p += 2)
            {
                left[k] = (short)((p[0] - 128) << 8);
                right[k] = (short)((p[1] - 128) << 8);
            }
        else
            for (JO_ZERO(k); k < n; ++k, ++p)
                left[k] = (short)((p[0] - 128) << 8);
        __jo_audio_music.staged += n;
        __asm__ volatile ("" : : : "memory");
        __jo_audio_music.out += n * __jo_audio_music.frame_size;
        frames -= n;
        if (__jo_audio_music.staged == JO_AUDIO_MUSIC_STAGE_SAMPLES)
            jo_audio_music_flush();
    }
}

/** @brief The next block of IMA ADPCM of the buffer: where it is, or a copy when it goes on at the start of the buffer
 *  @param position Its place in the buffer
 */
static unsigned char                *jo_audio_music_get_block(const unsigned int position)
{
    const unsigned int              end = JO_AUDIO_MUSIC_BUFFER_SIZE - position;
    unsigned char                   *block;

    if (__jo_audio_music.block_align <= end)
        return (__jo_audio_music.buffer + position);
    block = (unsigned char *)__jo_audio_music_block;
    jo_memcpy(block, __jo_audio_music.buffer + position, end);
    jo_memcpy(block + end, __jo_audio_music.buffer, __jo_audio_music.block_align - end);
    return (block);
}

#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT

/** @brief The bytes of the IMA ADPCM blocks given to the 68000 */
static jo_audio_job_area            __jo_audio_music_jobs;

/** @brief IMA ADPCM samples of the buffer given to the 68000: it decodes them into the rings (the SH-2 only copies the
 *  compressed bytes: 4 times fewer writes on the B bus, no decoding)
 *  @param count Samples wanted (a few more: by 8 for a stereo file)
 *  @return Samples given (0: the next block isn't read yet, the 68000 is late or it doesn't run any more)
 *  @remarks Never waits for the 68000: called by the VBLANK interrupt. Waiting there, the game stopped until the 68000 was
 *  on time again, and the VBLANK-OUT interrupt came after the next VBLANK: the image shown was erased (see
 *  jo_vdp1_vblank_erase())
 */
static unsigned int                 jo_audio_music_post_ima(const unsigned int count)
{
    unsigned char                   *block;
    unsigned int                    posted;
    unsigned int                    position;
    unsigned int                    flags;
    unsigned int                    header;
    unsigned int                    codes;
    unsigned int                    bytes;

    JO_ZERO(posted);
    __jo_audio_music_jobs.start = __jo_audio_music_sound_ram + 2 * JO_AUDIO_MUSIC_SIDE_SIZE;
    __jo_audio_music_jobs.size = JO_AUDIO_MUSIC_JOB_AREA_SIZE;
    while (posted < count)
    {
        flags = JO_DRIVER_JOB_WAV | JO_DRIVER_JOB_STREAM(0) | (__jo_audio_music.channels == 2 ? JO_DRIVER_JOB_STEREO : 0);
        JO_ZERO(header);
        if (__jo_audio_music.ima_left == 0)
        {
            // The next block (its header decoded by the 68000)
            if (__jo_audio_music.in - __jo_audio_music.out < __jo_audio_music.block_align)
                break;
            position = __jo_audio_music.out & JO_AUDIO_MUSIC_BUFFER_MASK;
            block = jo_audio_music_get_block(position);
            __jo_audio_music.ima_data = block;
            __jo_audio_music.ima_left = __jo_audio_music.samples_per_block;
            flags |= JO_DRIVER_JOB_BLOCK_START;
            header = 4 * __jo_audio_music.channels;
        }
        // The codes (stereo: by 8, a group of 4 bytes per channel)
        codes = __jo_audio_music.ima_left - (header != 0 ? 1 : 0);
        if (__jo_audio_music.channels == 2)
        {
            codes = JO_MIN(codes, (count - posted + 7) & ~7U);
            bytes = codes;
        }
        else
        {
            codes = JO_MIN(codes, (count - posted + 1) & ~1U);
            bytes = (codes + 1) >> 1;
        }
        if (!jo_audio_job_has_room(&__jo_audio_music_jobs, header + bytes) && !jo_audio_driver_stuck())
        {
            // (the 68000 is late: the same samples at the next VBLANK, JO_AUDIO_MUSIC_AHEAD samples are ready)
            if (header != 0)
                JO_ZERO(__jo_audio_music.ima_left);
            break;
        }
        if (!jo_audio_job_post(&__jo_audio_music_jobs, flags, codes + (header != 0 ? 1 : 0), __jo_audio_music.ima_data,
                               header + bytes, __jo_audio_music_sound_ram, JO_AUDIO_MUSIC_RING_SAMPLES,
                               __jo_audio_music.written))
        {
            // (the driver stopped: the block from its start again, decoded by the SH-2 at the place of its first sample)
            __jo_audio_music.written -= __jo_audio_music.samples_per_block - __jo_audio_music.ima_left;
            JO_ZERO(__jo_audio_music.ima_left);
            break;
        }
        __jo_audio_music.ima_data += header + bytes;
        codes += header != 0 ? 1 : 0;
        __jo_audio_music.ima_left -= codes;
        __jo_audio_music.written += codes;
        posted += codes;
        if (__jo_audio_music.ima_left == 0)
        {
            __asm__ volatile ("" : : : "memory");
            __jo_audio_music.out += __jo_audio_music.block_align;
        }
    }
    return (posted);
}

#endif

/** @brief Decode IMA ADPCM samples of the buffer (a block in several calls: the decoding is shared by the VBLANKs)
 *  @param count Samples wanted (a few more: by 8 for a stereo file)
 *  @return Samples decoded (0: the next block isn't read yet)
 */
static unsigned int                 jo_audio_music_decode_ima(const unsigned int count)
{
    const unsigned char             *p;
    unsigned char                   *block;
    unsigned int                    decoded;
    unsigned int                    position;
    unsigned int                    value;
    unsigned int                    index;
    unsigned int                    c;
    unsigned int                    i;
    unsigned int                    n;
    int                             sample;
    short                           *dst;

    JO_ZERO(decoded);
    while (decoded < count)
    {
        if (__jo_audio_music.staged + 8 > JO_AUDIO_MUSIC_STAGE_SAMPLES)
            jo_audio_music_flush();
        if (__jo_audio_music.ima_left == 0)
        {
            // The next block: its header (the first sample and the step index of each channel)
            if (__jo_audio_music.in - __jo_audio_music.out < __jo_audio_music.block_align)
                break;
            position = __jo_audio_music.out & JO_AUDIO_MUSIC_BUFFER_MASK;
            block = jo_audio_music_get_block(position);
            for (JO_ZERO(c); c < __jo_audio_music.channels; ++c)
            {
                __jo_audio_music.ima_sample[c] = (short)(block[c * 4] | (block[c * 4 + 1] << 8));
                __jo_audio_music.ima_index[c] = (block[c * 4 + 2] > 88 ? 88 : block[c * 4 + 2]) * 64;
                __jo_audio_music_stage[c][__jo_audio_music.staged] = (short)__jo_audio_music.ima_sample[c];
            }
            ++__jo_audio_music.staged;
            ++decoded;
            __jo_audio_music.ima_data = block + 4 * __jo_audio_music.channels;
            __jo_audio_music.ima_left = __jo_audio_music.samples_per_block - 1;
            continue;
        }
        p = __jo_audio_music.ima_data;
        if (__jo_audio_music.channels == 1)
        {
            // 2 samples per byte, the low code first
            n = JO_MIN(__jo_audio_music.ima_left, JO_AUDIO_MUSIC_STAGE_SAMPLES - __jo_audio_music.staged) & ~1U;
            n = JO_MIN(n, (count - decoded + 1) & ~1U);
            sample = __jo_audio_music.ima_sample[0];
            index = __jo_audio_music.ima_index[0];
            dst = __jo_audio_music_stage[0] + __jo_audio_music.staged;
            for (i = n; i != 0; i -= 2, ++p)
            {
                value = *p;
                JO_AUDIO_IMA_DECODE(value << 2, sample, index);
                *dst++ = (short)sample;
                JO_AUDIO_IMA_DECODE(value >> 2, sample, index);
                *dst++ = (short)sample;
            }
            __jo_audio_music.ima_sample[0] = sample;
            __jo_audio_music.ima_index[0] = index;
        }
        else
        {
            // 8 samples of the left channel (4 bytes), then 8 of the right one; the last group can be cut
            n = JO_MIN(__jo_audio_music.ima_left, 8);
            for (JO_ZERO(c); c < 2; ++c, p += 4)
            {
                // (the codes x 4: the low code of each byte first)
                value = (unsigned int)p[0] << 2 | (unsigned int)p[1] << 10 | (unsigned int)p[2] << 18 | (unsigned int)p[3] << 26;
                sample = __jo_audio_music.ima_sample[c];
                index = __jo_audio_music.ima_index[c];
                dst = __jo_audio_music_stage[c] + __jo_audio_music.staged;
                for (JO_ZERO(i); i < 7; ++i, value >>= 4)
                {
                    JO_AUDIO_IMA_DECODE(value, sample, index);
                    dst[i] = (short)sample;
                }
                // (the last code: its 2 high bits were shifted out)
                JO_AUDIO_IMA_DECODE((unsigned int)p[3] >> 2, sample, index);
                dst[7] = (short)sample;
                __jo_audio_music.ima_sample[c] = sample;
                __jo_audio_music.ima_index[c] = index;
            }
        }
        __jo_audio_music.ima_data = p;
        __jo_audio_music.staged += n;
        decoded += n;
        __jo_audio_music.ima_left -= n;
        if (__jo_audio_music.ima_left == 0)
        {
            __asm__ volatile ("" : : : "memory");
            __jo_audio_music.out += __jo_audio_music.block_align;
        }
    }
    return (decoded);
}

/** @brief Silence in sound RAM up to a sample
 *  @param end Sample (total count)
 */
static void                         jo_audio_music_silence(const unsigned int end)
{
    unsigned int                    n;
    unsigned int                    c;
    unsigned int                    i;

    while ((int)(end - (__jo_audio_music.written + __jo_audio_music.staged)) > 0)
    {
        n = JO_MIN(end - (__jo_audio_music.written + __jo_audio_music.staged), JO_AUDIO_MUSIC_STAGE_SAMPLES - __jo_audio_music.staged);
        for (JO_ZERO(c); c < __jo_audio_music.channels; ++c)
            for (i = __jo_audio_music.staged; i < __jo_audio_music.staged + n; ++i)
                __jo_audio_music_stage[c][i] = 0;
        __jo_audio_music.staged += n;
        jo_audio_music_flush();
    }
}

/** @brief Decode the bytes read up to a sample in sound RAM
 *  @param limit Last sample (excluded, total count)
 *  @param quota Most samples decoded (the decoding of a block of the ring shared by the VBLANKs: a whole block of 4096
 *  samples at once took up to 1.4 frame in the VBLANK interrupt with an IMA ADPCM file)
 */
static void                         jo_audio_music_decode(const unsigned int limit, unsigned int quota)
{
    unsigned int                    want;
    unsigned int                    n;
    unsigned int                    safe;

    while ((int)(limit - (__jo_audio_music.written + __jo_audio_music.staged)) > 0 && quota != 0)
    {
        want = JO_MIN(limit - (__jo_audio_music.written + __jo_audio_music.staged), quota);
        if (__jo_audio_music.format == JoAudioMusicImaAdpcm)
        {
#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
            // (the 68000 decodes them, the samples staged by the SH-2 before are written first: at their place)
            jo_audio_music_flush();
            if (jo_audio_ima_on_68k(__jo_audio_music.rate, __jo_audio_music.channels))
                n = jo_audio_music_post_ima(want);
            else
#endif
            n = jo_audio_music_decode_ima(want);
        }
        else
        {
            n = jo_audio_music_pcm_frames(__jo_audio_music.in - __jo_audio_music.out);
            n = JO_MIN(want, n);
            jo_audio_music_decode_pcm(n);
        }
        if (n == 0)
            break;
        quota -= n > quota ? quota : n;
    }
    jo_audio_music_flush();
    if ((int)(limit - __jo_audio_music.written) <= 0)
        return;
    // (the samples the SCSP plays soon: written, or silence)
    safe = __jo_audio_music.played_blocks * JO_AUDIO_MUSIC_BLOCK_SAMPLES + JO_AUDIO_MUSIC_BLOCK_SAMPLES * 2;
    if (quota == 0 && (int)(safe - __jo_audio_music.written) <= 0)
        return;
    if (__jo_audio_music.end_of_data && __jo_audio_music.ima_left == 0 &&
        __jo_audio_music.in - __jo_audio_music.out < __jo_audio_music.block_align)
    {
        if (__jo_audio_music.end_written == 0)
            __jo_audio_music.end_written = __jo_audio_music.written;
        jo_audio_music_silence(__jo_audio_music.written + JO_MIN(limit - __jo_audio_music.written, quota));
        return;
    }
    if ((int)(safe - __jo_audio_music.written) > 0)
    {
        ++__jo_audio_music.underruns;
        jo_audio_music_silence(safe);
    }
}

static void                         jo_audio_music_key_off(void)
{
    jo_audio_key_off(JO_AUDIO_MUSIC_LEFT_SLOT);
    jo_audio_key_off(JO_AUDIO_MUSIC_RIGHT_SLOT);
    jo_audio_flush();
}

static void                         jo_audio_music_key_on(void)
{
    unsigned short                  pitch;

#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
    // (the first samples decoded by the 68000 before they play)
    if (__jo_audio_driver_running)
        jo_audio_jobs_wait();
#endif
    pitch = __jo_scsp_pitch(__jo_audio_music.rate);
    if (__jo_audio_music.channels == 1)
        jo_audio_key_on(JO_AUDIO_MUSIC_LEFT_SLOT, __jo_audio_music_sound_ram, JO_AUDIO_MUSIC_RING_SAMPLES, false, pitch,
                        __jo_audio_music.volume, JO_SCSP_PAN_CENTER, true, 0);
    else
    {
        jo_audio_key_on(JO_AUDIO_MUSIC_LEFT_SLOT, __jo_audio_music_sound_ram, JO_AUDIO_MUSIC_RING_SAMPLES, false, pitch,
                        __jo_audio_music.volume, JO_SCSP_PAN_LEFT, true, 0);
        jo_audio_key_on(JO_AUDIO_MUSIC_RIGHT_SLOT, __jo_audio_music_sound_ram + JO_AUDIO_MUSIC_SIDE_SIZE,
                        JO_AUDIO_MUSIC_RING_SAMPLES, false, pitch, __jo_audio_music.volume, JO_SCSP_PAN_RIGHT, true, 0);
    }
    jo_audio_flush();
    JO_ZERO(__jo_audio_music.played_blocks);
    JO_ZERO(__jo_audio_music.block);
    __jo_audio_music.block_vblank = __jo_core_vblank_count;
}

/** @brief The samples of the music at each VBLANK (interrupt) */
static void                         jo_audio_music_vblank(void)
{
    unsigned int                    block;
    unsigned int                    played;

    if (!__jo_audio_music.playing || __jo_audio_music.paused || __jo_audio_music.ended)
        return;
    JO_SCSP_COMMON(JO_SCSP_COMMON_MONITOR) = JO_SCSP_MONITOR_SLOT(JO_AUDIO_MUSIC_LEFT_SLOT);
    JO_SOUND_MONITOR();
    block = JO_SCSP_MONITOR_BLOCK(JO_SCSP_COMMON(JO_SCSP_COMMON_MONITOR)) & 3;
    if (block != __jo_audio_music.block)
    {
        __jo_audio_music.played_blocks += (block - __jo_audio_music.block) & 3;
        __jo_audio_music.block = block;
        __jo_audio_music.block_vblank = __jo_core_vblank_count;
    }
    if (__jo_audio_music.end_written != 0 &&
        (int)(__jo_audio_music.played_blocks * JO_AUDIO_MUSIC_BLOCK_SAMPLES - __jo_audio_music.end_written) >= 0)
    {
        __jo_audio_music.ended = true;
        return;
    }
    // The samples played: at least the frames since the block was seen (the SCSP tells only the block): the samples
    // decoded follow the samples played at each frame (by the block, 4096 samples at once, the quota was too short to catch
    // up a block: underruns)
    played = (__jo_core_vblank_count - __jo_audio_music.block_vblank) * __jo_audio_music.frame_samples;
    played = __jo_audio_music.played_blocks * JO_AUDIO_MUSIC_BLOCK_SAMPLES + JO_MIN(played, JO_AUDIO_MUSIC_BLOCK_SAMPLES - 1);
    jo_audio_music_decode(played + JO_AUDIO_MUSIC_AHEAD, __jo_audio_music.quota);
}

/** @brief Put the sectors of the file in the buffer
 *  @param urgent Wait for the drive until the buffer is three quarters full (a file is loaded: the drive goes back to it after)
 */
/** @brief A read of jo_audio_music_fill() got no sector
 *  @param urgent The read is urgent (it waits for the sectors)
 *  @param waited VBLANK of the start of the wait
 *  @return true if it waits again
 */
static bool                         jo_audio_music_keep_waiting(const bool urgent, const unsigned int waited)
{
    if (!urgent)
        return (false);
    if (jo_core_get_vblank_count() - waited <= JO_AUDIO_MUSIC_URGENT_VBLANKS)
        return (true);
    __jo_audio_music.urgent_failed = true;
    __jo_audio_music.urgent_vblank = jo_core_get_vblank_count();
    return (false);
}

static void                         jo_audio_music_fill(const bool urgent)
{
    unsigned int                    sector;
    unsigned int                    last_sector;
    unsigned int                    free;
    unsigned int                    from;
    unsigned int                    to;
    unsigned int                    position;
    unsigned int                    waited;
    unsigned int                    count;
    unsigned char                   *src;
    int                             n;

    waited = jo_core_get_vblank_count();
    for (;;)
    {
        // (the start of the file read before its header: not played again from the start of its samples yet)
        if (__jo_audio_music.starting && __jo_audio_music.cursor >= __jo_audio_music.data_end)
            return;
        if (__jo_audio_music.cursor >= __jo_audio_music.data_end)
        {
            if (!__jo_audio_music.loop)
            {
                __jo_audio_music.end_of_data = true;
                return;
            }
            __jo_audio_music.cursor = __jo_audio_music.data_start;
        }
        free = JO_AUDIO_MUSIC_BUFFER_SIZE - (__jo_audio_music.in - __jo_audio_music.out);
        if (free < JO_AUDIO_MUSIC_SECTOR_SIZE || (urgent && free < JO_AUDIO_MUSIC_BUFFER_SIZE / 4))
            return;
        sector = __jo_audio_music.cursor / JO_AUDIO_MUSIC_SECTOR_SIZE;
        if (!__jo_fs_stream_is_reading() || sector != __jo_audio_music.reading_sector)
        {
            if (!urgent && free < JO_AUDIO_MUSIC_BUFFER_SIZE / 2)
                return;
            last_sector = (__jo_audio_music.data_end + JO_AUDIO_MUSIC_SECTOR_SIZE - 1) / JO_AUDIO_MUSIC_SECTOR_SIZE;
            if (last_sector > sector + free / JO_AUDIO_MUSIC_SECTOR_SIZE)
                last_sector = sector + free / JO_AUDIO_MUSIC_SECTOR_SIZE;
            if (__jo_fs_stream_read(__jo_audio_music.fad + sector, last_sector - sector) < 0)
                return;
            __jo_audio_music.reading_sector = sector;
        }
        from = __jo_audio_music.cursor - sector * JO_AUDIO_MUSIC_SECTOR_SIZE;
        position = __jo_audio_music.in & JO_AUDIO_MUSIC_BUFFER_MASK;
        // Whole sectors of the samples: read in the buffer (no copy; several sectors by command of the drive)
        count = JO_MIN(free, JO_AUDIO_MUSIC_BUFFER_SIZE - position) / JO_AUDIO_MUSIC_SECTOR_SIZE;
        count = JO_MIN(count, (__jo_audio_music.data_end - __jo_audio_music.cursor) / JO_AUDIO_MUSIC_SECTOR_SIZE);
        if (from == 0 && (position & 3) == 0 && count != 0)
        {
            if ((n = __jo_fs_stream_take(__jo_audio_music.buffer + position, (int)count)) <= 0)
            {
                if (!jo_audio_music_keep_waiting(urgent, waited))
                    return;
                continue;
            }
            waited = jo_core_get_vblank_count();
            __asm__ volatile ("" : : : "memory");
            __jo_audio_music.in += (unsigned int)n * JO_AUDIO_MUSIC_SECTOR_SIZE;
            __jo_audio_music.cursor += (unsigned int)n * JO_AUDIO_MUSIC_SECTOR_SIZE;
            __jo_audio_music.reading_sector = sector + (unsigned int)n;
            continue;
        }
        if ((n = __jo_fs_stream_take(__jo_audio_music_sector, 1)) <= 0)
        {
            if (!jo_audio_music_keep_waiting(urgent, waited))
                return;
            continue;
        }
        waited = jo_core_get_vblank_count();
        to = __jo_audio_music.data_end - sector * JO_AUDIO_MUSIC_SECTOR_SIZE;
        if (to > JO_AUDIO_MUSIC_SECTOR_SIZE)
            to = JO_AUDIO_MUSIC_SECTOR_SIZE;
        src = (unsigned char *)__jo_audio_music_sector + from;
        position = __jo_audio_music.in & JO_AUDIO_MUSIC_BUFFER_MASK;
        if (position + (to - from) <= JO_AUDIO_MUSIC_BUFFER_SIZE)
            jo_memcpy(__jo_audio_music.buffer + position, src, to - from);
        else
        {
            jo_memcpy(__jo_audio_music.buffer + position, src, JO_AUDIO_MUSIC_BUFFER_SIZE - position);
            jo_memcpy(__jo_audio_music.buffer, src + JO_AUDIO_MUSIC_BUFFER_SIZE - position, to - from - (JO_AUDIO_MUSIC_BUFFER_SIZE - position));
        }
        __asm__ volatile ("" : : : "memory");
        __jo_audio_music.in += to - from;
        __jo_audio_music.cursor = sector * JO_AUDIO_MUSIC_SECTOR_SIZE + to;
        __jo_audio_music.reading_sector = sector + 1;
    }
}

/** @brief The music has its buffer: it plays (or is paused) */
static bool                         jo_audio_music_has_buffer(void)
{
    return (__jo_audio_music.buffer != JO_NULL);
}

static bool                         jo_audio_music_header(const unsigned char * const header, const unsigned int size);

/** @brief The header of the file at the start of the buffer: the place of its samples
 *  @return false if it can't be played (the music is stopped)
 */
static bool                         jo_audio_music_read_header(void)
{
    JO_ZERO(__jo_audio_music.data_start);
    JO_ZERO(__jo_audio_music.data_end);
    if (!jo_audio_music_header(__jo_audio_music.buffer, JO_MIN(__jo_audio_music.in, JO_AUDIO_MUSIC_SECTOR_SIZE)))
    {
#ifdef JO_DEBUG
        jo_core_error("%s: not a PCM or IMA ADPCM WAV file", __jo_audio_music.filename);
#endif
        return (false);
    }
    if (__jo_audio_music.data_end > __jo_audio_music.file_size)
        __jo_audio_music.data_end = __jo_audio_music.file_size -
                                    (__jo_audio_music.file_size - __jo_audio_music.data_start) % __jo_audio_music.block_align;
    // (a file cut before its first whole block of samples: nothing to play, its reads were started again at each frame)
    if (__jo_audio_music.data_end <= __jo_audio_music.data_start)
    {
#ifdef JO_DEBUG
        jo_core_error("%s: no samples", __jo_audio_music.filename);
#endif
        return (false);
    }
    // (the buffer holds the file from its start: the samples from data_start; what was read after them is dropped)
    __jo_audio_music.out = __jo_audio_music.data_start;
    if (__jo_audio_music.cursor > __jo_audio_music.data_end)
    {
        __jo_audio_music.in -= __jo_audio_music.cursor - __jo_audio_music.data_end;
        __jo_audio_music.cursor = __jo_audio_music.data_end;
    }
    return (true);
}

/** @brief The start of the music, a little at each frame (the game goes on while the drive seeks and reads): the header
 *  of the file, then the buffer half full, then the samples of the start decoded and the music played */
static void                         jo_audio_music_start(void)
{
    jo_audio_music_fill(false);
    if (__jo_audio_music.data_start == 0)
    {
        if (__jo_audio_music.in < JO_AUDIO_MUSIC_SECTOR_SIZE && __jo_audio_music.in < __jo_audio_music.file_size)
            return;
        if (!jo_audio_music_read_header())
        {
            if (++__jo_audio_music.header_tries >= JO_AUDIO_MUSIC_HEADER_TRIES)
            {
                jo_audio_stop_music();
                return;
            }
            __jo_fs_stream_stop();
            JO_ZERO(__jo_audio_music.cursor);
            JO_ZERO(__jo_audio_music.in);
            JO_ZERO(__jo_audio_music.out);
            __jo_audio_music.reading_sector = 0xFFFFFFFF;
            return;
        }
    }
    if (__jo_audio_music.paused ||
        (!__jo_audio_music.priming && __jo_audio_music.in - __jo_audio_music.out < JO_AUDIO_MUSIC_BUFFER_SIZE / 2 &&
         __jo_audio_music.cursor < __jo_audio_music.data_end))
        return;
    if (!__jo_audio_music.priming)
    {
        __jo_audio_music.priming = true;
        // (twice the samples played per frame, by 8: the decoding catches up a late start in a few frames)
        __jo_audio_music.frame_samples = __jo_audio_music.rate / jo_core_get_refresh_rate();
        __jo_audio_music.quota = (2 * __jo_audio_music.frame_samples + 8) & ~7U;
        jo_audio_ima_tables();
        JO_ZERO(__jo_audio_music.played_blocks);
    }
#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
    // The first samples decoded by the 68000 a part at each frame, the music played once they are all done (given at once,
    // the SH-2 waited for them: 22 frames for IMA ADPCM at 22050 Hz in stereo)
    if (__jo_audio_music.format == JoAudioMusicImaAdpcm && jo_audio_ima_on_68k(__jo_audio_music.rate, __jo_audio_music.channels))
    {
        if (__jo_audio_music.written < JO_AUDIO_MUSIC_PRIME_SAMPLES)
        {
            jo_audio_music_post_ima(JO_MIN(JO_AUDIO_MUSIC_PRIME_SAMPLES - __jo_audio_music.written, JO_AUDIO_MUSIC_PRIME_STEP));
            return;
        }
        if (jo_audio_jobs_pending() != 0 && !jo_audio_driver_stuck())
            return;
    }
    else
#endif
    jo_audio_music_decode(JO_AUDIO_MUSIC_AHEAD, JO_AUDIO_MUSIC_NO_QUOTA);
    __jo_audio_music.starting = false;
    __jo_audio_music.priming = false;
    jo_audio_music_key_on();
    __jo_audio_music.playing = true;
}

/** @brief The reads of the music at each frame */
static void                         jo_audio_music_update(void)
{
    if (__jo_audio_music.ended)
        jo_audio_stop_music();
    else if (__jo_audio_music.starting)
        jo_audio_music_start();
    else if (__jo_audio_music.playing && !__jo_audio_music.end_of_data)
        jo_audio_music_fill(false);
}

/** @brief The reads of the music while a file is loaded: only when its buffer is below a quarter */
static void                         jo_audio_music_service(void)
{
    if (__jo_audio_music.urgent_failed)
    {
        if (jo_core_get_vblank_count() - __jo_audio_music.urgent_vblank <= JO_AUDIO_MUSIC_URGENT_BACKOFF)
            return;
        __jo_audio_music.urgent_failed = false;
    }
    if (__jo_audio_music.playing && !__jo_audio_music.paused && !__jo_audio_music.end_of_data &&
        __jo_audio_music.in - __jo_audio_music.out < JO_AUDIO_MUSIC_BUFFER_SIZE / 4)
        jo_audio_music_fill(true);
}

/** @brief Read the header of a WAV file: the format, the place of the samples
 *  @return true if the format can be played
 */
static bool                         jo_audio_music_header(const unsigned char * const header, const unsigned int size)
{
    const unsigned char             *p;
    const unsigned char             *end;
    unsigned int                    format;
    unsigned int                    bits;
    unsigned int                    chunk;

    if (size < 12 || header[0] != 'R' || header[1] != 'I' || header[8] != 'W' || header[9] != 'A')
        return (false);
    JO_ZERO(format);
    JO_ZERO(bits);
    end = header + size;
    for (p = header + 12; p + 8 <= end; p += 8 + ((chunk + 1) & ~1U))
    {
        chunk = jo_audio_wav_value(p + 4, 4);
        if (p[0] == 'f' && p[1] == 'm' && p[2] == 't' && p + 24 <= end)
        {
            format = jo_audio_wav_format(p, end);
            __jo_audio_music.channels = jo_audio_wav_value(p + 10, 2);
            __jo_audio_music.rate = jo_audio_wav_value(p + 12, 4);
            __jo_audio_music.block_align = jo_audio_wav_value(p + 20, 2);
            bits = jo_audio_wav_value(p + 22, 2);
        }
        else if (p[0] == 'd' && p[1] == 'a' && p[2] == 't' && p[3] == 'a')
        {
            __jo_audio_music.data_start = (unsigned int)(p + 8 - header);
            // (a size of 0xFFFFFFFF: to the end of the file, see jo_audio_play_music())
            __jo_audio_music.data_end = chunk > 0xFFFFFFFFu - __jo_audio_music.data_start ? 0xFFFFFFFFu :
                                        __jo_audio_music.data_start + chunk;
            break;
        }
        // (a chunk after the end of the header read: the end, not a pointer wrapped around)
        if (chunk > (unsigned int)(end - p) - 8)
            break;
    }
    if (__jo_audio_music.data_end == 0 || (__jo_audio_music.channels != 1 && __jo_audio_music.channels != 2) ||
        __jo_audio_music.rate == 0 || __jo_audio_music.rate > 2 * JO_SCSP_BASE_SAMPLING_RATE)
        return (false);
    if (format == 1 && (bits == 8 || bits == 16))
    {
        __jo_audio_music.format = bits == 8 ? JoAudioMusicPcm8 : JoAudioMusicPcm16;
        __jo_audio_music.block_align = __jo_audio_music.channels * (bits >> 3);
        __jo_audio_music.frame_size = __jo_audio_music.block_align;
    }
    // (stereo: groups of 8 bytes, 4 of each channel, after the header of the block: another size, the last group was read
    // past the block)
    else if (format == 0x11 && bits == 4 && __jo_audio_music.block_align > 4 * __jo_audio_music.channels &&
             __jo_audio_music.block_align <= JO_AUDIO_MUSIC_MAX_BLOCK &&
             (__jo_audio_music.block_align & (4 * __jo_audio_music.channels - 1)) == 0)
    {
        __jo_audio_music.format = JoAudioMusicImaAdpcm;
        __jo_audio_music.samples_per_block = (__jo_audio_music.block_align - 4 * __jo_audio_music.channels) * 2 / __jo_audio_music.channels + 1;
    }
    else
        return (false);
    __jo_audio_music.data_end -= (__jo_audio_music.data_end - __jo_audio_music.data_start) % __jo_audio_music.block_align;
    return (__jo_audio_music.data_end > __jo_audio_music.data_start);
}

bool                                jo_audio_play_music(const char * const filename, const bool loop)
{
    void                            *handle;
    int                             file_id;

#ifdef JO_DEBUG
    if (filename == JO_NULL)
    {
        jo_core_error("filename is null");
        return (false);
    }
#endif
    jo_audio_stop_music();
    jo_audio_stream_close();
    if ((file_id = __jo_fs_get_file_id(filename)) < 0 || (handle = __jo_fs_open(file_id)) == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("%s: file not found", filename);
#endif
        return (false);
    }
    __jo_audio_music.fad = __jo_fs_get_fad(handle);
    __jo_audio_music.file_size = (unsigned int)__jo_fs_get_file_size(handle);
    __jo_fs_close(handle);
    if (__jo_audio_music.file_size == 0)
    {
#ifdef JO_DEBUG
        jo_core_error("%s: no samples", filename);
#endif
        return (false);
    }
    if (__jo_audio_music_sound_ram == 0 &&
        (__jo_audio_music_sound_ram = jo_audio_reserve_sound_ram(JO_AUDIO_MUSIC_SOUND_RAM_SIZE)) == 0)
        return (false);
    if ((__jo_audio_music.buffer = (unsigned char *)jo_malloc(JO_AUDIO_MUSIC_BUFFER_SIZE)) == JO_NULL)
        return (false);
    __jo_audio_music.filename = filename;
    __jo_audio_music.loop = loop;
    __jo_audio_music.paused = false;
    __jo_audio_music.ended = false;
    __jo_audio_music.end_of_data = false;
    __jo_audio_music.playing = false;
    // (the file read from its start: its header first, see jo_audio_music_start())
    __jo_audio_music.starting = true;
    __jo_audio_music.priming = false;
    JO_ZERO(__jo_audio_music.header_tries);
    JO_ZERO(__jo_audio_music.data_start);
    __jo_audio_music.data_end = __jo_audio_music.file_size;
    JO_ZERO(__jo_audio_music.cursor);
    __jo_audio_music.reading_sector = 0xFFFFFFFF;
    JO_ZERO(__jo_audio_music.in);
    JO_ZERO(__jo_audio_music.out);
    JO_ZERO(__jo_audio_music.written);
    JO_ZERO(__jo_audio_music.end_written);
    JO_ZERO(__jo_audio_music.underruns);
    JO_ZERO(__jo_audio_music.staged);
    JO_ZERO(__jo_audio_music.ima_left);
    __jo_fs_stream_service = jo_audio_music_service;
    __jo_core_music_update = jo_audio_music_update;
    __jo_core_music_vblank = jo_audio_music_vblank;
    jo_audio_music_fill(false);
    return (true);
}

void                                jo_audio_stop_music(void)
{
    __jo_core_music_vblank = JO_NULL;
    __jo_core_music_update = JO_NULL;
    __jo_fs_stream_service = JO_NULL;
    if (__jo_audio_music.buffer == JO_NULL)
        return;
    __jo_audio_music.starting = false;
    __jo_audio_music.priming = false;
    __jo_audio_music.playing = false;
    jo_audio_music_key_off();
#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
    // (the samples of the music decoded by the 68000 now: none written in the ring after, over the next sounds)
    if (__jo_audio_driver_running)
        jo_audio_jobs_wait();
#endif
    __jo_fs_stream_stop();
    jo_free(__jo_audio_music.buffer);
    __jo_audio_music.buffer = JO_NULL;
}

void                                jo_audio_pause_music(void)
{
    // (paused before it starts: it waits, its file read)
    if (__jo_audio_music.starting)
    {
        __jo_audio_music.paused = true;
        return;
    }
    if (!__jo_audio_music.playing || __jo_audio_music.paused || __jo_audio_music.ended)
        return;
    __jo_audio_music.paused = true;
    jo_audio_music_key_off();
}

void                                jo_audio_resume_music(void)
{
    unsigned int                    start;
    unsigned int                    count;
    unsigned int                    i;
    unsigned int                    c;
    short                           *copy;

    if (__jo_audio_music.starting)
    {
        __jo_audio_music.paused = false;
        return;
    }
    if (!__jo_audio_music.playing || !__jo_audio_music.paused)
        return;
#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
    // (the samples decoded by the 68000 in the ring before they are moved)
    if (__jo_audio_driver_running)
        jo_audio_jobs_wait();
#endif
    start = __jo_audio_music.played_blocks * JO_AUDIO_MUSIC_BLOCK_SAMPLES;
    count = __jo_audio_music.written - start;
    if ((copy = (short *)jo_malloc(count * 2 + 4)) != JO_NULL)
    {
        for (JO_ZERO(c); c < __jo_audio_music.channels; ++c)
        {
            for (JO_ZERO(i); i < count; ++i)
                copy[i] = JO_AUDIO_MUSIC_SAMPLE(c, start + i);
            for (JO_ZERO(i); i < count; ++i)
                JO_AUDIO_MUSIC_SAMPLE(c, i) = copy[i];
            // (the copy of the first sample after the ring)
            if (count != 0)
                JO_AUDIO_MUSIC_RING(c)[JO_AUDIO_MUSIC_RING_SAMPLES] = copy[0];
        }
        jo_free(copy);
    }
    else
        JO_ZERO(count);
    if (__jo_audio_music.end_written != 0)
        __jo_audio_music.end_written = __jo_audio_music.end_written > start ? __jo_audio_music.end_written - start : 1;
    __jo_audio_music.written = count;
    // (the samples kept are at the start of the ring again: the blocks played count from 0, as jo_audio_music_key_on()
    // will set them, before the decoding (with the count of the pause, the decoding wrote silence for a long time)
    JO_ZERO(__jo_audio_music.played_blocks);
    jo_audio_music_decode(JO_AUDIO_MUSIC_AHEAD, JO_AUDIO_MUSIC_NO_QUOTA);
    jo_audio_music_key_on();
    __jo_audio_music.paused = false;
}

bool                                jo_audio_is_music_playing(void)
{
    return ((__jo_audio_music.playing || __jo_audio_music.starting) && !__jo_audio_music.ended);
}

bool                                jo_audio_is_music_paused(void)
{
    return ((__jo_audio_music.playing || __jo_audio_music.starting) && __jo_audio_music.paused);
}

void                                jo_audio_set_music_volume(const unsigned char volume)
{
    __jo_audio_music.volume = volume > JO_MAX_AUDIO_VOLUME ? JO_MAX_AUDIO_VOLUME : volume;
    if (!__jo_audio_music.playing)
        return;
    jo_audio_slot_write(JO_AUDIO_MUSIC_LEFT_SLOT, JO_SCSP_SLOT_TOTAL_LEVEL, (unsigned short)JO_SCSP_TOTAL_LEVEL(__jo_audio_music.volume));
    jo_audio_slot_write(JO_AUDIO_MUSIC_RIGHT_SLOT, JO_SCSP_SLOT_TOTAL_LEVEL, (unsigned short)JO_SCSP_TOTAL_LEVEL(__jo_audio_music.volume));
}

unsigned int                        jo_audio_get_music_underruns(void)
{
    return (__jo_audio_music.underruns);
}

/*
** Streams: samples given by the game at its pace (a video, voices, sounds made by the game)
*/

/** @brief A block of the ring of a stream (the SCSP tells the block it plays: 4 bits) */
# define JO_AUDIO_STREAM_BLOCK_SAMPLES      (4096)
/** @brief The compressed bytes of a stream given to the 68000 (IMA ADPCM) */
# define JO_AUDIO_STREAM_JOB_AREA_SIZE      (8192)
/** @brief Fewest blocks in the ring (one block: the block played never changes) */
# define JO_AUDIO_STREAM_MIN_BLOCKS         (2)
/** @brief Most blocks in the ring (the SCSP tells the block it plays on 4 bits) */
# define JO_AUDIO_STREAM_MAX_BLOCKS         (16)
/** @brief Samples decoded by the SH-2 before they are written in the sound RAM (IMA ADPCM without the driver) */
# define JO_AUDIO_STREAM_STAGE_SAMPLES      (256)

static struct
{
    bool                            open;
    bool                            playing;
    jo_audio_stream_format          format;
    unsigned int                    channels;
    unsigned int                    rate;
    unsigned int                    ring_samples;
    unsigned int                    side_size;      // Bytes of a channel: its ring, a copy of its first sample, 2 bytes
    unsigned int                    sound_ram;      // Its place in the sound RAM (0: none)
    unsigned int                    resident_start; // The start of the resident sounds before the stream took its place
    unsigned int                    written;        // Samples per channel written since the open
    unsigned int                    played_blocks;
    unsigned int                    block;
    unsigned int                    block_vblank;
    unsigned int                    frame_samples;
    unsigned char                   volume;
#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
    jo_audio_job_area               jobs;
#endif
}                                   __jo_audio_stream = { .volume = JO_DEFAULT_AUDIO_VOLUME };

static short                        __jo_audio_stream_stage[JO_AUDIO_STREAM_STAGE_SAMPLES] __attribute__((aligned(4)));

/** @brief Write samples in the ring of a channel of the stream, at a place (the ring wraps; by 32 bits)
 *  @param channel Channel
 *  @param src Samples
 *  @param count Sample count (the ring samples at most)
 *  @param place Place of the first one (total count)
 */
static void                         jo_audio_stream_put(const unsigned int channel, const short *src, unsigned int count,
                                                        const unsigned int place)
{
    volatile short                  *ring;
    volatile unsigned int           *ring32;
    unsigned int                    mask;
    unsigned int                    w;
    unsigned int                    n;

    ring = (volatile short *)(JO_SOUND_RAM + __jo_audio_stream.sound_ram + channel * __jo_audio_stream.side_size);
    mask = __jo_audio_stream.ring_samples - 1;
    w = place & mask;
    // (the copy of the first sample of the ring after its end: the SCSP interpolates the last sample with it)
    n = (__jo_audio_stream.ring_samples - w) & mask;
    if (n < count)
        ring[__jo_audio_stream.ring_samples] = src[n];
    while (count != 0)
    {
        n = JO_MIN(count, __jo_audio_stream.ring_samples - w);
        count -= n;
        if ((w & 1) && n != 0)
        {
            ring[w++] = *src++;
            --n;
        }
        ring32 = (volatile unsigned int *)(ring + w);
        if (((unsigned int)src & 3) == 0)
            for (; n >= 2; n -= 2, src += 2, w += 2)
                *ring32++ = *(const unsigned int *)src;
        else
            for (; n >= 2; n -= 2, src += 2, w += 2)
                *ring32++ = ((unsigned int)(unsigned short)src[0] << 16) | (unsigned short)src[1];
        if (n != 0)
            ring[w++] = *src++;
        w &= mask;
    }
}

/* Widen PCM8 into the sound RAM ring without a PCM16 staging buffer. */
static void                         jo_audio_stream_put_pcm8(const unsigned int channel, const unsigned char *src,
                                                             unsigned int count, const unsigned int place)
{
    volatile unsigned short        *ring;
    volatile unsigned int          *words;
    unsigned int                    w;
    unsigned int                    n;
    unsigned int                    pairs;
    unsigned int                    high;

    ring = (volatile unsigned short *)(JO_SOUND_RAM + __jo_audio_stream.sound_ram + channel * __jo_audio_stream.side_size);
    w = place & (__jo_audio_stream.ring_samples - 1);
    n = (__jo_audio_stream.ring_samples - w) & (__jo_audio_stream.ring_samples - 1);
    if (n < count)
        ring[__jo_audio_stream.ring_samples] = (unsigned short)(src[n] << 8);
    while (count != 0)
    {
        n = JO_MIN(count, __jo_audio_stream.ring_samples - w);
        count -= n;
        if (w & 1)
        {
            ring[w++] = (unsigned short)(*src++ << 8);
            --n;
        }
        words = (volatile unsigned int *)(ring + w);
        for (pairs = n >> 1; pairs != 0; --pairs)
        {
            high = (unsigned int)*src++ << 24;
            *words++ = high | ((unsigned int)*src++ << 8);
        }
        if (n & 1)
            *(volatile unsigned short *)words = (unsigned short)(*src++ << 8);
        w = 0;
    }
}

/** @brief The block played (the SCSP monitor), at each VBLANK (interrupt) */
static void                         jo_audio_stream_vblank(void)
{
    unsigned int                    block;
    unsigned int                    blocks;

    if (!__jo_audio_stream.playing)
        return;
    JO_SCSP_COMMON(JO_SCSP_COMMON_MONITOR) = JO_SCSP_MONITOR_SLOT(JO_AUDIO_MUSIC_LEFT_SLOT);
    JO_SOUND_MONITOR();
    blocks = __jo_audio_stream.ring_samples / JO_AUDIO_STREAM_BLOCK_SAMPLES;
    block = JO_SCSP_MONITOR_BLOCK(JO_SCSP_COMMON(JO_SCSP_COMMON_MONITOR)) & (blocks - 1);
    if (block == __jo_audio_stream.block)
        return;
    __jo_audio_stream.played_blocks += (block - __jo_audio_stream.block) & (blocks - 1);
    __jo_audio_stream.block = block;
    __jo_audio_stream.block_vblank = __jo_core_vblank_count;
}

/** @brief The place of the stream in the sound RAM (0: none) */
static unsigned int                 __jo_audio_stream_sound_ram(void)
{
    return (__jo_audio_stream.sound_ram);
}

/** @brief The start of the resident sounds given back when the stream closes (jo_audio_free_resident())
 *  @param resident_start Start
 */
static void                         __jo_audio_stream_keep_place(const unsigned int resident_start)
{
    __jo_audio_stream.resident_start = resident_start;
}

void                                jo_audio_stream_close(void)
{
    if (!__jo_audio_stream.open)
        return;
    if (__jo_audio_stream.playing)
    {
        jo_audio_key_off(JO_AUDIO_MUSIC_LEFT_SLOT);
        jo_audio_key_off(JO_AUDIO_MUSIC_RIGHT_SLOT);
        jo_audio_flush();
    }
#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
    if (__jo_audio_driver_running)
        jo_audio_jobs_wait();
#endif
    __jo_audio_stream.playing = false;
    __jo_audio_stream.open = false;
    if (__jo_core_music_vblank == jo_audio_stream_vblank)
        __jo_core_music_vblank = JO_NULL;
    // (its place given back if nothing was put before it since)
    if (__jo_audio_resident_start == __jo_audio_stream.sound_ram)
        __jo_audio_resident_start = __jo_audio_stream.resident_start;
    JO_ZERO(__jo_audio_stream.sound_ram);
}

bool                                jo_audio_stream_open(const jo_audio_stream_format format, const int channels,
                                                         const int rate, const int ring_samples)
{
    unsigned int                    size;
    unsigned int                    i;

    if (channels < 1 || channels > 2 || rate < 4000 || rate > 88200 ||
        ring_samples < JO_AUDIO_STREAM_MIN_BLOCKS * JO_AUDIO_STREAM_BLOCK_SAMPLES ||
        ring_samples > JO_AUDIO_STREAM_MAX_BLOCKS * JO_AUDIO_STREAM_BLOCK_SAMPLES || (ring_samples & (ring_samples - 1)) != 0)
    {
#ifdef JO_DEBUG
        jo_core_error("Stream: 1 or 2 channels, 4000 to 88200 Hz, 8192 to 65536 samples (a power of 2)");
#endif
        return (false);
    }
    jo_audio_stop_music();
    jo_audio_stream_close();
    __jo_audio_stream.side_size = (unsigned int)ring_samples * 2 + 4;
    size = (unsigned int)channels * __jo_audio_stream.side_size;
#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
    if (format == JoAudioStreamImaAdpcm)
        size += JO_AUDIO_STREAM_JOB_AREA_SIZE;
#endif
    __jo_audio_stream.resident_start = __jo_audio_resident_start;
    if ((__jo_audio_stream.sound_ram = jo_audio_reserve_sound_ram(size)) == 0)
    {
#ifdef JO_DEBUG
        jo_core_error("Stream: no room in the sound RAM (%d bytes)", (int)size);
#endif
        return (false);
    }
    __jo_audio_stream.format = format;
    __jo_audio_stream.channels = (unsigned int)channels;
    __jo_audio_stream.rate = (unsigned int)rate;
    __jo_audio_stream.ring_samples = (unsigned int)ring_samples;
    JO_ZERO(__jo_audio_stream.written);
    JO_ZERO(__jo_audio_stream.played_blocks);
    JO_ZERO(__jo_audio_stream.block);
    __jo_audio_stream.frame_samples = (unsigned int)rate / jo_core_get_refresh_rate();
#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
    __jo_audio_stream.jobs.start = __jo_audio_stream.sound_ram + (unsigned int)channels * __jo_audio_stream.side_size;
    __jo_audio_stream.jobs.size = JO_AUDIO_STREAM_JOB_AREA_SIZE;
    JO_ZERO(__jo_audio_stream.jobs.head);
#endif
    // Silence until the samples are written
    for (JO_ZERO(i); i < (unsigned int)channels * __jo_audio_stream.side_size; i += 4)
        *(volatile unsigned int *)(JO_SOUND_RAM + __jo_audio_stream.sound_ram + i) = 0;
    jo_audio_ima_tables();
    __jo_audio_stream.open = true;
    __jo_audio_stream.playing = false;
    __jo_core_music_vblank = jo_audio_stream_vblank;
    return (true);
}

/** @brief Samples written too late (their place played): the rest of the block played silenced, the next ones written
 *  in the next block */
static void                         jo_audio_stream_catch_up(void)
{
    volatile unsigned int           *block;
    unsigned int                    start;
    unsigned int                    c;
    unsigned int                    i;

    if (!__jo_audio_stream.playing || (int)(__jo_audio_stream.written - jo_audio_stream_played()) >= 0)
        return;
    start = JO_MULT_BY_2((__jo_audio_stream.played_blocks * JO_AUDIO_STREAM_BLOCK_SAMPLES) & (__jo_audio_stream.ring_samples - 1));
    for (JO_ZERO(c); c < __jo_audio_stream.channels; ++c)
    {
        block = (volatile unsigned int *)(JO_SOUND_RAM + __jo_audio_stream.sound_ram + c * __jo_audio_stream.side_size + start);
        for (JO_ZERO(i); i < JO_DIV_BY_2(JO_AUDIO_STREAM_BLOCK_SAMPLES); ++i)
            block[i] = 0;
    }
    __jo_audio_stream.written = (__jo_audio_stream.played_blocks + 1) * JO_AUDIO_STREAM_BLOCK_SAMPLES;
}

unsigned int                        jo_audio_stream_room(void)
{
    unsigned int                    played;

    if (!__jo_audio_stream.open)
        return (0);
    jo_audio_stream_catch_up();
    // (the samples of the blocks played: the block played now is not overwritten)
    played = __jo_audio_stream.playing ? __jo_audio_stream.played_blocks * JO_AUDIO_STREAM_BLOCK_SAMPLES : 0;
    return (played + __jo_audio_stream.ring_samples - __jo_audio_stream.written);
}

/** @brief IMA ADPCM chunk decoded by the SH-2 (see jo_audio_stream_write())
 *  @param p The chunk of a channel: its header, then its codes
 *  @param channel Channel
 *  @param samples Samples
 */
static void                         jo_audio_stream_decode_ima(const unsigned char *p, const unsigned int channel,
                                                               const unsigned int samples)
{
    unsigned int                    done;
    unsigned int                    n;
    unsigned int                    k;
    unsigned int                    index;
    unsigned int                    value;
    int                             sample;

    sample = (short)((p[0] << 8) | p[1]);
    index = (p[2] > 88 ? 88 : p[2]) * 64;
    p += 4;
    for (JO_ZERO(done); done < samples; done += n)
    {
        n = JO_MIN(samples - done, JO_AUDIO_STREAM_STAGE_SAMPLES);
        // (the high code of each byte first; n is even, except at the end)
        for (JO_ZERO(k); k + 1 < n; k += 2, ++p)
        {
            value = *p;
            JO_AUDIO_IMA_DECODE(value >> 2, sample, index);
            __jo_audio_stream_stage[k] = (short)sample;
            JO_AUDIO_IMA_DECODE(value << 2, sample, index);
            __jo_audio_stream_stage[k + 1] = (short)sample;
        }
        if (k < n)
        {
            JO_AUDIO_IMA_DECODE((unsigned int)*p >> 2, sample, index);
            __jo_audio_stream_stage[k] = (short)sample;
        }
        jo_audio_stream_put(channel, __jo_audio_stream_stage, n, __jo_audio_stream.written + done);
    }
}

bool                                jo_audio_stream_write(const void * const data, const unsigned int samples)
{
    const unsigned char             *p;
    unsigned int                    c;

    if (!__jo_audio_stream.open || samples == 0 || samples > jo_audio_stream_room())
        return (false);
    p = (const unsigned char *)data;
    switch (__jo_audio_stream.format)
    {
        case JoAudioStreamPcm16:
            for (JO_ZERO(c); c < __jo_audio_stream.channels; ++c)
                jo_audio_stream_put(c, (const short *)(p + c * samples * 2), samples, __jo_audio_stream.written);
            break;
        case JoAudioStreamPcm8:
            for (JO_ZERO(c); c < __jo_audio_stream.channels; ++c)
                jo_audio_stream_put_pcm8(c, p + c * samples, samples, __jo_audio_stream.written);
            break;
        case JoAudioStreamImaAdpcm:
#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
            // (decoded by the 68000: the SH-2 copies the compressed bytes only)
            if (jo_audio_ima_on_68k(__jo_audio_stream.rate, __jo_audio_stream.channels) &&
                jo_audio_job_post(&__jo_audio_stream.jobs, JO_DRIVER_JOB_CHUNK | JO_DRIVER_JOB_STREAM(1) |
                                  (__jo_audio_stream.channels == 2 ? JO_DRIVER_JOB_STEREO : 0), samples, p,
                                  __jo_audio_stream.channels * (4 + ((samples + 1) >> 1)), __jo_audio_stream.sound_ram,
                                  __jo_audio_stream.ring_samples, __jo_audio_stream.written))
                break;
#endif
            for (JO_ZERO(c); c < __jo_audio_stream.channels; ++c)
                jo_audio_stream_decode_ima(p + c * (4 + ((samples + 1) >> 1)), c, samples);
            break;
    }
    __jo_audio_stream.written += samples;
    return (true);
}

void                                jo_audio_stream_play(void)
{
    unsigned short                  pitch;

    if (!__jo_audio_stream.open || __jo_audio_stream.playing)
        return;
#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT
    // (the first samples decoded by the 68000 before they play)
    if (__jo_audio_driver_running)
        jo_audio_jobs_wait();
#endif
    pitch = __jo_scsp_pitch(__jo_audio_stream.rate);
    if (__jo_audio_stream.channels == 1)
        jo_audio_key_on(JO_AUDIO_MUSIC_LEFT_SLOT, __jo_audio_stream.sound_ram, __jo_audio_stream.ring_samples, false, pitch,
                        __jo_audio_stream.volume, JO_SCSP_PAN_CENTER, true, 0);
    else
    {
        jo_audio_key_on(JO_AUDIO_MUSIC_LEFT_SLOT, __jo_audio_stream.sound_ram, __jo_audio_stream.ring_samples, false, pitch,
                        __jo_audio_stream.volume, JO_SCSP_PAN_LEFT, true, 0);
        jo_audio_key_on(JO_AUDIO_MUSIC_RIGHT_SLOT, __jo_audio_stream.sound_ram + __jo_audio_stream.side_size,
                        __jo_audio_stream.ring_samples, false, pitch, __jo_audio_stream.volume, JO_SCSP_PAN_RIGHT, true, 0);
    }
    jo_audio_flush();
    JO_ZERO(__jo_audio_stream.played_blocks);
    JO_ZERO(__jo_audio_stream.block);
    __jo_audio_stream.block_vblank = __jo_core_vblank_count;
    __jo_audio_stream.playing = true;
}

unsigned int                        jo_audio_stream_played(void)
{
    unsigned int                    since;

    if (!__jo_audio_stream.playing)
        return (0);
    // (the SCSP tells only the block played: the samples since its start from the frames, at most the block)
    since = (__jo_core_vblank_count - __jo_audio_stream.block_vblank) * __jo_audio_stream.frame_samples;
    return (__jo_audio_stream.played_blocks * JO_AUDIO_STREAM_BLOCK_SAMPLES +
            JO_MIN(since, JO_AUDIO_STREAM_BLOCK_SAMPLES - 1));
}

unsigned int                        jo_audio_stream_written(void)
{
    return (__jo_audio_stream.written);
}

void                                jo_audio_stream_set_volume(const unsigned char volume)
{
    __jo_audio_stream.volume = volume > JO_MAX_AUDIO_VOLUME ? JO_MAX_AUDIO_VOLUME : volume;
    if (!__jo_audio_stream.playing)
        return;
    jo_audio_slot_write(JO_AUDIO_MUSIC_LEFT_SLOT, JO_SCSP_SLOT_TOTAL_LEVEL, (unsigned short)JO_SCSP_TOTAL_LEVEL(__jo_audio_stream.volume));
    if (__jo_audio_stream.channels == 2)
        jo_audio_slot_write(JO_AUDIO_MUSIC_RIGHT_SLOT, JO_SCSP_SLOT_TOTAL_LEVEL, (unsigned short)JO_SCSP_TOTAL_LEVEL(__jo_audio_stream.volume));
}

#endif

#ifdef JO_COMPILE_WITH_AUDIO_TRACKER_SUPPORT

/*
** The songs of the trackers: the sequencer runs in the driver of the 68000 (sound_driver/tracker.c), the SH-2 only
** sends the commands
*/

/** @brief The first 4 bytes of a song (.JOT): "JOT1" */
# define JO_AUDIO_SONG_MAGIC                (0x4A4F5431)
/** @brief The channel count in the header of a song */
# define JO_AUDIO_SONG_CHANNELS_AT          (4)
/** @brief The size of the song in its header (32 bits) */
# define JO_AUDIO_SONG_SIZE_AT              (36)
/** @brief The header of a song (bytes) */
# define JO_AUDIO_SONG_HEADER_SIZE          (96)
/** @brief The channels of a song: the 2 slots of each channel of the sounds */
# define JO_AUDIO_SONG_MAX_CHANNELS         (JO_MULT_BY_2(JO_SOUND_MAX_CHANNEL))
/** @brief The words of the command JO_DRIVER_SONG_PLAY */
# define JO_AUDIO_SONG_PLAY_WORDS           (7)
/** @brief The flag of JO_DRIVER_SONG_PLAY: the song starts again at its end */
# define JO_AUDIO_SONG_LOOP                 (1)

/** @brief The song played (the offset of its data in the sound RAM, 0: none) */
static unsigned int                 __jo_audio_song_sound_ram = 0;
static bool                         __jo_audio_song_paused = false;
static unsigned char                __jo_audio_song_volume = JO_MAX_AUDIO_VOLUME;

/** @brief Read a big endian 32 bits value
 *  @param p Bytes
 */
static  __jo_force_inline unsigned int jo_audio_song_u32(const unsigned char * const p)
{
    return (((unsigned int)p[0] << 24) | ((unsigned int)p[1] << 16) | ((unsigned int)p[2] << 8) | p[3]);
}

/** @brief Give back the channels of the song to the sounds */
static void                         jo_audio_song_free_channels(void)
{
    __jo_audio_song_first_channel = JO_SOUND_MAX_CHANNEL;
    __jo_audio_song_sound_ram = 0;
    __jo_audio_song_paused = false;
}

/** @brief Send a command of the songs to the driver
 *  @param command JO_DRIVER_SONG_xxx
 *  @param value First parameter
 */
static void                         jo_audio_song_command(const unsigned int command, const unsigned int value)
{
    unsigned short                  cmd[2];

    if (!__jo_audio_driver_running)
        return;
    cmd[0] = (unsigned short)(command << 8);
    cmd[1] = (unsigned short)value;
    jo_audio_driver_post(cmd, 2);
    jo_audio_driver_flush();
}

bool                                jo_audio_load_song_from_memory(const void * const data, const unsigned int size, jo_song * const song)
{
    const unsigned char             *p;
    unsigned int                    start;

#ifdef JO_DEBUG
    if (data == JO_NULL || song == JO_NULL)
    {
        jo_core_error("data or song is null");
        return (false);
    }
#endif
    JO_ZERO(song->sound_ram);
    JO_ZERO(song->channels);
    p = (const unsigned char *)data;
    if (size < JO_AUDIO_SONG_HEADER_SIZE || jo_audio_song_u32(p) != JO_AUDIO_SONG_MAGIC ||
        jo_audio_song_u32(p + JO_AUDIO_SONG_SIZE_AT) > size || p[JO_AUDIO_SONG_CHANNELS_AT] == 0 ||
        p[JO_AUDIO_SONG_CHANNELS_AT] > JO_AUDIO_SONG_MAX_CHANNELS)
    {
#ifdef JO_DEBUG
        jo_core_error("not a song (.JOT) or too many channels");
#endif
        return (false);
    }
    if ((start = jo_audio_reserve_sound_ram(JO_AUDIO_ALIGN(size))) == 0)
    {
#ifdef JO_DEBUG
        jo_core_error("no room in the sound RAM for the song (%d bytes)", size);
#endif
        return (false);
    }
    jo_dma_copy((void *)data, (void *)(JO_SOUND_RAM + start), JO_AUDIO_ALIGN(size));
    song->sound_ram = start;
    song->channels = p[JO_AUDIO_SONG_CHANNELS_AT];
    return (true);
}

#ifdef JO_COMPILE_WITH_FS_SUPPORT
bool                                jo_audio_load_song(const char * const filename, jo_song * const song)
{
    char                            *file;
    int                             len;
    bool                            loaded;

#ifdef JO_DEBUG
    if (filename == JO_NULL || song == JO_NULL)
    {
        jo_core_error("filename or song is null");
        return (false);
    }
#endif
    if ((file = jo_fs_read_file(filename, &len)) == JO_NULL)
    {
        JO_ZERO(song->sound_ram);
        JO_ZERO(song->channels);
        return (false);
    }
    loaded = jo_audio_load_song_from_memory(file, (unsigned int)len, song);
    jo_free(file);
    return (loaded);
}
#endif

bool                                jo_audio_play_song(const jo_song * const song, const bool loop)
{
    unsigned short                  cmd[JO_AUDIO_SONG_PLAY_WORDS];
    unsigned int                    first;
    unsigned int                    slots;
    register unsigned int           c;

#ifdef JO_DEBUG
    if (song == JO_NULL || song->sound_ram == 0)
    {
        jo_core_error("song is null or not loaded");
        return (false);
    }
#endif
    if (song == JO_NULL || song->sound_ram == 0 || !__jo_audio_driver_running)
        return (false);
    jo_audio_song_free_channels();
    first = JO_SOUND_MAX_CHANNEL - JO_DIV_BY_2(song->channels + 1);
    JO_ZERO(slots);
    for (c = first; c < JO_SOUND_MAX_CHANNEL; ++c)
    {
        jo_audio_tune_off(c);
        if (jo_audio_channel_status(c))
            jo_audio_channel_off(c);
        slots |= 3u << jo_audio_channel_slot(c);
    }
    __jo_audio_song_first_channel = first;
    __jo_audio_song_sound_ram = song->sound_ram;
    // (said playing before the 68000 reads the command: jo_audio_is_song_playing() just after is true)
    JO_AUDIO_RAM16(JO_DRIVER_SONG_STATE) = JO_DRIVER_SONG_PLAYING;
    cmd[0] = (unsigned short)(JO_DRIVER_SONG_PLAY << 8);
    cmd[1] = (unsigned short)(song->sound_ram >> 16);
    cmd[2] = (unsigned short)song->sound_ram;
    cmd[3] = (unsigned short)(slots >> 16);
    cmd[4] = (unsigned short)slots;
    cmd[5] = (unsigned short)(loop ? JO_AUDIO_SONG_LOOP : 0);
    cmd[6] = __jo_audio_song_volume;
    jo_audio_driver_post(cmd, JO_AUDIO_SONG_PLAY_WORDS);
    jo_audio_driver_flush();
    return (true);
}

void                                jo_audio_stop_song(void)
{
    if (__jo_audio_song_sound_ram == 0)
        return;
    jo_audio_song_command(JO_DRIVER_SONG_STOP, 0);
    jo_audio_song_free_channels();
}

void                                jo_audio_pause_song(void)
{
    if (__jo_audio_song_sound_ram == 0 || __jo_audio_song_paused)
        return;
    jo_audio_song_command(JO_DRIVER_SONG_PAUSE, 0);
    __jo_audio_song_paused = true;
}

void                                jo_audio_resume_song(void)
{
    if (!__jo_audio_song_paused)
        return;
    jo_audio_song_command(JO_DRIVER_SONG_RESUME, 0);
    __jo_audio_song_paused = false;
}

bool                                jo_audio_is_song_playing(void)
{
    if (__jo_audio_song_sound_ram == 0)
        return (false);
    if (JO_AUDIO_RAM16(JO_DRIVER_SONG_STATE) == JO_DRIVER_SONG_ENDED)
    {
        jo_audio_song_free_channels();
        return (false);
    }
    return (true);
}

bool                                jo_audio_is_song_paused(void)
{
    return (__jo_audio_song_paused);
}

void                                jo_audio_set_song_volume(const unsigned char volume)
{
    __jo_audio_song_volume = JO_MIN(volume, JO_MAX_AUDIO_VOLUME);
    jo_audio_song_command(JO_DRIVER_SONG_VOLUME, __jo_audio_song_volume);
}

unsigned int                        jo_audio_get_song_order(void)
{
    return (__jo_audio_song_sound_ram == 0 ? 0 : JO_AUDIO_RAM16(JO_DRIVER_SONG_ORDER));
}

unsigned int                        jo_audio_get_song_row(void)
{
    return (__jo_audio_song_sound_ram == 0 ? 0 : JO_AUDIO_RAM16(JO_DRIVER_SONG_ROW));
}

unsigned int                        jo_audio_get_song_loops(void)
{
    return (__jo_audio_song_sound_ram == 0 ? 0 : JO_AUDIO_RAM16(JO_DRIVER_SONG_LOOPS));
}

#endif

#endif /* !JO_COMPILE_WITH_AUDIO_SUPPORT */

/*
** END OF FILE
*/
