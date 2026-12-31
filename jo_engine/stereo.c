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
/** @file stereo.c
 *  @author Johannes Fetz
 *
 *  @brief Stereoscopic 3D for anaglyph glasses (see jo/stereo.h)
 */

#if defined(JO_COMPILE_WITH_3D_SUPPORT) && defined(JO_COMPILE_WITH_3D_STEREO_SUPPORT)

#include <stdbool.h>
#include "jo/conf.h"
#include "jo/types.h"
#include "jo/sega_saturn.h"
#include "jo/smpc.h"
#include "jo/core.h"
#include "jo/tools.h"
#include "jo/malloc.h"
#include "jo/colors.h"
#include "jo/vdp1_command_pipeline.h"
#include "jo/sprites.h"
#include "jo/math.h"
#include "jo/list.h"
#include "jo/3d.h"
#include "jo/stereo.h"
#ifdef JO_PC
# include "jo/pc.h"
#endif
#include "internal/vdp1_command_pipeline.h"
#include "internal/sprites.h"

# define JO_STEREO_EYES                     (2)
/** @brief VRAM units of the commands (addresses / 8): a gouraud table is one unit */
# define JO_STEREO_UNIT_BYTES               (8)
# define JO_STEREO_GOURAUD_WORDS            (4)
/** @brief The gouraud tables of the 3D light (JO_VDP1_LIGHT_TABLE_OFFSET) */
# define JO_STEREO_LIGHT_TABLES             (32)
/** @brief A gouraud value that doesn't change the color (a component of 5 bits) */
# define JO_STEREO_GOURAUD_NEUTRAL          (16)
/** @brief A table of 16 colors (jo_sprite_add_4bits_lut()) */
# define JO_STEREO_LUT_BYTES                (32)
/** @brief The VRAM of the copies: a sprite of 8 RGB pixels per line, 16 bytes */
# define JO_STEREO_RESERVE_WIDTH            (8)
# define JO_STEREO_RESERVE_LINE_BYTES       (16)
/** @brief Brightness of a color: red, green and blue weights (sum 256) */
# define JO_STEREO_RED_WEIGHT               (77)
# define JO_STEREO_GREEN_WEIGHT             (151)
# define JO_STEREO_BLUE_WEIGHT              (28)
# define JO_STEREO_WEIGHT_SHIFT             (8)
/** @brief The components of a color of 15 bits */
# define JO_STEREO_COMPONENT_MASK           (0x1F)
# define JO_STEREO_GREEN_SHIFT              (5)
# define JO_STEREO_BLUE_SHIFT               (10)
/** @brief Each eye sees half of the pixels: its colors brighter, c + c (31 - c) / 32 (x 1.6 in the dark, the light ones
 *  not clipped) */
# define JO_STEREO_GAIN_SHIFT               (5)
/** @brief Draw mode of the polygon that clears the pixels of the left eye (the clear polygon of the frames, in the mesh) */
# define JO_STEREO_CLEAR_MODE               (JO_VDP1_END_CODE_DISABLE | JO_VDP1_TRANSPARENT_PIXEL_DISABLE | JO_VDP1_MESH | \
                                             JO_VDP1_PRE_CLIPPING_DISABLE)
/** @brief The function of a command (the low bits of its control word) */
# define JO_STEREO_FUNCTION_MASK            (0xF)
/** @brief Cache of the gouraud tables tinted in a frame (direct mapped) */
# define JO_STEREO_GOURAUD_CACHE            (256)
/** @brief The components seen through the filter of an eye */
# define JO_STEREO_SEES_RED                 (1)
# define JO_STEREO_SEES_GREEN               (2)
# define JO_STEREO_SEES_BLUE                (4)
# define JO_STEREO_GLASSES_COUNT            (8)
# define JO_STEREO_LEFT_FILTER              (0)
# define JO_STEREO_RIGHT_FILTER             (1)
# define JO_STEREO_DEFAULT_EYE_DISTANCE     (8)
# define JO_STEREO_DEFAULT_SCREEN_DISTANCE  (150)

