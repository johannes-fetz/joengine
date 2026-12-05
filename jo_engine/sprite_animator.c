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
#include "jo/tools.h"
#include "jo/math.h"
#include "jo/colors.h"
#include "jo/vdp1_command_pipeline.h"
#include "jo/sprites.h"
#include "jo/sprite_animator.h"

jo_sprite_anim		__jo_sprite_anim_tab[JO_MAX_SPRITE_ANIM];
static int			__jo_sprite_anim_id = -1;
/* Value returned by jo_core_add_callback() (an address: it doesn't fit in a char) */
static int			    __jo_sprite_anim_callback_event_id = 0;

static void			__jo_internal_frame_animator(void)
{
    jo_sprite_anim          *anim;
    int                     remaining;

    for (anim = __jo_sprite_anim_tab, remaining = __jo_sprite_anim_id + 1; remaining > 0; --remaining, ++anim)
    {
        if (anim->action == JO_SPRITE_ANIM_STOP)
            continue;
        if (anim->frame_skip >= anim->frame_rate)
        {
            JO_ZERO(anim->frame_skip);
            if (anim->cur_frame + 1 >= anim->frame_count)
            {
                if (anim->action == JO_SPRITE_ANIM_STOP_AT_LAST_FRAME)
                    anim->action = JO_SPRITE_ANIM_STOP;
                else
                    JO_ZERO(anim->cur_frame);
            }
            else
                ++anim->cur_frame;
        }
        else
            ++anim->frame_skip;
    }
}

#ifdef JO_DEBUG

/** @brief Check the sprites of an animation (JO_DEBUG): FRAME_COUNT sprites added from SPRITE_ID
 *  @return true with the error (in the function that uses it) if not (no frame: the animation was seen as removed; a sprite
 *  not added: any data of the VRAM drawn)
 */
# define JO_SPRITE_ANIM_FRAMES_ARE_WRONG(SPRITE_ID, FRAME_COUNT) \
    (((FRAME_COUNT) == 0 && (jo_core_error("No frame"), true)) || __JO_SPRITE_IS_MISSING((SPRITE_ID) + (FRAME_COUNT) - 1))

#endif

int			jo_replace_sprite_anim(const int at, const unsigned short sprite_id, const unsigned short frame_count, const unsigned char frame_rate)
{
    // (the last animation created is __jo_sprite_anim_id; checked in all the builds: an index out of the table. The size
    // of the table too: the compiler doesn't know that __jo_sprite_anim_id is in it)
    if (at < 0 || at > __jo_sprite_anim_id || at >= JO_MAX_SPRITE_ANIM)
    {
#ifdef JO_DEBUG
        jo_core_error("at (%d) is out of range (max=%d)", (int)at, (int)__jo_sprite_anim_id);
#endif
        return (-1);
    }
#ifdef JO_DEBUG
    if (JO_SPRITE_ANIM_FRAMES_ARE_WRONG(sprite_id, frame_count))
        return (-1);
#endif
    __jo_sprite_anim_tab[at].action = JO_SPRITE_ANIM_STOP;
    JO_ZERO(__jo_sprite_anim_tab[at].frame_skip);
    JO_ZERO(__jo_sprite_anim_tab[at].cur_frame);
    __jo_sprite_anim_tab[at].frame_count = frame_count;
    __jo_sprite_anim_tab[at].frame0_sprite_id = sprite_id;
    __jo_sprite_anim_tab[at].frame_rate = frame_rate;
    if (!__jo_sprite_anim_callback_event_id)
    {
        __jo_sprite_anim_callback_event_id = jo_core_add_callback(__jo_internal_frame_animator);
        if (!__jo_sprite_anim_callback_event_id)
        {
#ifdef JO_DEBUG
            jo_core_error("Event creation failed");
#endif
            return (-1);
        }
    }
    return (at);
}

int			jo_create_sprite_anim(const unsigned short sprite_id, const unsigned short frame_count, const unsigned char frame_rate)
{
    int         at;

#ifdef JO_DEBUG
    if (JO_SPRITE_ANIM_FRAMES_ARE_WRONG(sprite_id, frame_count))
        return (-1);
#endif
    // (a removed animation before the last one: its place is used again, else the table was full after many creations and
    // removals in any order)
    for (at = 0; at < __jo_sprite_anim_id; ++at)
        if (__jo_sprite_anim_tab[at].frame_count == 0)
            return (jo_replace_sprite_anim(at, sprite_id, frame_count, frame_rate));
    ++__jo_sprite_anim_id;
    // (checked in all the builds: the table has JO_MAX_SPRITE_ANIM animations)
    if (__jo_sprite_anim_id >= JO_MAX_SPRITE_ANIM)
    {
        --__jo_sprite_anim_id;
#ifdef JO_DEBUG
        jo_core_error("Too many animation");
#endif
        return (-1);
    }
    __jo_sprite_anim_tab[__jo_sprite_anim_id].action = JO_SPRITE_ANIM_STOP;
    JO_ZERO(__jo_sprite_anim_tab[__jo_sprite_anim_id].frame_skip);
    JO_ZERO(__jo_sprite_anim_tab[__jo_sprite_anim_id].cur_frame);
    __jo_sprite_anim_tab[__jo_sprite_anim_id].frame_count = frame_count;
    __jo_sprite_anim_tab[__jo_sprite_anim_id].frame0_sprite_id = sprite_id;
    __jo_sprite_anim_tab[__jo_sprite_anim_id].frame_rate = frame_rate;
    if (!__jo_sprite_anim_callback_event_id)
    {
        __jo_sprite_anim_callback_event_id = jo_core_add_callback(__jo_internal_frame_animator);
        if (!__jo_sprite_anim_callback_event_id)
        {
            --__jo_sprite_anim_id;
#ifdef JO_DEBUG
            jo_core_error("Event creation failed");
#endif
            return (-1);
        }
    }
    return (__jo_sprite_anim_id);
}

void jo_remove_sprite_anim(const int anim_id)
{
    if (anim_id < 0 || anim_id > __jo_sprite_anim_id)
        return;

    jo_memset(&__jo_sprite_anim_tab[anim_id], 0, sizeof(jo_sprite_anim));
    // (0 is JO_SPRITE_ANIM_START: the removed animation was still animated)
    __jo_sprite_anim_tab[anim_id].action = JO_SPRITE_ANIM_STOP;

    if (anim_id == __jo_sprite_anim_id)
    {
        while (__jo_sprite_anim_id >= 0 &&
               __jo_sprite_anim_tab[__jo_sprite_anim_id].frame_count == 0)
        {
            --__jo_sprite_anim_id;
        }

        if (__jo_sprite_anim_id < 0 && __jo_sprite_anim_callback_event_id != 0)
        {
            jo_core_remove_callback(__jo_sprite_anim_callback_event_id);
            JO_ZERO(__jo_sprite_anim_callback_event_id);
        }
    }
}

void    jo_clear_all_sprite_anim(void)
{
    __jo_sprite_anim_id = -1;
    if (__jo_sprite_anim_callback_event_id != 0)  // Avoid calling with an invalid value.
    {
        jo_core_remove_callback(__jo_sprite_anim_callback_event_id);
        JO_ZERO(__jo_sprite_anim_callback_event_id); // Prevents reuse of an invalid value.
    }
}
/*
** END OF FILE
*/
