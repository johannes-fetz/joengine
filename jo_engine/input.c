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
#include "jo/math.h"
#include "jo/tools.h"
#include "jo/malloc.h"
#include "jo/input.h"
#include "internal/core.h"
#include "internal/tools.h"

# define JO_INPUT_SPIN_WAIT     (16)

jo_peripheral                      jo_inputs[JO_INPUT_MAX_DEVICE];

#define JO_INPUT_DEVICES_PER_PORT                          (6)
/** @brief A bit for each device */
#define JO_INPUT_ALL_DEVICES                               ((1U << JO_INPUT_MAX_DEVICE) - 1)

_Static_assert(sizeof(jo_peripheral) == 24 && __builtin_offsetof(jo_peripheral, push) == 4 &&
               __builtin_offsetof(jo_peripheral, pull) == 6, "Input edge word layout");

/*
** The peripherals are read at each VBLANK, the game reads jo_inputs once per frame (JO_FRAMERATE VBLANK): the keys pushed
** or released since the start of the frame are accumulated, else jo_is_pad1_key_down() would miss the keys pushed during
** the other VBLANK. Each push or pull is reported to the first frame that starts after it (and to the current frame).
*/
static unsigned int             jo_input_edges[JO_INPUT_MAX_DEVICE];
static unsigned int             jo_input_reported_edges[JO_INPUT_MAX_DEVICE];

/*
** Light guns (port 1 and port 2): the position latched by a VBLANK of the frame is kept for the next frame, like the keys
*/
/** @brief Default correction of the horizontal position of a light gun before jo_calibrate_input_gun() (dots of the 320
 *  and 352 pixel modes, doubled in the 640 and 704 pixel modes): the light reaches the latch of the VDP2 a little later
 *  than the beam drew the pixel (measured with Mednafen 1.29: 29 dots at 26.8 MHz, 31 dots at 28.6 MHz, the same delay;
 *  each gun and each TV is a little different, hence the calibration) */
# ifndef JO_INPUT_GUN_DELAY_320
#  define JO_INPUT_GUN_DELAY_320        (29)
# endif
# ifndef JO_INPUT_GUN_DELAY_352
#  define JO_INPUT_GUN_DELAY_352        (31)
# endif

/** @brief A position of a light gun */
typedef struct
{
    short                       x;
    short                       y;
    bool                        light;
}                               jo_input_gun_shot;

/** @brief Position latched since the start of the frame (by the VBLANK) */
static jo_input_gun_shot        jo_input_gun_pending[2];
/** @brief Position seen by the current frame */
static jo_input_gun_shot        jo_input_gun_frame[2];
/** @brief Correction of the position (jo_calibrate_input_gun()), the default one until the calibration */
static short                    jo_input_gun_offset_x[2];
static short                    jo_input_gun_offset_y[2];
static bool                     jo_input_gun_calibrated[2] = {false, false};

/** @brief Index of the light gun of a port
 *  @param port Gamepad port
 *  @return 0 (port 1), 1 (port 2), -1 if the port can't have a light gun (a multitap) or has none
 */
static int                      jo_input_gun_index(const int port)
{
    if (port == JO_INPUT_PORT1_FIRST_DEVICE && jo_inputs[port].id == JO_PERIPHERAL_ID_GUN)
        return (0);
    if (port == JO_INPUT_PORT2_FIRST_DEVICE && jo_inputs[port].id == JO_PERIPHERAL_ID_GUN)
        return (1);
    return (-1);
}

bool                            jo_is_input_key_repeated(const int port, const jo_gamepad_keys key, jo_input_repeat * const repeat)
{
    unsigned int                now;

    if (!jo_is_input_key_pressed(port, key))
    {
        repeat->held = false;
        return (false);
    }
    now = jo_core_get_vblank_count();
    if (!repeat->held)
    {
        repeat->held = true;
        repeat->pressed_vblank = now;
        repeat->next_vblank = now + JO_INPUT_REPEAT_DELAY;
        return (true);
    }
    if ((int)(now - repeat->next_vblank) < 0)
        return (false);
    repeat->next_vblank = now + JO_INPUT_REPEAT_INTERVAL;
    return (true);
}