static bool                                 __jo_stereo_on = false;
static jo_3d_stereo_colors                  __jo_stereo_colors = JO_3D_STEREO_HALF_COLOR;
/** @brief The filters of the glasses (jo_3d_stereo_glasses: the left eye, then the right eye) */
static const unsigned char                  __jo_stereo_filters[JO_STEREO_GLASSES_COUNT][JO_STEREO_EYES] =
{
    {JO_STEREO_SEES_RED, JO_STEREO_SEES_GREEN | JO_STEREO_SEES_BLUE},
    {JO_STEREO_SEES_GREEN | JO_STEREO_SEES_BLUE, JO_STEREO_SEES_RED},
    {JO_STEREO_SEES_GREEN, JO_STEREO_SEES_RED | JO_STEREO_SEES_BLUE},
    {JO_STEREO_SEES_RED | JO_STEREO_SEES_BLUE, JO_STEREO_SEES_GREEN},
    {JO_STEREO_SEES_RED | JO_STEREO_SEES_GREEN, JO_STEREO_SEES_BLUE},
    {JO_STEREO_SEES_BLUE, JO_STEREO_SEES_RED | JO_STEREO_SEES_GREEN},
    {JO_STEREO_SEES_RED, JO_STEREO_SEES_GREEN},
    {JO_STEREO_SEES_GREEN, JO_STEREO_SEES_RED}
};
/** @brief The components seen by each eye (by window: JO_3D_STEREO_RIGHT_WINDOW, JO_3D_STEREO_LEFT_WINDOW) */
static unsigned char                        __jo_stereo_seen[JO_STEREO_EYES] = {JO_STEREO_SEES_GREEN | JO_STEREO_SEES_BLUE, JO_STEREO_SEES_RED};
static int                                  __jo_stereo_eye_distance = JO_STEREO_DEFAULT_EYE_DISTANCE;
static int                                  __jo_stereo_screen_distance = JO_STEREO_DEFAULT_SCREEN_DISTANCE;
/** @brief The sprite that keeps the VRAM of the copies, the last sprite tinted */
static int                                  __jo_stereo_reserve_id = -1;
/** @brief The textures tinted (VRAM units, first and end), the copy of each eye: unit + delta */
static unsigned short                       __jo_stereo_first;
static unsigned short                       __jo_stereo_end;
static unsigned short                       __jo_stereo_delta[JO_STEREO_EYES];
/** @brief The tinted copies of the tables of the 3D light (VRAM units) */
static unsigned short                       __jo_stereo_light[JO_STEREO_EYES];
static unsigned short                       __jo_stereo_gouraud_cache[JO_STEREO_GOURAUD_CACHE];
static unsigned short                       __jo_stereo_gouraud_frame[JO_STEREO_GOURAUD_CACHE];
static unsigned short                       __jo_stereo_frame;
/** @brief The windows 1 and 2 and the windows apart before the stereoscopy */
static jo_vdp1_window                       __jo_stereo_saved_windows[JO_3D_STEREO_SCREEN_WINDOW];
static bool                                 __jo_stereo_saved_apart;

#ifdef JO_PC
static bool                                 __jo_stereo_whole_eyes = false;
#endif

static  __jo_force_inline unsigned int      jo_stereo_gain(const unsigned int component)
{
#ifdef JO_PC
    if (__jo_stereo_whole_eyes)
        return (component);
#endif
    return (component + ((component * (JO_STEREO_COMPONENT_MASK - component)) >> JO_STEREO_GAIN_SHIFT));
}

