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
/** @file colors.h
 *  @author Johannes Fetz
 *
 *  @brief Jo Engine Standard colors
 *  @bug No known bugs.
 */

#ifndef __JO_COLORS_H__
# define __JO_COLORS_H__

#ifdef __cplusplus
extern "C" {
#endif

/*
** MACROS
*/

/*
** for jo_set_printf_color_index
*/
#define JO_COLOR_INDEX_White    (0)
#define JO_COLOR_INDEX_Black    (1)
#define JO_COLOR_INDEX_Red      (2)
#define JO_COLOR_INDEX_Green    (3)
#define JO_COLOR_INDEX_Yellow   (4)
#define JO_COLOR_INDEX_Blue     (5)
#define JO_COLOR_INDEX_Purple   (6)

/*
** jo_color constants
*/
# define JO_COLOR_White			(65535)
# define JO_COLOR_Black			(32768)
# define JO_COLOR_Red			(32799)
# define JO_COLOR_Green			(33760)
# define JO_COLOR_Yellow		(33791)
# define JO_COLOR_Blue			(64512)
# define JO_COLOR_Purple		(64543)
# define JO_COLOR_Cyan			(65504)
# define JO_COLOR_Gray		    (58136)
# define JO_COLOR_DarkRed		(32776)
# define JO_COLOR_DarkGreen		(33024)
# define JO_COLOR_DarkYellow	(33032)
# define JO_COLOR_DarkBlue		(40960)
# define JO_COLOR_DarkPurple	(40968)
# define JO_COLOR_DarkCyan		(41216)
# define JO_COLOR_DarkGray		(41224)
# define JO_COLOR_MediumRed		(32784)
# define JO_COLOR_MediumGreen	(33280)
# define JO_COLOR_MediumYellow	(33296)
# define JO_COLOR_MediumBlue	(49152)
# define JO_COLOR_MediumPurple	(49168)
# define JO_COLOR_MediumCyan	(49664)
# define JO_COLOR_MediumWhite	(49680)
# define JO_COLOR_SemiRed		(32792)
# define JO_COLOR_SemiGreen		(33536)
# define JO_COLOR_SemiYellow	(33560)
# define JO_COLOR_SemiBlue		(57344)
# define JO_COLOR_SemiPurple	(57368)
# define JO_COLOR_SemiCyan		(58112)

/** @brief Transparent color */
# define JO_COLOR_Transparent	(0)

/** @brief Internal, you should not use this macro. */
# define JO_COLOR_SATURN(C)         (JO_DIV_BY_8(C) & 0x1f)
/** @brief Internal, you should not use this macro. */
# define JO_COLOR_SATURN_RGB(R,G,B)	((jo_color)(0x8000 | ((B) << 10) | ((G) << 5) | (R)))
/** @brief Internal, you should not use this macro. */
/** @brief MSB of a Saturn color (RGB color flag) */
# define JO_COLOR_SATURN_MSB        (0x8000)
# define JO_COLOR_SATURN_GET_R(C)   ((C) & 0x1f)
# define JO_COLOR_SATURN_GET_G(C)   (((C) >> 5) & 0x1f)
# define JO_COLOR_SATURN_GET_B(C)   (((C) >> 10) & 0x1f)

/** @brief Get jo_color type from RGB additive color model
 *  @param R Red [0, 255]
 *  @param G Green [0, 255]
 *  @param B Blue [0, 255]
 *  @return jo_color
*/
# define JO_COLOR_RGB(R,G,B)	    JO_COLOR_SATURN_RGB(JO_COLOR_SATURN(R), JO_COLOR_SATURN(G), JO_COLOR_SATURN(B))

/** @brief A color of the color RAM of 24 bits (see jo_vdp2_set_color_ram_mode()): red, green, blue [0, 255] */
# define JO_COLOR_24_BITS(R,G,B)        (((unsigned int)(B) << JO_COLOR_24_BITS_BLUE_SHIFT) | \
                                         ((unsigned int)(G) << JO_COLOR_24_BITS_GREEN_SHIFT) | (unsigned int)(R))