unsigned int                    jo_input_repeat_held_vblanks(const jo_input_repeat * const repeat)
{
    return (repeat->held ? jo_core_get_vblank_count() - repeat->pressed_vblank : 0);
}

/** @brief Start of a frame (Internal usage, called by __jo_core_synch()): forget the keys already reported to the previous frame */
void                            __jo_input_frame_start(void)
{
    register unsigned int       i;
    unsigned int                sr;

    sr = __jo_core_disable_interrupts();
    for (JO_ZERO(i); i < JO_INPUT_MAX_DEVICE; ++i)
    {
        jo_input_edges[i] &= ~jo_input_reported_edges[i];
        jo_input_reported_edges[i] = jo_input_edges[i];
        ((__jo_uint32_alias *)&jo_inputs[i])[1] = ~jo_input_edges[i];
    }
    for (JO_ZERO(i); i < 2; ++i)
    {
        jo_input_gun_frame[i] = jo_input_gun_pending[i];
        jo_input_gun_pending[i].light = false;
    }
    __jo_core_restore_interrupts(sr);
}

/** @brief The devices whose last copy had something: a bit for each one. All of them at first: the first copy clears them */
static unsigned int             jo_input_devices = JO_INPUT_ALL_DEVICES;

/* Copy one port, collecting the active-low edges without publishing them mid-frame. */
static void                     jo_input_copy_port(const unsigned int first, const jo_peripheral *peripherals)
{
    unsigned int                i;

    for (i = first; i < first + JO_INPUT_DEVICES_PER_PORT; ++i, ++peripherals)
    {
        const __jo_uint32_alias     *src = (const __jo_uint32_alias *)peripherals;
        __jo_uint32_alias           *dest = (__jo_uint32_alias *)&jo_inputs[i];

        // (nothing on it, now or before: no copy)
        if (peripherals->id == JO_PERIPHERAL_ID_NOT_CONNECTED)
        {
            if (!(jo_input_devices & __jo_bits[i]))
                continue;
            jo_input_devices &= ~__jo_bits[i];
        }
        else
            jo_input_devices |= __jo_bits[i];
        jo_input_edges[i] |= ~src[1];
        dest[0] = src[0];
        dest[1] = ~jo_input_reported_edges[i];
        dest[2] = src[2];
        dest[3] = src[3];
        dest[4] = src[4];
        dest[5] = src[5];
    }
}

void                            jo_get_inputs_vblank(void)
{
    unsigned int                i;
    jo_peripheral_gun           *gun;

    jo_input_copy_port(JO_INPUT_PORT1_FIRST_DEVICE, __jo_smpc_peripherals);
    jo_input_copy_port(JO_INPUT_PORT2_FIRST_DEVICE, __jo_smpc_peripherals + JO_SMPC_PERIPHERAL_PER_PORT);
    // Light guns: the position latched during the last field
    for (JO_ZERO(i); i < 2; ++i)
    {
        gun = (jo_peripheral_gun *)&jo_inputs[i ? JO_INPUT_PORT2_FIRST_DEVICE : JO_INPUT_PORT1_FIRST_DEVICE];
        if (gun->id == JO_PERIPHERAL_ID_GUN && gun->light)
        {
            jo_input_gun_pending[i].x = gun->x;
            jo_input_gun_pending[i].y = gun->y;
            jo_input_gun_pending[i].light = true;
        }
    }
}