static  __jo_force_inline unsigned int      jo_stereo_brightness(const unsigned int color)
{
    return ((((color & JO_STEREO_COMPONENT_MASK) * JO_STEREO_RED_WEIGHT) +
             (((color >> JO_STEREO_GREEN_SHIFT) & JO_STEREO_COMPONENT_MASK) * JO_STEREO_GREEN_WEIGHT) +
             (((color >> JO_STEREO_BLUE_SHIFT) & JO_STEREO_COMPONENT_MASK) * JO_STEREO_BLUE_WEIGHT)) >> JO_STEREO_WEIGHT_SHIFT);
}

/** @brief A color of 15 bits seen by an eye (the colors without their MSB: transparent, end codes, kept): the components
 *  of its filter, its brightness when the filter has one component (half color) or always (gray), the others 0
 *  @param color Color
 *  @param seen Components seen by the eye (JO_STEREO_SEES_xxx)
 *  @param colors Colors of the eyes
 */
static  __jo_force_inline unsigned short    jo_stereo_tint(const unsigned short color, const unsigned int seen,
                                                           const jo_3d_stereo_colors colors)
{
    unsigned int                            r;
    unsigned int                            g;
    unsigned int                            b;

    if (!(color & JO_VDP1_MSB_ON))
        return (color);
    if (colors == JO_3D_STEREO_GRAY || (colors == JO_3D_STEREO_HALF_COLOR && (seen & (seen - 1)) == 0))
        r = g = b = jo_stereo_brightness(color);
    else
    {
        r = color & JO_STEREO_COMPONENT_MASK;
        g = (color >> JO_STEREO_GREEN_SHIFT) & JO_STEREO_COMPONENT_MASK;
        b = (color >> JO_STEREO_BLUE_SHIFT) & JO_STEREO_COMPONENT_MASK;
    }
    r = (seen & JO_STEREO_SEES_RED) ? jo_stereo_gain(r) : 0;
    g = (seen & JO_STEREO_SEES_GREEN) ? jo_stereo_gain(g) : 0;
    b = (seen & JO_STEREO_SEES_BLUE) ? jo_stereo_gain(b) : 0;
    return ((unsigned short)(JO_VDP1_MSB_ON | (b << JO_STEREO_BLUE_SHIFT) | (g << JO_STEREO_GREEN_SHIFT) | r));
}

/** @brief A gouraud value for an eye: the components the eye doesn't see never brighter than neutral (the texture has
 *  none of them: a light brighter than neutral would add them) */
static  __jo_force_inline unsigned short    jo_stereo_gouraud(const unsigned short value, const unsigned int seen)
{
    unsigned int                            r;
    unsigned int                            g;
    unsigned int                            b;

    r = value & JO_STEREO_COMPONENT_MASK;
    g = (value >> JO_STEREO_GREEN_SHIFT) & JO_STEREO_COMPONENT_MASK;
    b = (value >> JO_STEREO_BLUE_SHIFT) & JO_STEREO_COMPONENT_MASK;
    if (!(seen & JO_STEREO_SEES_RED))
        r = JO_MIN(r, JO_STEREO_GOURAUD_NEUTRAL);
    if (!(seen & JO_STEREO_SEES_GREEN))
        g = JO_MIN(g, JO_STEREO_GOURAUD_NEUTRAL);
    if (!(seen & JO_STEREO_SEES_BLUE))
        b = JO_MIN(b, JO_STEREO_GOURAUD_NEUTRAL);
    return ((unsigned short)((value & JO_VDP1_MSB_ON) | (b << JO_STEREO_BLUE_SHIFT) | (g << JO_STEREO_GREEN_SHIFT) | r));
}

static  __jo_force_inline volatile unsigned short *jo_stereo_vram(const unsigned int unit)
{
    return ((volatile unsigned short *)(JO_VDP1_VRAM + unit * JO_STEREO_UNIT_BYTES));
}