/** @brief The components of a color of 24 bits (see JO_COLOR_24_BITS()): red in the low byte */
# define JO_COLOR_24_BITS_GREEN_SHIFT   (8)
# define JO_COLOR_24_BITS_BLUE_SHIFT    (16)
# define JO_COLOR_24_BITS_MASK          (0xFF)

/** @brief A color between 2 colors (each component interpolated)
 *  @param a First color (t = 0)
 *  @param b Second color (t = 256)
 *  @param t 0 to 256
 *  @return jo_color
 */
static  __jo_force_inline jo_color  jo_color_mix(const jo_color a, const jo_color b, const int t)
{
    int                             r;
    int                             g;
    int                             bl;

    r = (a & 31) + (((b & 31) - (a & 31)) * t >> 8);
    g = ((a >> 5) & 31) + ((((b >> 5) & 31) - ((a >> 5) & 31)) * t >> 8);
    bl = ((a >> 10) & 31) + ((((b >> 10) & 31) - ((a >> 10) & 31)) * t >> 8);
    return (JO_COLOR_SATURN_RGB(r, g, bl));
}

/** @brief A color of a gradient (jo_color_gradient()) */
typedef struct
{
    /** @brief Its index in the table (a line of the screen) */
    int                             line;
    jo_color                        color;
}                                   jo_color_stop;

/** @brief Turn the colors of a table by one place toward its start (color cycling: a ramp of a color lookup table that
 *  moves, jo_sprite_get_lut()): the first color goes to the end
 *  @param colors The colors (in the VRAM or in a palette: the next draws take them)
 *  @param count Number of colors
 */
static  __jo_force_inline void      jo_color_cycle(jo_color * const colors, const int count)
{
    jo_color                        first;
    int                             i;

    first = colors[0];
    for (i = 0; i < count - 1; ++i)
        colors[i] = colors[i + 1];
    colors[count - 1] = first;
}

/** @brief A table of colors turned by several places, in another one (color cycling: a ramp made again at each frame, the waves of a water)
 *  @param colors The colors
 *  @param count Number of colors
 *  @param places Where the first color goes (0 to count - 1): the next ones after it, then from the start
 *  @param out The colors turned (not the same table: see jo_color_cycle())
 */
static  __jo_force_inline void      jo_color_turn(const jo_color * const colors, const int count, const int places, jo_color * const out)
{
    int                             place;
    int                             i;

    for (i = 0, place = places; i < count; ++i)
    {
        out[place] = colors[i];
        if (++place == count)
            place = 0;
    }
}

/** @brief Fill a table with a gradient: the colors between the stops interpolated (jo_color_mix())
 *  @param stops The colors, by growing line
 *  @param count Stops (at least 1)
 *  @param colors The table to fill
 *  @param length Entries of the table: before the first stop the first color, after the last one the last color
 *  @remarks A sky for jo_set_background_line_colors() (JO_TV_HEIGHT colors), a fog for jo_vdp2_set_line_colors(), a ramp of
 *  a palette
 */
void                                jo_color_gradient(const jo_color_stop * const stops, const int count, jo_color * const colors, const int length);

/** @brief jo_color_gradient() without its bands: what is lost by the 32 levels of a channel goes to the next color, 2 near colors alternate
 *  @param stops Colors, the first line of the first one, then of the next ones
 *  @param count Number of stops (1 or more)
 *  @param colors The colors made
 *  @param length Number of colors
 *  @remarks For the lines of a sky (jo_set_background_line_colors())
 */
void                                jo_color_gradient_smooth(const jo_color_stop * const stops, const int count, jo_color * const colors, const int length);

/** @brief Tables of colors for the places of a grid (a color for each place of a lamp, for each hour of the day...) */
typedef struct
{
    /** @brief columns x rows tables of colors_count colors, line by line */
    const jo_color                  *tables;
    int                             columns;
    int                             rows;
    int                             colors_count;
    /** @brief true: the first column comes again after the last one, the first row too (the hours of a day, a wave) */
    bool                            repeated;
}                                   jo_color_grid;