bool                            jo_get_input_gun_position(const int port, int * const x, int * const y)
{
    int                         i;
    int                         px;
    int                         py;

    *x = -1;
    *y = -1;
    i = jo_input_gun_index(port);
    if (i < 0 || !jo_input_gun_frame[i].light)
        return (false);
    px = jo_input_gun_frame[i].x;
    py = jo_input_gun_frame[i].y;
    if (jo_input_gun_calibrated[i])
    {
        px += jo_input_gun_offset_x[i];
        py += jo_input_gun_offset_y[i];
    }
    else
        px -= (__jo_screen.clock_352 ? JO_INPUT_GUN_DELAY_352 : JO_INPUT_GUN_DELAY_320) << (__jo_screen.width >= 640 ? 1 : 0);
    // (the latch during the borders or the VBLANK: out of the screen)
    if (px < 0 || px >= __jo_screen.width || py < 0 || py >= __jo_screen.height)
        return (false);
    *x = px;
    *y = py;
    return (true);
}

bool                            jo_calibrate_input_gun(const int port, const int target_x, const int target_y)
{
    int                         i;

    i = jo_input_gun_index(port);
    if (i < 0 || !jo_input_gun_frame[i].light)
        return (false);
    jo_input_gun_offset_x[i] = (short)(target_x - jo_input_gun_frame[i].x);
    jo_input_gun_offset_y[i] = (short)(target_y - jo_input_gun_frame[i].y);
    jo_input_gun_calibrated[i] = true;
    return (true);
}

jo_gamepad_type                 jo_get_input_type(const int port)
{
#ifdef JO_DEBUG
    if (__JO_INDEX_IS_WRONG(port, JO_INPUT_MAX_DEVICE, "port"))
        return (JoNotConnectedGamepad);
#endif
    switch (jo_inputs[port].id)
    {
    case JO_PERIPHERAL_ID_NOT_CONNECTED:
        return (JoNotConnectedGamepad);
    case JO_PERIPHERAL_ID_STANDARD_PAD:
        return (JoRegularGamepad);
    case JO_PERIPHERAL_ID_MOUSE:
        return (JoRegularMouse);
    case JO_PERIPHERAL_ID_SHUTTLE_MOUSE:
        return (JoShuttleMouse);
    case JO_PERIPHERAL_ID_KEYBOARD:
        return (JoRegularKeyboard);
    case JO_PERIPHERAL_ID_NIGHTS_PAD:
        return (JoNightsPad);
    case JO_PERIPHERAL_ID_MISSION_STICK:
        return (JoMissionStick);
    case JO_PERIPHERAL_ID_RACING_WHEEL:
        return (JoRacingWheel);
    case JO_PERIPHERAL_ID_GUN:
        return (JoLightGun);
    default:
        return (JoUnsupportedGamepad);
    }
}

int                             jo_get_input_count(void)
{
    register unsigned int       i;
    register unsigned int       count;

    for (JO_ZERO(i), JO_ZERO(count); i < JO_INPUT_MAX_DEVICE; ++i)
    {
        if (jo_is_input_available(i))
            ++count;
    }
    return (count);
}

int                             jo_get_player_input_port(const int player)
{
    register int                i;
    int                         n;

    for (JO_ZERO(i), JO_ZERO(n); i < JO_INPUT_MAX_DEVICE; ++i)
        if (jo_inputs[i].id != JO_PERIPHERAL_ID_NOT_CONNECTED && n++ == player)
            return (i);
    return (-1);
}

unsigned char                   jo_get_input_axis(const int port, const jo_input_axis axis)
{
#ifdef JO_PC
    if (axis == JoAxis1 || axis == JoAxis2)
        __jo_pc_stick_read();
#endif
    // TODO: Implement other analog devices
    switch (jo_get_input_type(port))
    {
    case JoRacingWheel:
        switch (axis)
        {
        case JoAxis1:
            return ((jo_peripheral_analog *)(&jo_inputs[port]))->x;      // Wheel turn axis
        default:
            break;
        }
        break;

    case JoMissionStick:
        switch (axis)
        {
        case JoAxis1:
            return ((jo_peripheral_analog *)(&jo_inputs[port]))->x;      // Stick X axis
        case JoAxis2:
            return ((jo_peripheral_analog *)(&jo_inputs[port]))->y;      // Stick Y axis
        case JoAxis3:
            return ((jo_peripheral_analog *)(&jo_inputs[port]))->z;      // Throttle
        default:
            break;
        }
        break;

    case JoNightsPad:
        switch (axis)
        {
        case JoAxis1:
            return ((jo_peripheral_analog *)(&jo_inputs[port]))->x;      // Thumb X axis
        case JoAxis2:
            return ((jo_peripheral_analog *)(&jo_inputs[port]))->y;      // Thumb Y axis
        case JoAxis3:
            return ((jo_peripheral_analog *)(&jo_inputs[port]))->z;      // Right trigger
        case JoAxis4:
            return ((jo_peripheral_analog *)(&jo_inputs[port]))->w; // Left trigger

        default:
            break;
        }
        break;

    default:
        break;
    }

    return 0;
}