/** @brief The copies of RGB pixels (or of the colors of a table), tinted for each eye */
static void                                 jo_stereo_tint_colors(const unsigned int unit, const unsigned int bytes)
{
    volatile unsigned short                 *src;
    volatile unsigned short                 *right;
    volatile unsigned short                 *left;
    unsigned short                          color;
    unsigned int                            i;
    unsigned int                            n;

    src = jo_stereo_vram(unit);
    right = jo_stereo_vram(unit + __jo_stereo_delta[JO_3D_STEREO_RIGHT_WINDOW]);
    left = jo_stereo_vram(unit + __jo_stereo_delta[JO_3D_STEREO_LEFT_WINDOW]);
    n = JO_DIV_BY_2(bytes);
    for (JO_ZERO(i); i < n; ++i)
    {
        color = src[i];
        right[i] = jo_stereo_tint(color, __jo_stereo_seen[JO_3D_STEREO_RIGHT_WINDOW], __jo_stereo_colors);
        left[i] = jo_stereo_tint(color, __jo_stereo_seen[JO_3D_STEREO_LEFT_WINDOW], __jo_stereo_colors);
    }
}

/** @brief The copies of the indexes of a texture (its colors are in a table) */
static void                                 jo_stereo_copy(const unsigned int unit, const unsigned int bytes)
{
    jo_memcpy((void *)jo_stereo_vram(unit + __jo_stereo_delta[JO_3D_STEREO_RIGHT_WINDOW]), (const void *)jo_stereo_vram(unit), bytes);
    jo_memcpy((void *)jo_stereo_vram(unit + __jo_stereo_delta[JO_3D_STEREO_LEFT_WINDOW]), (const void *)jo_stereo_vram(unit), bytes);
}

static void                                 jo_stereo_texture(const int sprite_id)
{
    const jo_texture_definition             *texture;
    unsigned int                            pixels;

    texture = &__jo_sprite_def[sprite_id];
    if (texture->adr < __jo_stereo_first || texture->adr >= __jo_stereo_end)
        return;
    pixels = (unsigned int)texture->width * texture->height;
    if (__jo_sprite_pic[sprite_id].color_mode == JO_VDP1_TEXTURE_SIZE_SHIFT_32K_COLORS)
        jo_stereo_tint_colors(texture->adr, JO_MULT_BY_2(pixels));
    else if (__jo_sprite_pic[sprite_id].color_mode == JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS && __jo_sprite_lut[sprite_id] != 0)
    {
        jo_stereo_copy(texture->adr, JO_DIV_BY_2(pixels));
        jo_stereo_tint_colors(__jo_sprite_lut[sprite_id], JO_STEREO_LUT_BYTES);
    }
}

static void                                 jo_stereo_tint_textures(void)
{
    int                                     i;

    for (JO_ZERO(i); i < __jo_stereo_reserve_id; ++i)
        jo_stereo_texture(i);
}

/** @brief The tables of the 3D light for each eye (the light can change at each frame) */
static void                                 jo_stereo_tint_light(const unsigned char * const seen)
{
    volatile unsigned short                 *src;
    volatile unsigned short                 *right;
    volatile unsigned short                 *left;
    unsigned short                          value;
    unsigned int                            i;

    src = (volatile unsigned short *)(JO_VDP1_VRAM + JO_VDP1_LIGHT_TABLE_OFFSET);
    right = jo_stereo_vram(JO_SHARED(__jo_stereo_light[JO_3D_STEREO_RIGHT_WINDOW]));
    left = jo_stereo_vram(JO_SHARED(__jo_stereo_light[JO_3D_STEREO_LEFT_WINDOW]));
    for (JO_ZERO(i); i < JO_STEREO_LIGHT_TABLES * JO_STEREO_GOURAUD_WORDS; ++i)
    {
        value = src[i];
        right[i] = jo_stereo_gouraud(value, seen[JO_3D_STEREO_RIGHT_WINDOW]);
        left[i] = jo_stereo_gouraud(value, seen[JO_3D_STEREO_LEFT_WINDOW]);
    }
}