/** @brief The colors of a place between the ones of a grid: its 4 tables around the place, mixed
 *  @param grid Tables
 *  @param x Place, 16.16: 0 is the first column, JO_INT_TO_FIXED(columns - 1) the last one (repeated: less than JO_INT_TO_FIXED(columns))
 *  @param y The same for the rows
 *  @param first The colors to make: from this one (a work for each CPU: jo_core_split_rows())
 *  @param end To the one before this one
 *  @param colors The table to fill (its colors first to end - 1)
 *  @remarks A picture lit by a lamp that moves (Compiler/COMMON/jo_relight.py): each color stands for the texels that answer to the
 *  lamp the same way. The table then goes to jo_vdp2_set_all_colors()
 */
void                                jo_color_grid_get(const jo_color_grid * const grid, const jo_fixed x, const jo_fixed y, const int first, const int end,
                                                      jo_color * const colors);

/** @brief The hues of a turn of the color wheel (see jo_color_hue_rgb()): 256 steps from a color of the wheel to the next */
# define JO_COLOR_HUE_TURN              (1536)

/** @brief The color of a hue, saturated and at its full brightness (a light that changes color, a rainbow)
 *  @param hue Hue: 0 red, 256 yellow, 512 green, 768 cyan, 1024 blue, 1280 magenta, JO_COLOR_HUE_TURN red again (any
 *  value, it wraps)
 *  @param r Red (0 to 255)
 *  @param g Green
 *  @param b Blue
 */
void                                jo_color_hue_rgb(const int hue, unsigned char * const r, unsigned char * const g, unsigned char * const b);

/** @brief The color of a hue (see jo_color_hue_rgb())
 *  @param hue Hue (0 to JO_COLOR_HUE_TURN, it wraps)
 *  @return jo_color
 */
jo_color                            jo_color_hue(const int hue);


/** @brief Set color filter A for scroll screen
 *  @param screens Scroll screens (You can pass multiple value using pipe(|). Example: JO_SPRITE_SCREEN|JO_NBG0_SCREEN)
 *  @param r Red offset value (signed 9 bits)
 *  @param g Green offset value (signed 9 bits)
 *  @param b Blue offset value (signed 9 bits)
 *  @remarks In a callback of jo_core_run(): applied with the image of the frame (a flash or a fade of the sprites changes
 *  with them), as jo_set_screen_color_filter_b() and jo_disable_screen_color_filter(); at the next VBLANK if the frame
 *  changes the resolution after it (see jo_core_set_screen_resolution())
 */
void    jo_set_screen_color_filter_a(const jo_scroll_screen screens, const short r, const short g, const short b);

/** @brief Set color filter A for scroll screen
 *  @param screens Scroll screens (You can pass multiple value using pipe(|). Example: JO_SPRITE_SCREEN|JO_NBG0_SCREEN)
 *  @param r Red offset value (signed 9 bits)
 *  @param g Green offset value (signed 9 bits)
 *  @param b Blue offset value (signed 9 bits)
 */
void    jo_set_screen_color_filter_b(const jo_scroll_screen screens, const short r, const short g, const short b);

/** @brief Disable color filter for scroll screen
 *  @param screens Scroll screens (You can pass multiple value using pipe(|). Example: JO_SPRITE_SCREEN|JO_NBG0_SCREEN)
 */
void    jo_disable_screen_color_filter(const jo_scroll_screen screens);

/** @brief Fade scroll screens: their color filter A from a level to another, a step at each VBLANK (waits for the end)
 *  @param screens Scroll screens (You can pass multiple value using pipe(|). Example: JO_SPRITE_SCREEN|JO_NBG1_SCREEN)
 *  @param from First level (-255: black, 0: the colors as they are, 255: white)
 *  @param to Last level (the color filter A stays at it: 0 then jo_disable_screen_color_filter())
 *  @param frames Number of VBLANK of the fade
 *  @remarks Used before jo_core_run() too (a loading screen): the VBLANK interrupt applies the registers
 */
void    jo_fade_screens(const jo_scroll_screen screens, const short from, const short to, const int frames);

/** @brief Disable color filter for all scroll screen
 */
static  __jo_force_inline void      jo_disable_all_screen_color_filter(void)
{
    jo_disable_screen_color_filter(JO_ALL_SCROLL_SCREEN);
}


#ifdef __cplusplus
}
#endif

#endif /* !__JO_COLORS_H__ */

/*
** END OF FILE
*/