int                             jo_get_input_axis_centered(const int port, const jo_input_axis axis)
{
    const jo_peripheral_analog  *analog;
    unsigned char               id;

#ifdef JO_DEBUG
    if (__JO_INDEX_IS_WRONG(port, JO_INPUT_MAX_DEVICE, "port"))
        return (0);
#endif
    if ((unsigned int)axis > JoAxis2)
        return (0);

    __jo_pc_stick_read();
    // (the triggers and the throttle start at 0: only the stick and the wheel have a middle)
    analog = (const jo_peripheral_analog *)&jo_inputs[port];
    id = analog->id;
    if (id != JO_PERIPHERAL_ID_NIGHTS_PAD && id != JO_PERIPHERAL_ID_MISSION_STICK &&
        (id != JO_PERIPHERAL_ID_RACING_WHEEL || axis != JoAxis1))
        return (0);
    return ((axis == JoAxis1 ? (int)analog->x : (int)analog->y) - 128);
}

/* Scale the distance beyond the dead zone without using the shared divider. */
static __jo_force_inline unsigned int jo_input_scale_stick(const unsigned int distance, const unsigned int dead_zone)
{
    /* floor(65536 / (127 - dead_zone)), for a dead zone of 0 through 120. */
    static const unsigned short reciprocals[] =
    {
        516, 520, 524, 528, 532, 537, 541, 546, 550, 555,
        560, 564, 569, 574, 579, 585, 590, 595, 601, 606,
        612, 618, 624, 630, 636, 642, 648, 655, 661, 668,
        675, 682, 689, 697, 704, 712, 720, 728, 736, 744,
        753, 762, 771, 780, 789, 799, 809, 819, 829, 840,
        851, 862, 873, 885, 897, 910, 923, 936, 949, 963,
        978, 992, 1008, 1024, 1040, 1057, 1074, 1092, 1110, 1129,
        1149, 1170, 1191, 1213, 1236, 1260, 1285, 1310, 1337, 1365,
        1394, 1424, 1456, 1489, 1524, 1560, 1598, 1638, 1680, 1724,
        1771, 1820, 1872, 1927, 1985, 2048, 2114, 2184, 2259, 2340,
        2427, 2520, 2621, 2730, 2849, 2978, 3120, 3276, 3449, 3640,
        3855, 4096, 4369, 4681, 5041, 5461, 5957, 6553, 7281, 8192,
        9362
    };
    const unsigned int numerator = distance * 127;
    const unsigned int denominator = 127 - dead_zone;
    unsigned int quotient = (numerator * reciprocals[dead_zone]) >> 16;

    /* numerator <= 128 * 127, so the estimate can be low by at most one. */
    quotient += numerator - quotient * denominator >= denominator;
    return (quotient);
}

int                             jo_get_input_stick(const int port, const jo_input_axis axis, const int dead_zone)
{
    int                         v;
    int                         d;

    v = jo_get_input_axis_centered(port, axis);
    d = JO_MAX(0, JO_MIN(dead_zone, 120));
    if (v > d)
        return ((int)jo_input_scale_stick(v - d, d));
    if (v < -d)
        return (-(int)JO_MIN(127u, jo_input_scale_stick(-v - d, d)));
    return (0);
}

/*
** END OF FILE
*/