/** @brief A gouraud table of the textures area (the tables of the meshes) for each eye, once per frame */
static void                                 jo_stereo_tint_gouraud(const unsigned int unit, const unsigned int right_delta,
                                                                   const unsigned int left_delta, const unsigned char * const seen)
{
    volatile unsigned short                 *src;
    volatile unsigned short                 *right;
    volatile unsigned short                 *left;
    unsigned short                          value;
    unsigned int                            slot;
    unsigned int                            i;

    slot = unit & (JO_STEREO_GOURAUD_CACHE - 1);
    if (__jo_stereo_gouraud_cache[slot] == unit && __jo_stereo_gouraud_frame[slot] == __jo_stereo_frame)
        return;
    __jo_stereo_gouraud_cache[slot] = (unsigned short)unit;
    __jo_stereo_gouraud_frame[slot] = __jo_stereo_frame;
    src = jo_stereo_vram(unit);
    right = jo_stereo_vram(unit + right_delta);
    left = jo_stereo_vram(unit + left_delta);
    for (JO_ZERO(i); i < JO_STEREO_GOURAUD_WORDS; ++i)
    {
        value = src[i];
        right[i] = jo_stereo_gouraud(value, seen[JO_3D_STEREO_RIGHT_WINDOW]);
        left[i] = jo_stereo_gouraud(value, seen[JO_3D_STEREO_LEFT_WINDOW]);
    }
}

/** @brief The commands of the eyes: the mesh for the left eye, the tinted textures, colors and gouraud tables */
static void                                 jo_stereo_pass(jo_vdp1_command * const commands, const unsigned short * const windows,
                                                           const unsigned int count)
{
    const jo_3d_stereo_colors               colors = JO_SHARED(__jo_stereo_colors);
    const unsigned int                      first = JO_SHARED(__jo_stereo_first);
    const unsigned int                      end = JO_SHARED(__jo_stereo_end);
    const unsigned int                      light = JO_DIV_BY_8(JO_VDP1_LIGHT_TABLE_OFFSET);
    unsigned int                            delta[JO_STEREO_EYES];
    unsigned int                            light_copy[JO_STEREO_EYES];
    unsigned char                           seen[JO_STEREO_EYES];
    jo_vdp1_command                         *cmd;
    unsigned int                            window;
    unsigned int                            function;
    unsigned int                            mode;
    unsigned int                            k;

    delta[JO_3D_STEREO_RIGHT_WINDOW] = JO_SHARED(__jo_stereo_delta[JO_3D_STEREO_RIGHT_WINDOW]);
    delta[JO_3D_STEREO_LEFT_WINDOW] = JO_SHARED(__jo_stereo_delta[JO_3D_STEREO_LEFT_WINDOW]);
    light_copy[JO_3D_STEREO_RIGHT_WINDOW] = JO_SHARED(__jo_stereo_light[JO_3D_STEREO_RIGHT_WINDOW]);
    light_copy[JO_3D_STEREO_LEFT_WINDOW] = JO_SHARED(__jo_stereo_light[JO_3D_STEREO_LEFT_WINDOW]);
    seen[JO_3D_STEREO_RIGHT_WINDOW] = JO_SHARED(__jo_stereo_seen[JO_3D_STEREO_RIGHT_WINDOW]);
    seen[JO_3D_STEREO_LEFT_WINDOW] = JO_SHARED(__jo_stereo_seen[JO_3D_STEREO_LEFT_WINDOW]);
    ++__jo_stereo_frame;
    jo_stereo_tint_light(seen);
    for (JO_ZERO(k), cmd = commands; k < count; ++k, ++cmd)
    {
        window = windows[k];
        function = cmd->ctrl & JO_STEREO_FUNCTION_MASK;
        if (window > JO_3D_STEREO_LEFT_WINDOW || function > JO_VDP1_CMD_LINE)
            continue;
#ifdef JO_PC
        if (__jo_stereo_whole_eyes)
            cmd->pmod |= window == JO_3D_STEREO_LEFT_WINDOW ? JO_PC_SECOND_EYE : JO_PC_FIRST_EYE;
        else
#endif
        if (window == JO_3D_STEREO_LEFT_WINDOW)
            cmd->pmod |= JO_VDP1_MESH;
        mode = cmd->pmod & JO_VDP1_COLOR_MODE_MASK;
        if (function <= JO_VDP1_CMD_DISTORTED_SPRITE)
        {
            if ((mode == JO_VDP1_COLOR_MODE_RGB || mode == JO_VDP1_COLOR_MODE_16_LOOKUP) && cmd->srca >= first && cmd->srca < end)
                cmd->srca += (unsigned short)delta[window];
            if (mode == JO_VDP1_COLOR_MODE_16_LOOKUP && cmd->colr >= first && cmd->colr < end)
                cmd->colr += (unsigned short)delta[window];
        }
        else if (mode == JO_VDP1_COLOR_MODE_RGB)
            cmd->colr = jo_stereo_tint(cmd->colr, seen[window], colors);
        if ((cmd->pmod & JO_VDP1_COLOR_CALC_GOURAUD) && cmd->grda != 0)
        {
            if (cmd->grda >= light && cmd->grda < light + JO_STEREO_LIGHT_TABLES)
                cmd->grda = (unsigned short)(light_copy[window] + cmd->grda - light);
            else if (cmd->grda >= first && cmd->grda < end)
            {
                jo_stereo_tint_gouraud(cmd->grda, delta[JO_3D_STEREO_RIGHT_WINDOW], delta[JO_3D_STEREO_LEFT_WINDOW], seen);
                cmd->grda += (unsigned short)delta[window];
            }
        }
    }
}

