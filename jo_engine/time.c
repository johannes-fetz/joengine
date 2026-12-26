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
#include "jo/time.h"
#include "jo/core.h"
#include "jo/tools.h"
#include "internal/core.h"

/** @brief The part of the console (PAL) in the rate of the clock: read once, no access to the VDP2 during a copy of the slave CPU by the SCU DMA */
static unsigned int                     __jo_time_pal_rate = 0;

JO_LOW_WORK_RAM_CODE
void                                    jo_time_init(unsigned char mode)
{
    unsigned char                       tcr;

    __jo_time_pal_rate = (JO_VDP2_TVSTAT & JO_VDP2_TVSTAT_PAL) << 1;
    tcr = jo_time_peek_byte(RegisterTCR) & ~JO_TIME_M_CKS;
    if ((mode & JO_TIME_M_CKS) != JO_TIME_M_CKS)
    {
        tcr |= (mode & JO_TIME_M_CKS);
        jo_time_poke_byte(RegisterTCR, tcr);
    }
    jo_time_set_frc(0);
}

static unsigned int                     __jo_time_ticks = 0;
static unsigned int                     __jo_time_microseconds = 0;
static unsigned short                   __jo_time_previous = 0;
/** @brief Fractional bits retained below a unit of Q16.16 seconds */
# define JO_TIME_SECONDS_SHIFT                  (40)
/** @brief The seconds since the start (Q16.16, see jo_fixed_point_time()): counted with the ticks at each VBLANK */
static jo_fixed                         __jo_time_seconds = 0;
static unsigned long long               __jo_time_seconds_fraction = 0;

/** @brief Count the time since the last call (the free running counter wraps after about 78 ms: counted at each VBLANK
 *  too, jo_get_ticks() called once a second lost most of the time) */
static void                             __jo_time_update_ticks(const unsigned short counter)
{
    // Per CPU clock, indexed by TV standard and clock mode.
    static const struct
    {
        unsigned int                    fixed_seconds; // Q16.16 seconds scaled by 2^40
        unsigned int                    microseconds;  // microseconds scaled by 2^20
    } rates[] = {
        {2681302562u, 39018}, {2516293698u, 36617}, // NTSC
        {2700050362u, 39291}, {2533893405u, 36873}, // PAL
    };
    static const unsigned short         divisors[] = {8, 32, 128, 512};
    unsigned int                        elapsed;
    unsigned int                        clocks;
    unsigned int                        rate;
    unsigned int                        milliseconds;

    elapsed = (unsigned short)(counter - __jo_time_previous);
    __jo_time_previous = counter;
    if (elapsed == 0)
        return;
    clocks = elapsed * divisors[jo_time_peek_byte(RegisterTCR) & 3];
    rate = __jo_time_pal_rate | (jo_time_peek_int(RegisterSysClock) != 0);
    // (the fraction of a fixed unit kept for the next call)
    __jo_time_seconds_fraction += (unsigned long long)clocks * rates[rate].fixed_seconds;
    __jo_time_seconds += (jo_fixed)(__jo_time_seconds_fraction >> JO_TIME_SECONDS_SHIFT);
    __jo_time_seconds_fraction &= (1ull << JO_TIME_SECONDS_SHIFT) - 1;
    // (the microseconds under a millisecond are kept for the next call: called every 500 us, it advanced never)
    __jo_time_microseconds += (unsigned int)(((unsigned long long)clocks * rates[rate].microseconds) >> 20);
    // The accumulator is below 1.3 million, so ceil(2^32 / 1000) gives the exact quotient here.
    milliseconds = (unsigned int)(((unsigned long long)__jo_time_microseconds * 4294968u) >> 32);
    __jo_time_ticks += milliseconds;
    __jo_time_microseconds -= milliseconds * 1000;
}

void                                    __jo_time_vblank(void)
{
    __jo_time_update_ticks((unsigned short)jo_time_get_frc());
}

/** @brief 32 cycles in milliseconds, 24 bits after the point: 320 and 640 pixels (26.85 MHz), 352 and 704 pixels (28.64 MHz) */
# define JO_TIME_TICK_26_MHZ    (19998)
# define JO_TIME_TICK_28_MHZ    (18748)

jo_fixed        jo_time_ticks_to_milliseconds(const unsigned int ticks)
{
    unsigned int    tick;

    tick = __jo_screen.clock_352 ? JO_TIME_TICK_28_MHZ : JO_TIME_TICK_26_MHZ;
    return ((jo_fixed)(((unsigned long long)ticks * tick) >> 8));
}

unsigned int                            jo_get_ticks(void)
{
    unsigned int                        sr;
    unsigned int                        ticks;

    // (the VBLANK interrupt counts too)
    sr = __jo_core_disable_interrupts();
    __jo_time_update_ticks((unsigned short)__jo_time_get_frc_masked());
    ticks = __jo_time_ticks;
    __jo_core_restore_interrupts(sr);
    return (ticks);
}

/*
  Contributed by Ponut64: https://github.com/johannes-fetz/joengine/pull/21 & Emerald Nova
*/

jo_fixed time_in_seconds = 0;
jo_fixed delta_time = 0;
static jo_fixed previous_seconds = 0;
static bool time_started = false;

void                                    jo_fixed_point_time(void)
{
    unsigned int                        sr;
    jo_fixed                            seconds;

    // (the time counted at each VBLANK too: a frame longer than a turn of the free running counter, about 73 ms, a loading,
    // gave a delta of the rest of the turn only)
    sr = __jo_core_disable_interrupts();
    __jo_time_update_ticks((unsigned short)__jo_time_get_frc_masked());
    seconds = __jo_time_seconds;
    __jo_core_restore_interrupts(sr);
    if (!time_started)
    {
        time_started = true;
        previous_seconds = seconds;
    }
    delta_time = seconds - previous_seconds;
    time_in_seconds += delta_time;
    previous_seconds = seconds;
}

bool                                    jo_time_meter_end(jo_time_meter * const meter, const int frames)
{
    unsigned int                        ticks;

    ticks = (unsigned short)(jo_time_get_frc() - meter->start);
    meter->work += ticks;
    meter->longest_ticks = JO_MAX(meter->longest_ticks, ticks);
    if (++meter->count < frames)
        return (false);
    meter->average = jo_time_ticks_to_milliseconds(meter->work / meter->count);
    meter->longest = jo_time_ticks_to_milliseconds(meter->longest_ticks);
    JO_ZERO(meter->work);
    JO_ZERO(meter->longest_ticks);
    JO_ZERO(meter->count);
    return (true);
}

/*
** END OF FILE
*/
