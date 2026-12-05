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
/** @file tate.h
 *  @author Johannes Fetz
 *
 *  @brief Jo Engine vertical screen (TATE: the TV turned on its side, the vertical shoot them up): the game draws on a
 *  screen of 240 x 320 (224 x 320...), the engine turns it by 90 degrees
 *  @bug No known bugs.
 */

#ifndef __JO_TATE_H__
# define __JO_TATE_H__

#ifdef __cplusplus
extern "C" {
#endif /* !__cplusplus */

/** @brief How the TV is turned (see jo_tate_set()) */
typedef enum
{
    /** @brief The TV as usual (the default) */
    JO_TATE_OFF = 0,
    /** @brief The TV turned to the left (counterclockwise: its top on the left) */
    JO_TATE_LEFT = 1,
    /** @brief The TV turned to the right (clockwise: its top on the right) */
    JO_TATE_RIGHT = 2
}                                   jo_tate_mode;

/** @brief A quarter of a turn (jo_angle): the screen of the TV on its side */
# define JO_TATE_QUARTER_TURN               (16384)

#ifdef JO_COMPILE_WITH_TATE_SUPPORT

/** @brief The vertical screen now (Internal usage, see jo_tate_set()) */
extern jo_tate_mode                 __jo_tate;

/** @brief Turn the screen for a TV on its side (JO_COMPILE_WITH_TATE_MODULE = 1 in the makefile)
 *  @param mode JO_TATE_LEFT, JO_TATE_RIGHT or JO_TATE_OFF
 *  @remarks The game draws on the screen as the player sees it: jo_tate_get_screen_width() x jo_tate_get_screen_height()
 *  (240 x 320 for a screen of 320 x 240), (0, 0) at its top left (or at its center with the centered coordinates), the
 *  pad as it is (up on the pad: up on the screen). Turned by the engine: the sprites (the VDP1 turns their textures for
 *  free: a sprite is a distorted sprite), the rectangles and the polygons of the 2D, the text of jo_printf() (30 columns,
 *  40 lines), the maps of tiles (jo_tilemap_show_layer(): their tiles are turned in the VRAM), the camera of the 3D
 *  (jo_3d_camera_look_at())
 *  @remarks Not turned: the bitmaps of the VDP2 and the scroll screens set by the game itself (its images turned before,
 *  see Documentation/tate.md), the lines of jo_vdp2_set_nbg1_line_scroll_bands() (the lines of the TV)
 *  @remarks The text is cleared; the maps of tiles shown before are shown again by the game (jo_tilemap_show_layer())
 */
void                                jo_tate_set(const jo_tate_mode mode);

/** @brief The vertical screen now (see jo_tate_set())
 *  @return JO_TATE_OFF, JO_TATE_LEFT or JO_TATE_RIGHT
 */
static  __jo_force_inline jo_tate_mode  jo_tate_get(void)
{
    return (__jo_tate);
}

/** @brief Width of the screen as the player sees it (see jo_tate_set())
 *  @return The height of the TV on its side, the width of the screen without the vertical screen
 */
static  __jo_force_inline int       jo_tate_get_screen_width(void)
{
    return (__jo_tate != JO_TATE_OFF ? __jo_screen.height : __jo_screen.width);
}

/** @brief Height of the screen as the player sees it (see jo_tate_set()) */
static  __jo_force_inline int       jo_tate_get_screen_height(void)
{
    return (__jo_tate != JO_TATE_OFF ? __jo_screen.width : __jo_screen.height);
}

/** @brief Half of the width of the screen of the game (Internal usage: the sprites from the top left of the screen) */
static  __jo_force_inline int       __jo_tate_width_2(void)
{
    return (__jo_tate != JO_TATE_OFF ? __jo_screen.height_2 : __jo_screen.width_2);
}

/** @brief Half of the height of the screen of the game (Internal usage) */
static  __jo_force_inline int       __jo_tate_height_2(void)
{
    return (__jo_tate != JO_TATE_OFF ? __jo_screen.width_2 : __jo_screen.height_2);
}

/** @brief A point of the screen of the game from its center to the screen of the TV (Internal usage): turned by 90 degrees
 *  @param x Horizontal position (any unit), turned
 *  @param y Vertical position, turned
 */
static  __jo_force_inline void      __jo_tate_turn(int * const x, int * const y)
{
    const jo_tate_mode              mode = __jo_tate;
    const int                       x0 = *x;

    if (mode == JO_TATE_OFF)
        return;
    if (mode == JO_TATE_LEFT)
    {
        *x = -*y;
        *y = x0;
    }
    else
    {
        *x = *y;
        *y = -x0;
    }
}

/** @brief A sprite of the game to the screen of the TV (Internal usage): its position and its angle, one test of the mode
 *  @param x Horizontal position from the center (any unit), turned
 *  @param y Vertical position, turned
 *  @param angle Angle, turned by a quarter of a turn
 */
static  __jo_force_inline void      __jo_tate_turn_sprite(int * const x, int * const y, jo_angle * const angle)
{
    const jo_tate_mode              mode = __jo_tate;
    const int                       x0 = *x;

    if (mode == JO_TATE_OFF)
        return;
    if (mode == JO_TATE_LEFT)
    {
        *x = -*y;
        *y = x0;
        *angle = (jo_angle)(*angle + JO_TATE_QUARTER_TURN);
    }
    else
    {
        *x = *y;
        *y = -x0;
        *angle = (jo_angle)(*angle - JO_TATE_QUARTER_TURN);
    }
}

/** @brief The angle of a sprite of the game on the screen of the TV (Internal usage)
 *  @param angle Angle in the game
 *  @return The angle turned by a quarter of a turn
 */
static  __jo_force_inline jo_angle  __jo_tate_angle(const jo_angle angle)
{
    return ((jo_angle)(__jo_tate == JO_TATE_LEFT ? angle + JO_TATE_QUARTER_TURN :
                       __jo_tate == JO_TATE_RIGHT ? angle - JO_TATE_QUARTER_TURN : angle));
}

#else

/*
** Without the module: the screen of the game is the screen of the TV, nothing turned (no code)
*/
# define jo_tate_get()                      (JO_TATE_OFF)
# define jo_tate_get_screen_width()         (__jo_screen.width)
# define jo_tate_get_screen_height()        (__jo_screen.height)
# define __jo_tate_width_2()                (__jo_screen.width_2)
# define __jo_tate_height_2()               (__jo_screen.height_2)
# define __jo_tate_turn(X, Y)               do {} while (0)
# define __jo_tate_turn_sprite(X, Y, A)     do {} while (0)
# define __jo_tate_angle(A)                 (A)

#endif /* !JO_COMPILE_WITH_TATE_SUPPORT */

#ifdef __cplusplus
}
#endif /* !__cplusplus */

#endif /* !__JO_TATE_H__ */

/*
** END OF FILE
*/