bool                                        jo_3d_stereo_enable(const jo_3d_stereo_colors colors)
{
    jo_img                                  reserve;
    unsigned int                            next;
    unsigned int                            span;
    int                                     i;

    __jo_stereo_colors = colors;
    if (__jo_stereo_on)
    {
        jo_stereo_tint_textures();
        return (true);
    }
#ifdef JO_PC
    __jo_stereo_whole_eyes = __jo_pc_whole_eyes();
#endif
    // (the next texture: after the last one, the start of the copies)
    next = JO_VDP1_USER_AREA_END_ADDR - JO_VDP1_VRAM - jo_sprite_free_memory();
    __jo_stereo_first = (unsigned short)JO_DIV_BY_8(JO_VDP1_TEXTURE_DEF_BASE_ADDRESS);
    __jo_stereo_end = (unsigned short)JO_DIV_BY_8(next);
    span = __jo_stereo_end - __jo_stereo_first;
    reserve.width = JO_STEREO_RESERVE_WIDTH;
    reserve.height = (unsigned short)((JO_STEREO_EYES * span * JO_STEREO_UNIT_BYTES +
                                       JO_STEREO_EYES * JO_STEREO_LIGHT_TABLES * JO_STEREO_UNIT_BYTES) / JO_STEREO_RESERVE_LINE_BYTES);
    reserve.data = JO_NULL;
    if (jo_sprite_free_memory() < (unsigned int)reserve.height * JO_STEREO_RESERVE_LINE_BYTES)
        return (false);
    __jo_stereo_reserve_id = jo_sprite_add(&reserve);
    if (__jo_stereo_reserve_id < 0)
        return (false);
    if (__jo_sprite_def[__jo_stereo_reserve_id].adr != __jo_stereo_end)
    {
        jo_sprite_free_from(__jo_stereo_reserve_id);
        __jo_stereo_reserve_id = -1;
        return (false);
    }
    __jo_stereo_delta[JO_3D_STEREO_RIGHT_WINDOW] = (unsigned short)span;
    __jo_stereo_delta[JO_3D_STEREO_LEFT_WINDOW] = (unsigned short)(JO_STEREO_EYES * span);
    __jo_stereo_light[JO_3D_STEREO_RIGHT_WINDOW] = (unsigned short)(__jo_stereo_end + JO_STEREO_EYES * span);
    __jo_stereo_light[JO_3D_STEREO_LEFT_WINDOW] = (unsigned short)(__jo_stereo_light[JO_3D_STEREO_RIGHT_WINDOW] + JO_STEREO_LIGHT_TABLES);
    for (JO_ZERO(i); i < JO_STEREO_GOURAUD_CACHE; ++i)
        __jo_stereo_gouraud_frame[i] = (unsigned short)(__jo_stereo_frame - 1);
    jo_stereo_tint_textures();
    for (i = JO_3D_STEREO_LEFT_WINDOW; i <= JO_3D_STEREO_SCREEN_WINDOW; ++i)
    {
        __jo_stereo_saved_windows[i - JO_3D_STEREO_LEFT_WINDOW] = __jo_vdp1_windows[i];
        __jo_vdp1_windows[i] = __jo_vdp1_windows[JO_3D_STEREO_RIGHT_WINDOW];
    }
    __jo_vdp1_view_changed = true;
    __jo_stereo_saved_apart = __jo_vdp1_windows_apart;
    jo_3d_set_windows_apart(true);
    __jo_stereo_on = true;
    __jo_pc_glasses(__jo_stereo_seen[JO_3D_STEREO_RIGHT_WINDOW], __jo_stereo_seen[JO_3D_STEREO_LEFT_WINDOW]);
    __jo_vdp1_frame_pass = jo_stereo_pass;
    return (true);
}

