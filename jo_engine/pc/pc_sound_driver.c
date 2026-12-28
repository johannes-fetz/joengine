/** @file pc_sound_driver.c
 *  @brief jo's driver for the 68000 (the Saturn's third processor), compiled for this computer: the tones that glide, the
 *         songs of the trackers, the music decoded beside the game (JO_COMPILE_WITH_AUDIO_DRIVER_MODULE).
 *
 *  It's the same source as the Saturn's, sound_driver/driver.c, included here. On the Saturn it goes round for ever, and
 *  looks at the timers of the sound chip. Here each part is called when its time has come, as the sound is made
 *  (pc_sound_render()); and at once when the game has written something for it: nobody ever waits for it.
 */
#include "pc_internal.h"

#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT

# ifdef JO_COMPILE_WITH_AUDIO_TRACKER_SUPPORT
#  define JO_DRIVER_TRACKER
# endif

/* (a long of the 68000 has 32 bits, one of Linux and the Mac 64. After the includes above: for the driver only) */
# define long int
# include "../sound_driver/driver.c"
# undef long

/* The Saturn's is in the 68000's own language (ima.S): each byte of the file is 2 samples */
const volatile unsigned char *ima_pairs(const volatile unsigned char *src, volatile short *out, unsigned int bytes, ima_channel *state,
                                        unsigned int low_first, unsigned int skip)
{
    while (bytes-- > 0)
    {
        const unsigned char b = *src++;

        if (low_first && --state->group == 0)
        {
            src += skip;
            state->group = 4;
        }
        ima_one(state, out++, low_first ? b & 15 : b >> 4);
        ima_one(state, out++, low_first ? b >> 4 : b & 15);
    }
    return src;
}

/* What the game has asked for, done now */
static void             work(void)
{
    run_commands();
    do
        ima_work();
    while (job != 0 || RAM16(JO_DRIVER_JOB_TAIL) != RAM16(JO_DRIVER_JOB_HEAD));
}

/* Some samples later: the driver's timers, one each 44 samples (the glides), the other each 256 (the songs) */
static void             time_passes(int samples)
{
    static int          a = 0, b = 0;

    work();
    for (a += samples; a >= 44; a -= 44)
        tick();
    for (b += samples; b >= 256; b -= 256)
    {
# ifdef JO_DRIVER_TRACKER
        song_time();
# endif
    }
}

void                    __jo_pc_sound_driver_start(void)
{
    pc_audio_lock();
    job = 0;
    glide_active = 0;
# ifdef JO_DRIVER_TRACKER
    song_init();
# endif
    ima_table();
    RAM16(JO_DRIVER_STATE) = JO_DRIVER_MAGIC;
    pc_sound_driver = time_passes;
    pc_audio_unlock();
}

void                    __jo_pc_sound_driver(void)
{
    pc_audio_lock();
    work();
    pc_audio_unlock();
}

#endif