void                                        jo_3d_stereo_disable(void)
{
    int                                     i;

    if (!__jo_stereo_on)
        return;
    __jo_stereo_on = false;
    __jo_pc_glasses(0, 0);
    __jo_vdp1_frame_pass = JO_NULL;
    for (JO_ZERO(i); i < JO_VDP1_WINDOW_COUNT; ++i)
        JO_ZERO(__jo_vdp1_window_shift_x[i]);
    for (i = JO_3D_STEREO_LEFT_WINDOW; i <= JO_3D_STEREO_SCREEN_WINDOW; ++i)
        __jo_vdp1_windows[i] = __jo_stereo_saved_windows[i - JO_3D_STEREO_LEFT_WINDOW];
    __jo_vdp1_view_changed = true;
    jo_3d_set_windows_apart(__jo_stereo_saved_apart);
    jo_3d_select_window(JO_3D_NEAR_WINDOW);
    if (__jo_stereo_reserve_id == jo_get_last_sprite_id())
        jo_sprite_free_from(__jo_stereo_reserve_id);
    __jo_stereo_reserve_id = -1;
}

bool                                        jo_3d_stereo_is_enabled(void)
{
    return (__jo_stereo_on);
}

void                                        jo_3d_stereo_set_colors(const jo_3d_stereo_colors colors)
{
    __jo_stereo_colors = colors;
    if (__jo_stereo_on)
        jo_stereo_tint_textures();
}

void                                        jo_3d_stereo_set_glasses(const jo_3d_stereo_glasses glasses)
{
    const unsigned int                      g = (unsigned int)glasses < JO_STEREO_GLASSES_COUNT ? (unsigned int)glasses : 0;

    __jo_stereo_seen[JO_3D_STEREO_LEFT_WINDOW] = __jo_stereo_filters[g][JO_STEREO_LEFT_FILTER];
    __jo_stereo_seen[JO_3D_STEREO_RIGHT_WINDOW] = __jo_stereo_filters[g][JO_STEREO_RIGHT_FILTER];
    if (__jo_stereo_on)
        jo_stereo_tint_textures();
#ifdef JO_PC
    if (__jo_stereo_on)
        __jo_pc_glasses(__jo_stereo_seen[JO_3D_STEREO_RIGHT_WINDOW], __jo_stereo_seen[JO_3D_STEREO_LEFT_WINDOW]);
#endif
}

void                                        jo_3d_stereo_set_depth(const int eye_distance, const int screen_distance)
{
    __jo_stereo_eye_distance = JO_MAX(eye_distance, 0);
    __jo_stereo_screen_distance = JO_MAX(screen_distance, 1);
}

void                                        jo_3d_stereo_update_texture(const int sprite_id)
{
    if (__jo_stereo_on && sprite_id >= 0 && sprite_id < __jo_stereo_reserve_id)
        jo_stereo_texture(sprite_id);
}

/** @brief The polygon of the transparent color in the mesh, the first drawing of the left eye: the pixels of the left
 *  eye cleared (the right eye drawn on all the pixels before)
 *  @param shift Shift of the left eye (its local coordinates)
 */
static void                                 jo_stereo_clear_left_pixels(const short shift)
{
    jo_vdp1_command                         *cmd;

    cmd = __jo_vdp1_add_first_command();
    if (cmd == JO_NULL)
        return;
    cmd->ctrl = JO_VDP1_CMD_POLYGON;
    cmd->pmod = JO_STEREO_CLEAR_MODE;
    JO_ZERO(cmd->colr);
    cmd->xa = (short)-shift;
    cmd->ya = 0;
    cmd->xb = (short)(__jo_vdp1_system_clip_right - shift);
    cmd->yb = 0;
    cmd->xc = cmd->xb;
    cmd->yc = __jo_vdp1_system_clip_bottom;
    cmd->xd = cmd->xa;
    cmd->yd = __jo_vdp1_system_clip_bottom;
}

void                                        jo_3d_stereo_draw(void (*draw)(void))
{
    jo_fixed                                half;
    short                                   shift;

    if (!__jo_stereo_on)
    {
        draw();
        return;
    }
#ifdef JO_PC
    if (__jo_stereo_whole_eyes != __jo_pc_whole_eyes())
    {
        __jo_stereo_whole_eyes = !__jo_stereo_whole_eyes;
        jo_stereo_tint_textures();
    }
#endif
    half = JO_DIV_BY_2(JO_INT_TO_FIXED(__jo_stereo_eye_distance));
    // (a point at the screen distance, straight ahead: drawn at +shift by the left eye, -shift by the right eye)
    shift = (short)JO_FIXED_TO_INT(jo_fixed_div(jo_fixed_mult(half, jo_3d_get_projection_distance()),
                                                JO_INT_TO_FIXED(__jo_stereo_screen_distance)) + JO_FIXED_1_DIV_2);
    __jo_vdp1_window_shift_x[JO_3D_STEREO_RIGHT_WINDOW] = shift;
    __jo_vdp1_window_shift_x[JO_3D_STEREO_LEFT_WINDOW] = (short)-shift;
    jo_3d_select_window(JO_3D_STEREO_RIGHT_WINDOW);
    jo_3d_push_matrix();
    {
        jo_3d_translate_matrix_fixed(-half, JO_FIXED_0, JO_FIXED_0);
        draw();
    }
    jo_3d_pop_matrix();
    jo_3d_select_window(JO_3D_STEREO_LEFT_WINDOW);
#ifdef JO_PC
    if (!__jo_stereo_whole_eyes)
#endif
    jo_stereo_clear_left_pixels((short)-shift);
    jo_3d_push_matrix();
    {
        jo_3d_translate_matrix_fixed(half, JO_FIXED_0, JO_FIXED_0);
        draw();
    }
    jo_3d_pop_matrix();
    jo_3d_select_window(JO_3D_STEREO_SCREEN_WINDOW);
}

#endif /* !JO_COMPILE_WITH_3D_SUPPORT && !JO_COMPILE_WITH_3D_STEREO_SUPPORT */

/*
** END OF FILE
*/
