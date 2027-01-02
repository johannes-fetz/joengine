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
#include "jo/tate.h"
#include "jo/tools.h"
#include "jo/vdp1_command_pipeline.h"
#include "jo/colors.h"
#include "jo/malloc.h"
#include "jo/fs.h"
#include "jo/image.h"
#include "jo/palette.h"
#include "jo/vdp2.h"
#include "jo/sprites.h"
#include "jo/math.h"
#include "jo/list.h"
#include "jo/3d.h"
#include "internal/vdp1_command_pipeline.h"
#include "internal/sprites.h"
#include "internal/3d.h"
#include "jo/model.h"
#include "internal/model.h"

/*
** MACROS
*/

/*
** GLOBALS
*/

jo_sprite_attributes    __jo_sprite_attributes = {0, 0, 0, 0, JO_NO_ZOOM, JO_NO_ZOOM, JO_VDP1_NO_WINDOW, 0};
jo_pos3D                __jo_sprite_pos = {0, 0, 120};
jo_texture_definition   __jo_sprite_def[JO_MAX_SPRITE] __attribute__((aligned(4), used, externally_visible));
jo_picture_definition   __jo_sprite_pic[JO_MAX_SPRITE];
/* The sprite has VDP1 end codes (see jo_sprite_add_end_codes()) */
/* (read by the assembly polygon loop of 3d.c: kept with its name by the link time optimization) */
bool                    __jo_sprite_end_codes[JO_MAX_SPRITE] __attribute__((used, externally_visible));
/* Color lookup table of a 16 colors texture (VRAM address / 8, see jo_sprite_add_4bits_lut()), 0: none */
unsigned short          __jo_sprite_lut[JO_MAX_SPRITE];
/* Mean color of the pixels of a texture with smaller copies (set by jo_3d_set_texture_mipmaps() in 3d.c), 0: unknown. A
   polygon with the texture seen as a thin line is drawn with it (see jo_3d_emit_sliver()) */
unsigned short          __jo_sprite_mean_color[JO_MAX_SPRITE];
/* The anchor of each sprite (see jo_sprite_set_anchor()) */
jo_sprite_anchor        *__jo_sprite_anchors = JO_NULL;
/* Gouraud tables of jo_set_gouraud_shading_colors() (see JO_SPRITE_GOURAUD_OFFSET in internal/sprites.h) */
int                     __jo_gouraud_shading_runtime_index = -1;
int                     __jo_gouraud_shading_set = 0;
#ifdef JO_COMPILE_WITH_SPRITE_HASHTABLE
int				        __jo_hash_table[JO_MAX_SPRITE];
#endif
static int				__jo_sprite_addr = 0;
static int				__jo_sprite_id = -1;

/** @brief The widest texture in the size word of a VDP1 command (the width by 8 on 6 bits) */
# define JO_SPRITE_MAX_WIDTH                (504)

/** @brief The smallest texture, for a color lookup table alone (see jo_sprite_add_lut()) */
# define JO_SPRITE_LUT_WIDTH                (8)

/** @brief Bytes of the pixels of a texture: pixels x 4 >> color mode (JO_VDP1_TEXTURE_SIZE_SHIFT_xxx, 0 to 3)
 *  @param pixels Width x height
 *  @param color_mode Shift of its color mode
 *  @return Bytes
 *  @remarks Constant shifts: a shift by a variable is a call to a routine of the compiler on the SH-2
 */
static  __jo_force_inline unsigned int  jo_sprite_texture_bytes(const unsigned int pixels, const unsigned int color_mode)
{
    unsigned int                        bytes;

    bytes = JO_MULT_BY_4(pixels);
    if (color_mode & 2)
        bytes >>= 2;
    if (color_mode & 1)
        bytes >>= 1;
    return (bytes);
}

static  __jo_force_inline unsigned int	__jo_get_next_sprite_address(const unsigned int sprite_address, const unsigned int sprite_width,
        const unsigned int sprite_height, const unsigned int sprite_color_mode)
{
    return ((sprite_address) + ((jo_sprite_texture_bytes((sprite_width) * (sprite_height), sprite_color_mode) + 0x1f) & 0x7ffe0));
}

int                         jo_sprite_usage_percent(void)
{
    jo_texture_definition   *texture;
    int                     mem_free;

    if (!__jo_sprite_addr)
        return (0);
    texture = &__jo_sprite_def[__jo_sprite_id];
    mem_free = JO_VDP1_USER_AREA_END_ADDR - (JO_VDP1_VRAM + __jo_get_next_sprite_address(JO_MULT_BY_8(texture->adr),
               texture->width,
               texture->height,
               __jo_sprite_pic[__jo_sprite_id].color_mode));
    return (JO_PERCENT_USED(JO_VDP1_USER_AREA_SIZE, mem_free));
}

unsigned int                jo_sprite_free_memory(void)
{
    jo_texture_definition   *texture;
    unsigned int            next;

    if (!__jo_sprite_addr)
        return (JO_VDP1_USER_AREA_END_ADDR - (JO_VDP1_VRAM + JO_VDP1_TEXTURE_DEF_BASE_ADDRESS));
    texture = &__jo_sprite_def[__jo_sprite_id];
    next = JO_VDP1_VRAM + __jo_get_next_sprite_address(JO_MULT_BY_8(texture->adr), texture->width, texture->height,
                                                       __jo_sprite_pic[__jo_sprite_id].color_mode);
    return (next < JO_VDP1_USER_AREA_END_ADDR ? JO_VDP1_USER_AREA_END_ADDR - next : 0);
}

int                     jo_get_last_sprite_id(void)
{
    return (__jo_sprite_id);
}

JO_LOW_WORK_RAM_CODE
void                    jo_sprite_init(void)
{
#ifdef JO_COMPILE_WITH_SPRITE_HASHTABLE
    register int		i;
#endif

#ifdef JO_DEBUG
    if (!JO_IS_ARRAY_INSIDE_USER_RAM_AREA(__jo_sprite_def) ||
# ifdef JO_COMPILE_WITH_SPRITE_HASHTABLE
        !JO_IS_ARRAY_INSIDE_USER_RAM_AREA(__jo_hash_table) ||
# endif
        !JO_IS_ARRAY_INSIDE_USER_RAM_AREA(__jo_sprite_pic))
    {
        jo_core_error("Please reduce JO_GLOBAL_MEMORY_SIZE_FOR_MALLOC");
        jo_goto_boot_menu();
        return ;
    }
#endif
    __jo_sprite_id = -1;
#ifdef JO_COMPILE_WITH_SPRITE_HASHTABLE
    for (JO_ZERO(i); i < JO_MAX_SPRITE; ++i)
        JO_ZERO(__jo_hash_table[i]);
#endif
}

#ifdef JO_COMPILE_WITH_SPRITE_HASHTABLE
int				jo_sprite_name2id(const char * const restrict filename)
{
    register int		i;
    int					hash;

#ifdef JO_DEBUG
    if (filename == JO_NULL)
    {
        jo_core_error("filename is null");
        return (-1);
    }
#endif
    hash = jo_4_char_hash(filename);
    for (JO_ZERO(i); i <= __jo_sprite_id; ++i)
        if (__jo_hash_table[i] == hash)
            return (i);
    return (-1);
}
#endif

int				            __jo_sprite_replace(const jo_img * const img, const int sprite_id, const jo_sprite_copy copy)
{
    jo_texture_definition   *texture;
    jo_picture_definition   *picture;
    void                    *vram;
    unsigned int            size;

    texture = &__jo_sprite_def[sprite_id];
    picture = &__jo_sprite_pic[sprite_id];
#ifdef JO_DEBUG
    if (img == JO_NULL)
    {
        jo_core_error("img is null");
        return (sprite_id);
    }
    if (sprite_id > __jo_sprite_id)
    {
        jo_core_error("Invalid sprite_id");
        return (sprite_id);
    }
    if (texture->width != img->width)
    {
        jo_core_error("Width doesn't match (%d != %d)", (int)texture->width, (int)img->width);
        return (sprite_id);
    }
    if (texture->height != img->height)
    {
        jo_core_error("Height doesn't match (%d != %d)", (int)texture->height, (int)img->height);
        return (sprite_id);
    }
#endif
    vram = (void *)(JO_VDP1_VRAM + JO_MULT_BY_8(texture->adr));
    size = jo_sprite_texture_bytes(texture->width * texture->height, picture->color_mode);
    if (copy == JO_SPRITE_COPY_WAIT)
        jo_dma_copy(img->data, vram, size);
    else if (copy == JO_SPRITE_COPY_BACKGROUND || !__jo_vdp1_copy_texture(img->data, vram, size))
        jo_dma_copy_async(img->data, vram, size);
    picture->data = vram;
    __jo_sprite_end_codes[sprite_id] = false;
    __jo_sprite_mean_color[sprite_id] = 0;
#ifdef JO_COMPILE_WITH_3D_SUPPORT
#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
    __jo_3d_fog_forget_texture(sprite_id);
#endif
    __jo_3d_tile_cache_forget(sprite_id);
    if (__jo_sprite_quad != JO_NULL && __jo_sprite_quad[sprite_id] != JO_NULL)
        jo_3d_free_sprite_quad(sprite_id);
#endif // JO_COMPILE_WITH_3D_SUPPORT
    return (sprite_id);
}

int				            jo_sprite_replace(const jo_img * const img, const int sprite_id)
{
    return (__jo_sprite_replace(img, sprite_id, JO_SPRITE_COPY_WAIT));
}

/** @brief Add a sprite in the VRAM after the last one
 *  @param prefix Bytes kept free before the pixels (a multiple of 32: the color lookup table of a 16 colors texture, see
 *  jo_sprite_add_4bits_lut()), freed with the sprite
 */
JO_LOW_WORK_RAM_CODE
static int                  __internal_jo_sprite_add_prefix(void * const data, const unsigned short width, const unsigned short height,
                                                            const unsigned short cmode, const unsigned int prefix)
{
    jo_texture_definition   *texture;
    jo_picture_definition   *picture;
    unsigned int            pixels;

    if ((__jo_sprite_id + 1) >= JO_MAX_SPRITE)
    {
#ifdef JO_DEBUG
        jo_core_error("Too many sprites: raise JO_MAX_SPRITE (%d) in the makefile", JO_MAX_SPRITE);
#endif
        return (-1);
    }
#ifdef JO_DEBUG
    // (out of the size word of the VDP1 commands: a width of 512 was 0. A height over 255 is kept: the engine stores tiles
    // and tables one under the other in a sprite, drawn by parts)
    if (width == 0 || height == 0 || width > JO_SPRITE_MAX_WIDTH)
    {
        jo_core_error("Sprite of %dx%d: the width from 8 to %d", (int)width, (int)height, JO_SPRITE_MAX_WIDTH);
        return (-1);
    }
#endif
    if (!__jo_sprite_addr)
        __jo_sprite_addr = JO_VDP1_TEXTURE_DEF_BASE_ADDRESS;
    else
    {
        texture = &__jo_sprite_def[__jo_sprite_id];
        picture = &__jo_sprite_pic[__jo_sprite_id];
        __jo_sprite_addr = __jo_get_next_sprite_address(JO_MULT_BY_8(texture->adr),
                           texture->width,
                           texture->height,
                           picture->color_mode);
    }
    pixels = (unsigned int)width * height;
    // Not enough VDP1 VRAM for the texture (1M pixels or more: 512 KB or more in any color mode. __jo_get_next_sprite_address()
    // masks the size to the 512 KB of the VRAM, so a texture of 512 KB or more would pass as a small one and its copy would
    // overwrite what follows)
    if (pixels >= 0x100000 ||
        JO_VDP1_VRAM + __jo_get_next_sprite_address(__jo_sprite_addr + prefix, width, height, cmode) > JO_VDP1_USER_AREA_END_ADDR ||
        jo_sprite_texture_bytes(pixels, cmode) > JO_VDP1_USER_AREA_END_ADDR - (JO_VDP1_VRAM + __jo_sprite_addr + prefix))
    {
#ifdef JO_DEBUG
        jo_core_error("Out of sprite memory (%dx%d)", width, height);
#endif
        if (__jo_sprite_id < 0)
            JO_ZERO(__jo_sprite_addr);
        return (-1);
    }
#ifdef JO_COMPILE_WITH_3D_SUPPORT
    // (the tiles made by the engine after the sprites: given back where the texture goes)
    __jo_3d_tile_cache_give_back(__jo_get_next_sprite_address(__jo_sprite_addr + prefix, width, height, cmode));
#endif
    ++__jo_sprite_id;

    texture = &__jo_sprite_def[__jo_sprite_id];
    texture->width = width;
    texture->height = height;
    texture->adr = JO_DIV_BY_8(__jo_sprite_addr + prefix);
    texture->size = JO_SPRITE_SIZE_WORD(width, height);

    picture = &__jo_sprite_pic[__jo_sprite_id];
    picture->color_mode = cmode;
    picture->index = __jo_sprite_id;
    __jo_sprite_end_codes[__jo_sprite_id] = false;
    __jo_sprite_lut[__jo_sprite_id] = 0;
    __jo_sprite_mean_color[__jo_sprite_id] = 0;
#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
    __jo_3d_fog_forget_texture(__jo_sprite_id);
#endif
    if (__jo_sprite_anchors != JO_NULL)
    {
        JO_ZERO(__jo_sprite_anchors[__jo_sprite_id].x);
        JO_ZERO(__jo_sprite_anchors[__jo_sprite_id].y);
    }
    picture->data = (void *)(JO_VDP1_VRAM + JO_MULT_BY_8(texture->adr));

    if (data != JO_NULL)
        jo_dma_copy(data, picture->data, jo_sprite_texture_bytes(pixels, cmode));

    return (__jo_sprite_id);
}

/** @brief The size of the last sprite of __jo_sprite_use_table(): what is left of the memory of the sprites */
# define JO_SPRITE_REST_WIDTH               (JO_SPRITE_MAX_WIDTH)

void                        __jo_sprite_use_table(const jo_texture_definition * const table)
{
    jo_texture_definition   *texture;
    unsigned int            end;
    unsigned int            i;

    end = JO_VDP1_TEXTURE_DEF_BASE_ADDRESS;
    for (JO_ZERO(i); i + 1 < JO_MAX_SPRITE; ++i)
    {
        texture = &__jo_sprite_def[i];
        // (the size word of an entry says its size again: the first one that is wrong is after the table)
        if (table[i].width == 0 || table[i].height == 0 || table[i].size != JO_SPRITE_SIZE_WORD(table[i].width, table[i].height))
            break;
        end = JO_MAX(end, __jo_get_next_sprite_address(JO_MULT_BY_8(table[i].adr), table[i].width, table[i].height, JO_VDP1_TEXTURE_SIZE_SHIFT_32K_COLORS));
        if (texture->adr == table[i].adr && texture->size == table[i].size)
            continue;
        *texture = table[i];
        __jo_sprite_pic[i].index = (unsigned short)i;
        __jo_sprite_pic[i].color_mode = JO_VDP1_TEXTURE_SIZE_SHIFT_32K_COLORS;
        __jo_sprite_pic[i].data = (void *)(JO_VDP1_VRAM + JO_MULT_BY_8(table[i].adr));
#ifdef JO_COMPILE_WITH_3D_SUPPORT
        __jo_3d_tile_cache_forget((int)i);
#endif
    }
    if (__jo_sprite_id == (int)i)
        return;
    // (the memory after the textures is the one of the game, its color tables for instance: nothing of the engine there)
    end = JO_MIN(end, JO_VDP1_USER_AREA_END_ADDR - JO_VDP1_VRAM);
    texture = &__jo_sprite_def[i];
    texture->width = JO_SPRITE_REST_WIDTH;
    texture->height = (unsigned short)((JO_VDP1_USER_AREA_END_ADDR - JO_VDP1_VRAM - end) / (JO_SPRITE_REST_WIDTH * sizeof(jo_color)) + 1);
    texture->adr = (unsigned short)JO_DIV_BY_8(end);
    texture->size = 0;
    __jo_sprite_pic[i].index = (unsigned short)i;
    __jo_sprite_pic[i].color_mode = JO_VDP1_TEXTURE_SIZE_SHIFT_32K_COLORS;
    __jo_sprite_id = (int)i;
    __jo_sprite_addr = (int)end;
}

static  __jo_force_inline int __internal_jo_sprite_add(void * const data, const unsigned short width, const unsigned short height,
                                                       const unsigned short cmode)
{
    return (__internal_jo_sprite_add_prefix(data, width, height, cmode, 0));
}

int				jo_sprite_add(const jo_img * const img)
{
#ifdef JO_DEBUG
    if (img == JO_NULL)
    {
        jo_core_error("img is null");
        return (-1);
    }
#endif
    return __internal_jo_sprite_add(img->data, img->width, img->height, JO_VDP1_TEXTURE_SIZE_SHIFT_32K_COLORS);
}

JO_LOW_WORK_RAM_CODE
int                         __jo_sprite_add_4bits(const void * const pixels, const unsigned short width, const unsigned short height,
                                                  const unsigned short lut)
{
    int                     id;

    id = __internal_jo_sprite_add((void *)pixels, width, height, JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS);
    if (id >= 0)
        __jo_sprite_lut[id] = lut;
    return (id);
}

/** @brief The colors of a color lookup table that a texture of 16 colors draws: not its first entry (see-through), not its
 *  last one */
#define JO_LUT_FIRST_COLOR          (1)
#define JO_LUT_LAST_COLOR           (14)
#define JO_LUT_CHANNEL_BITS         (5)
#define JO_LUT_CHANNEL_MAX          (31)

/** @brief A channel of a color with a light, at its place in the color */
static __jo_force_inline int        jo_lut_lit_channel(const jo_color color, const int shift, const int light)
{
    return (JO_MIN(JO_MAX((int)((color >> shift) & JO_LUT_CHANNEL_MAX) + light, 0), JO_LUT_CHANNEL_MAX) << shift);
}

JO_LOW_WORK_RAM_CODE
void                        jo_lut_add_light(jo_color * const lut, const jo_color * const colors, const int r, const int g, const int b)
{
    int                     i;

    for (i = JO_LUT_FIRST_COLOR; i <= JO_LUT_LAST_COLOR; ++i)
        lut[i] = (jo_color)((colors[i] & JO_COLOR_SATURN_MSB) | jo_lut_lit_channel(colors[i], 0, r) |
                            jo_lut_lit_channel(colors[i], JO_LUT_CHANNEL_BITS, g) |
                            jo_lut_lit_channel(colors[i], JO_MULT_BY_2(JO_LUT_CHANNEL_BITS), b));
}

jo_color                    *jo_sprite_add_lut(const jo_color * const colors)
{
    static const unsigned char  pixels[JO_SPRITE_LUT_WIDTH / 2] __attribute__((aligned(4))) = {0};
    int                     id;

    id = jo_sprite_add_4bits_lut(pixels, JO_SPRITE_LUT_WIDTH, 1, colors);
    return (id < 0 ? JO_NULL : jo_sprite_get_lut(id));
}

int                         jo_sprite_add_4bits_lut(const unsigned char * const pixels, const unsigned short width, const unsigned short height,
                                                    const jo_color * const lut)
{
    int                     id;

#ifdef JO_DEBUG
    if (pixels == JO_NULL || lut == JO_NULL)
    {
        jo_core_error("pixels or lut is null");
        return (-1);
    }
#endif
    // The table: 32 bytes just before the pixels, in the place of the sprite (one sprite for both: the tables used a sprite
    // of their own, half of the sprites of a game in 16 colors)
    id = __internal_jo_sprite_add_prefix((void *)pixels, width, height, JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS, 32);
    if (id < 0)
        return (-1);
    __jo_sprite_lut[id] = __jo_sprite_def[id].adr - JO_DIV_BY_8(32);
    jo_dma_copy((void *)lut, (void *)(JO_VDP1_VRAM + JO_MULT_BY_8(__jo_sprite_lut[id])), 32);
    return (id);
}

JO_LOW_WORK_RAM_CODE
int                         jo_sprite_add_image_4bits_lut(const jo_img * const img)
{
    jo_color                lut[16];
    unsigned char           *pixels;
    jo_color                color;
    jo_color                last;
    int                     colors;
    int                     count;
    int                     index;
    int                     high;
    int                     i;
    int                     k;
    int                     id;

#ifdef JO_DEBUG
    if (img == JO_NULL || img->data == JO_NULL)
    {
        jo_core_error("img is null");
        return (-1);
    }
#endif
    if (JO_MOD_POW2(img->width, 8) != 0)
        return (-1);
    count = img->width * img->height;
    pixels = (unsigned char *)jo_malloc(JO_DIV_BY_2(count));
    if (pixels == JO_NULL)
        return (-1);
    // The table: the colors of the image in the order of their first pixel (0: transparent, the entry 0 of the table),
    // and the pixels, 2 per byte, the left pixel in the high bits. In one pass, the color of the previous pixel kept (most
    // pixels have it: the table searched for about 1 pixel in 10; 2 passes and a search per pixel were 5 % of the loading
    // of a 3D game)
    lut[0] = JO_COLOR_Transparent;
    colors = 1;
    last = JO_COLOR_Transparent;
    JO_ZERO(index);
    JO_ZERO(high);
    for (JO_ZERO(i); i < count; ++i)
    {
        color = img->data[i];
        if (color != last)
        {
            last = color;
            JO_ZERO(index);
            if (color != JO_COLOR_Transparent)
            {
                for (index = 1; index < colors && lut[index] != color; ++index)
                    ;
                if (index >= colors)
                {
                    // (more than 14 colors: the image must stay in RGB. The index 15 is never used: it is the end code of
                    // the VDP1 in 16 colors mode when the end codes are enabled, 2 of them on a line of the texture stop
                    // the line)
                    if (colors >= 15)
                    {
                        jo_free(pixels);
                        return (-1);
                    }
                    lut[colors++] = color;
                }
            }
        }
        if (JO_MOD_POW2(i, 2) == 0)
            high = index << 4;
        else
            pixels[JO_DIV_BY_2(i)] = (unsigned char)(high | index);
    }
    for (k = colors; k < 16; ++k)
        lut[k] = JO_COLOR_Transparent;
    id = jo_sprite_add_4bits_lut(pixels, img->width, img->height, lut);
    jo_free(pixels);
    return (id);
}

JO_LOW_WORK_RAM_CODE
int                         jo_sprite_add_4bits_image(const jo_img_4bits * const img)
{
#ifdef JO_DEBUG
    if (img == JO_NULL || img->data == JO_NULL)
    {
        jo_core_error("img is null");
        return (-1);
    }
    if (JO_MOD_POW2(img->width, 8) != 0)
    {
        jo_core_error("The width of a 16 colors sprite (%d) is not a multiple of 8", (int)img->width);
        return (-1);
    }
#endif
    if (JO_MOD_POW2(img->width, 8) != 0)
        return (-1);
    return (__internal_jo_sprite_add(img->data, img->width, img->height, JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS));
}

int                         jo_sprite_add_shape(const unsigned char * const pixels, const unsigned short width, const unsigned short height,
                                                const jo_color color)
{
    jo_color                lut[16] = {0};

    lut[1] = color;
    return (jo_sprite_add_4bits_lut(pixels, width, height, lut));
}

int                         jo_sprite_replace_4bits_image(const jo_img_4bits * const img, const int sprite_id)
{
    jo_raw_img              raw;

#ifdef JO_DEBUG
    if (img == JO_NULL)
    {
        jo_core_error("img is null");
        return (sprite_id);
    }
    if (sprite_id < 0 || __JO_SPRITE_IS_MISSING(sprite_id))
        return (sprite_id);
    if (__jo_sprite_pic[sprite_id].color_mode != JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS)
    {
        jo_core_error("Sprite %d is not a 16 colors sprite", sprite_id);
        return (sprite_id);
    }
#endif
    raw.width = img->width;
    raw.height = img->height;
    raw.data = img->data;
    return (__jo_sprite_replace((const jo_img *)&raw, sprite_id, JO_SPRITE_COPY_WAIT));
}

int                         jo_sprite_replace_8bits_image(const jo_img_8bits * const img, const int sprite_id)
{
    jo_raw_img              raw;

#ifdef JO_DEBUG
    if (img == JO_NULL)
    {
        jo_core_error("img is null");
        return (sprite_id);
    }
    if (sprite_id < 0 || __JO_SPRITE_IS_MISSING(sprite_id))
        return (sprite_id);
    if (__jo_sprite_pic[sprite_id].color_mode != JO_VDP1_TEXTURE_SIZE_SHIFT_256_COLORS)
    {
        jo_core_error("Sprite %d is not a 256 colors sprite", sprite_id);
        return (sprite_id);
    }
#endif
    raw.width = img->width;
    raw.height = img->height;
    raw.data = img->data;
    return (__jo_sprite_replace((const jo_img *)&raw, sprite_id, JO_SPRITE_COPY_WAIT));
}

/** @brief The bit 14 of the pixels of a soft sprite: the VDP1 takes a pixel with the bits 15 and 14 clear for a transparent one */
# define JO_SPRITE_SOFT_CODE            (0x4000)
/** @brief The pixel that ends a line of a texture of 32768 colors */
# define JO_VDP1_RGB_END_CODE           (0x7FFF)

/** @brief The file of a soft sprite: the colors 1 to 255, then the pixels */
typedef struct
{
    unsigned short                      width;
    unsigned short                      height;
    jo_color                            colors[JO_PALETTE_MAX_COLORS];
    unsigned short                      pixels[];
}                                       jo_sprite_soft_file;

void                                    jo_sprite_enable_soft(void)
{
    int                                 i;

    jo_vdp2_set_blend_mode(JO_VDP2_BLEND_RATIO);
    jo_vdp2_enable_blend(JO_SPRITE_SCREEN, 0);
    jo_vdp2_set_sprite_fine_blend(true);
    for (JO_ZERO(i); i < JO_SPRITE_SOFT_LEVELS; ++i)
        jo_vdp2_set_sprite_blend_ratio(i, (unsigned char)(i * (JO_VDP2_BLEND_RATIO_MAX + 1) / JO_SPRITE_SOFT_LEVELS));
}

int                                     jo_sprite_add_soft(unsigned short * const pixels, const unsigned short width, const unsigned short height,
                                                           const int palette_id)
{
    const unsigned short                code = (unsigned short)(JO_SPRITE_SOFT_CODE | JO_MULT_BY_256(palette_id));
    int                                 i;

    for (JO_ZERO(i); i < width * height; ++i)
        if (pixels[i] != 0)
        {
            pixels[i] |= code;
            // (the end code of the VDP1: the color next to it)
            if (pixels[i] == JO_VDP1_RGB_END_CODE)
                --pixels[i];
        }
    return (jo_sprite_add_rgb(pixels, width, height));
}

#ifdef JO_COMPILE_WITH_FS_SUPPORT

int                                     jo_sprite_load_soft(const char * const filename, jo_palette * const palette)
{
    jo_sprite_soft_file                 *file;
    int                                 id;

    file = (jo_sprite_soft_file *)jo_fs_read_file(filename, JO_NULL);
    if (file == JO_NULL)
        return (-1);
    if (palette->data == JO_NULL)
        jo_create_palette(palette);
    jo_palette_set_colors(palette, 1, file->colors, JO_PALETTE_MAX_COLORS);
    id = jo_sprite_add_soft(file->pixels, file->width, file->height, palette->id);
    jo_free(file);
    return (id);
}

#endif /* !JO_COMPILE_WITH_FS_SUPPORT */

#ifdef JO_COMPILE_WITH_FS_SUPPORT

/*
** Lit sprites
*/

# define JO_LIT_SPRITE_CODES            (2048)
/** @brief The directions of a row of the work shared by the CPUs */
# define JO_LIT_SPRITE_ROW              (64)
# define JO_LIT_SPRITE_TABLES           (4)
/** @brief The directions have 7 bits after the point */
# define JO_LIT_SPRITE_ONE              (127)

/** @brief The start of the file, then for each view its first sector and its bytes, the directions, the materials */
typedef struct
{
    int                                 width;
    int                                 height;
    int                                 views;
    int                                 turn;
    int                                 sectors;
    int                                 materials;
    int                                 unused[2];
    int                                 parts[][2];
}                                       jo_lit_sprite_file;

/** @brief A line of a view: its first pixel, its pixels */
typedef struct
{
    short                               x;
    short                               count;
}                                       jo_lit_sprite_line;

static void                             jo_lit_sprite_read_done(char *contents, int length, int token)
{
    (void)contents;
    (void)length;
    (void)token;
}

static unsigned char                    *jo_lit_sprite_read(const char * const filename, const int sector, const int bytes)
{
    unsigned char                       *data;

    data = (unsigned char *)jo_malloc((unsigned int)bytes + 1);
    if (data == JO_NULL)
        return (JO_NULL);
    if (!jo_fs_read_part_async_ptr(filename, (unsigned int)sector, (unsigned int)bytes, jo_lit_sprite_read_done, 0, data))
    {
        jo_free(data);
        return (JO_NULL);
    }
    jo_fs_wait_background_jobs();
    return (data);
}

void                                    jo_lit_sprite_free(jo_lit_sprite * const sprite)
{
    int                                 i;

    if (sprite->pixels != JO_NULL)
        for (i = sprite->views - 1; i >= 0; --i)
            if (sprite->pixels[i] != JO_NULL)
                jo_free(sprite->pixels[i]);
    if (sprite->pixels != JO_NULL)
        jo_free(sprite->pixels);
    if (sprite->header != JO_NULL)
        jo_free(sprite->header);
    sprite->pixels = JO_NULL;
    sprite->header = JO_NULL;
}

bool                                    jo_lit_sprite_load(jo_lit_sprite * const sprite, const char * const filename)
{
    const jo_lit_sprite_file            *file;
    unsigned char                       *start;
    unsigned int                        size;
    int                                 sectors;
    int                                 i;

    jo_lit_sprite_free(sprite);
    start = jo_lit_sprite_read(filename, 0, JO_SECTOR_SIZE);
    if (start == JO_NULL)
        return (false);
    sectors = ((const jo_lit_sprite_file *)start)->sectors;
    jo_free(start);
    sprite->header = jo_lit_sprite_read(filename, 0, sectors * JO_SECTOR_SIZE);
    if (sprite->header == JO_NULL)
        return (false);
    file = (const jo_lit_sprite_file *)sprite->header;
    sprite->views = file->views;
    sprite->turn = file->turn;
    sprite->materials = file->materials;
    sprite->view = -1;
    sprite->directions = (const signed char (*)[4])&file->parts[file->views];
    sprite->material = (const jo_lit_sprite_material *)(sprite->directions + JO_LIT_SPRITE_CODES);
    if (sprite->buffer == JO_NULL)
    {
        sprite->width = file->width;
        sprite->height = file->height;
        size = (unsigned int)(sprite->width * sprite->height) * sizeof(*sprite->buffer);
        sprite->buffer = (unsigned short *)jo_malloc(size);
        sprite->tables = (jo_color *)jo_malloc(JO_LIT_SPRITE_TABLES * JO_LIT_SPRITE_CODES * sizeof(*sprite->tables));
        if (sprite->buffer == JO_NULL || sprite->tables == JO_NULL)
            return (false);
        jo_memset(sprite->buffer, 0, size);
        for (JO_ZERO(i); i < JO_COUNT_OF(sprite->sprites); ++i)
            if ((sprite->sprites[i] = jo_sprite_add_rgb(sprite->buffer, (unsigned short)sprite->width, (unsigned short)sprite->height)) < 0)
                return (false);
        sprite->sprite = sprite->sprites[0];
        jo_sprite_enable_soft();
    }
#ifdef JO_DEBUG
    if (sprite->width != file->width || sprite->height != file->height)
    {
        jo_core_error("%s: %d x %d pixels, not %d x %d", filename, file->width, file->height, sprite->width, sprite->height);
        return (false);
    }
#endif
    sprite->pixels = (unsigned char **)jo_malloc((unsigned int)sprite->views * sizeof(*sprite->pixels));
    if (sprite->pixels == JO_NULL)
        return (false);
    jo_memset(sprite->pixels, 0, (unsigned int)sprite->views * sizeof(*sprite->pixels));
    for (JO_ZERO(i); i < sprite->views; ++i)
        if ((sprite->pixels[i] = jo_lit_sprite_read(filename, file->parts[i][0], file->parts[i][1])) == JO_NULL)
            return (false);
    return (true);
}

/** @brief The angles of a whole turn */
# define JO_LIT_SPRITE_TURN_BITS        (16)
# define JO_LIT_SPRITE_TURN             (1u << JO_LIT_SPRITE_TURN_BITS)

int                                     jo_lit_sprite_show(jo_lit_sprite * const sprite, const jo_angle angle)
{
    const jo_lit_sprite_line            *lines;
    const unsigned char                 *pixels;
    unsigned short                      *row;
    jo_img                              picture;
    unsigned int                        turn;
    unsigned int                        place;
    int                                 view;
    int                                 i;

    // (a whole turn, a half one: no division)
    turn = (unsigned int)sprite->turn;
    place = (unsigned short)angle;
    if (turn == JO_LIT_SPRITE_TURN)
        view = (int)(place * (unsigned int)sprite->views >> JO_LIT_SPRITE_TURN_BITS);
    else if (turn == JO_LIT_SPRITE_TURN / 2)
        view = (int)((place & (JO_LIT_SPRITE_TURN / 2 - 1)) * (unsigned int)sprite->views >> (JO_LIT_SPRITE_TURN_BITS - 1));
    else
        view = (int)(place % turn * (unsigned int)sprite->views / turn);
    if (view == sprite->view)
        return (sprite->sprite);
    sprite->view = view;
    lines = (const jo_lit_sprite_line *)sprite->pixels[view];
    pixels = (const unsigned char *)(lines + sprite->height);
    row = sprite->buffer;
    jo_memset(row, 0, (unsigned int)(sprite->width * sprite->height) * sizeof(*row));
    for (JO_ZERO(i); i < sprite->height; ++i, row += sprite->width)
        if (lines[i].count > 0)
        {
            jo_memcpy(row + lines[i].x, pixels, (unsigned int)lines[i].count * sizeof(*row));
            pixels += lines[i].count * (int)sizeof(*row);
        }
    for (JO_ZERO(i); i < JO_COUNT_OF(sprite->sprites) - 1; ++i)
        if (sprite->sprites[i] == sprite->sprite)
            break;
    // (the VDP1 can still draw the 2 ones before)
    sprite->sprite = sprite->sprites[i == JO_COUNT_OF(sprite->sprites) - 1 ? 0 : i + 1];
    picture.width = (unsigned short)sprite->width;
    picture.height = (unsigned short)sprite->height;
    picture.data = sprite->buffer;
    jo_sprite_replace(&picture, sprite->sprite);
    return (sprite->sprite);
}

/** @brief The colors of some directions */
static void                             jo_lit_sprite_light_rows(const int first, const int end, void *data)
{
    const jo_lit_sprite                 *sprite;
    const signed char                   *direction;
    const unsigned char                 *color;
    const int                           *v;
    jo_color                            *out;
    int                                 red;
    int                                 green;
    int                                 blue;
    int                                 light;
    int                                 i;
    int                                 l;

    sprite = (const jo_lit_sprite *)data;
    direction = sprite->directions[first * JO_LIT_SPRITE_ROW];
    color = sprite->material->colors[first * JO_LIT_SPRITE_ROW];
    out = sprite->tables + sprite->table * JO_LIT_SPRITE_CODES + first * JO_LIT_SPRITE_ROW;
    for (i = (end - first) * JO_LIT_SPRITE_ROW; i > 0; --i, direction += 4, color += 4)
    {
        red = color[0] << 8;
        green = color[1] << 8;
        blue = color[2] << 8;
        for (JO_ZERO(l); l < sprite->count; ++l)
        {
            // (what faces the light, less in the hollows, then the shine: what faces the middle of the light and of the eye)
            v = sprite->facing[l];
            light = direction[0] * v[0] + direction[1] * v[1] + direction[2] * v[2];
            if (light <= 0)
                continue;
            light = (int)((unsigned int)light >> 8) * direction[3];
            light = (int)((unsigned int)light >> 6);
            v = sprite->light[l];
            red += light * v[0];
            green += light * v[1];
            blue += light * v[2];
            v = sprite->middle[l];
            light = direction[0] * v[0] + direction[1] * v[1] + direction[2] * v[2];
            if (light <= 0)
                continue;
            light = (int)((unsigned int)light >> 8);
            light = sprite->material->powers[light >= JO_LIT_SPRITE_POWERS ? JO_LIT_SPRITE_POWERS - 1 : light];
            if (light == 0)
                continue;
            v = sprite->shine[l];
            red += light * v[0];
            green += light * v[1];
            blue += light * v[2];
        }
        red = JO_MIN((unsigned int)red, 0xFFFFu);
        green = JO_MIN((unsigned int)green, 0xFFFFu);
        blue = JO_MIN((unsigned int)blue, 0xFFFFu);
        *out++ = (jo_color)(0x8000u | (((unsigned int)blue >> 11) << 10) | (((unsigned int)green >> 11) << 5) | ((unsigned int)red >> 11));
    }
}

/** @brief A direction of length 1, scaled so that its product with the ones of the file is 64 x 256 when they are the same */
static void                             jo_lit_sprite_set_direction(int * const out, const jo_fixed x, const jo_fixed y, const jo_fixed z)
{
    jo_vector_fixed                     v;

    v.x = x;
    v.y = y;
    v.z = z;
    jo_vector_fixed_normalize(&v, &v);
    out[0] = v.x * JO_LIT_SPRITE_POWERS / (JO_LIT_SPRITE_ONE << 8);
    out[1] = v.y * JO_LIT_SPRITE_POWERS / (JO_LIT_SPRITE_ONE << 8);
    out[2] = v.z * JO_LIT_SPRITE_POWERS / (JO_LIT_SPRITE_ONE << 8);
}

void                                    jo_lit_sprite_light(jo_lit_sprite * const sprite, const int material, const jo_lit_sprite_light_source * const lights, const int count)
{
    const jo_lit_sprite_material        *m;
    jo_vector_fixed                     v;
    int                                 power[3];
    int                                 i;
    int                                 k;

    m = (const jo_lit_sprite_material *)(sprite->directions + JO_LIT_SPRITE_CODES) + material;
    sprite->material = m;
    sprite->count = JO_MIN(count, JO_LIT_SPRITE_LIGHTS);
    for (JO_ZERO(i); i < sprite->count; ++i)
    {
        v.x = lights[i].x;
        v.y = lights[i].y;
        v.z = lights[i].z;
        jo_vector_fixed_normalize(&v, &v);
        jo_lit_sprite_set_direction(sprite->facing[i], v.x, v.y, v.z);
        jo_lit_sprite_set_direction(sprite->middle[i], v.x, v.y, v.z + JO_FIXED_1);
        power[0] = lights[i].red;
        power[1] = lights[i].green;
        power[2] = lights[i].blue;
        for (JO_ZERO(k); k < 3; ++k)
        {
            sprite->light[i][k] = m->diffuse[k] * power[k] / JO_LIT_SPRITE_ONE;
            sprite->shine[i][k] = m->shine[k] * power[k] >> 8;
        }
    }
    sprite->table = (sprite->table + 1) % JO_LIT_SPRITE_TABLES;
    jo_core_split_rows(&sprite->split, jo_lit_sprite_light_rows, sprite, JO_LIT_SPRITE_CODES / JO_LIT_SPRITE_ROW);
    jo_vdp2_set_all_colors(sprite->tables + sprite->table * JO_LIT_SPRITE_CODES);
}

#endif /* !JO_COMPILE_WITH_FS_SUPPORT */

JO_LOW_WORK_RAM_CODE
int				            jo_sprite_add_8bits_image(const jo_img_8bits * const img)
{
#ifdef JO_DEBUG
    if (img == JO_NULL)
    {
        jo_core_error("img is null");
        return (-1);
    }
#endif
    return __internal_jo_sprite_add(img->data, img->width, img->height, JO_VDP1_TEXTURE_SIZE_SHIFT_256_COLORS);
}

/** @brief Bits of a texel of the 16 colors and of the 256 colors textures, their texels in a word of the VRAM */
# define JO_SPRITE_4BITS                    (4)
# define JO_SPRITE_8BITS                    (8)
# define JO_SPRITE_4BITS_PER_WORD           (4)
# define JO_SPRITE_8BITS_PER_WORD           (2)

/** @brief The end code at each texel of a word of a 16 colors texture and of a 256 colors texture (the first texel in the
 *  high bits): the end code has all the bits of the texel set, it is also the mask of the texel */
static const unsigned short         __jo_sprite_4bits_masks[JO_SPRITE_4BITS_PER_WORD] =
{
    JO_VDP1_4BITS_END_CODE << (3 * JO_SPRITE_4BITS), JO_VDP1_4BITS_END_CODE << (2 * JO_SPRITE_4BITS),
    JO_VDP1_4BITS_END_CODE << JO_SPRITE_4BITS, JO_VDP1_4BITS_END_CODE
};
static const unsigned short         __jo_sprite_8bits_masks[JO_SPRITE_8BITS_PER_WORD] =
{
    JO_VDP1_8BITS_END_CODE << JO_SPRITE_8BITS, JO_VDP1_8BITS_END_CODE
};

/** @brief The word of a texel of a 16 or 256 colors texture
 *  @param x Texel
 *  @param bits Bits per texel: JO_SPRITE_4BITS or JO_SPRITE_8BITS (a constant)
 */
static  __jo_force_inline int       jo_sprite_texel_word(const int x, const int bits)
{
    return (bits == JO_SPRITE_4BITS ? JO_DIV_BY_4(x) : JO_DIV_BY_2(x));
}

/** @brief The bits of a texel of a 16 or 256 colors texture in its word (see jo_sprite_texel_word()) */
static  __jo_force_inline unsigned short jo_sprite_texel_mask(const int x, const int bits)
{
    return (bits == JO_SPRITE_4BITS ? __jo_sprite_4bits_masks[JO_MOD_POW2(x, JO_SPRITE_4BITS_PER_WORD)] :
                                      __jo_sprite_8bits_masks[JO_MOD_POW2(x, JO_SPRITE_8BITS_PER_WORD)]);
}

/** @brief The end codes of a 16 or 256 colors sprite (see jo_sprite_add_end_codes())
 *  @param sprite_id Sprite Id
 *  @param bits Bits per texel: JO_SPRITE_4BITS or JO_SPRITE_8BITS (a constant)
 *  @return false if the picture uses the end code as a color (nothing written)
 */
static  __jo_force_inline bool      jo_sprite_add_palette_end_codes(const int sprite_id, const int bits)
{
    volatile unsigned short         *line;
    unsigned short                  mask;
    int                             words;
    int                             width;
    int                             y;
    int                             x;
    int                             last;

    width = __jo_sprite_def[sprite_id].width;
    words = jo_sprite_texel_word(width, bits);
    line = (volatile unsigned short *)(JO_VDP1_VRAM + JO_MULT_BY_8(__jo_sprite_def[sprite_id].adr));
    for (JO_ZERO(y); y < __jo_sprite_def[sprite_id].height; ++y, line += words)
        for (JO_ZERO(x); x < width; ++x)
        {
            mask = jo_sprite_texel_mask(x, bits);
            if ((line[jo_sprite_texel_word(x, bits)] & mask) == mask)
                return (false);
        }
    line = (volatile unsigned short *)(JO_VDP1_VRAM + JO_MULT_BY_8(__jo_sprite_def[sprite_id].adr));
    for (JO_ZERO(y); y < __jo_sprite_def[sprite_id].height; ++y, line += words)
    {
        for (last = width - 1; last >= 0 && (line[jo_sprite_texel_word(last, bits)] & jo_sprite_texel_mask(last, bits)) == 0; --last)
            ;
        for (x = last + 1; x <= last + 2 && x < width; ++x)
            line[jo_sprite_texel_word(x, bits)] |= jo_sprite_texel_mask(x, bits);
    }
    return (true);
}

JO_LOW_WORK_RAM_CODE
bool                        jo_sprite_add_end_codes(const int sprite_id)
{
    jo_color                *line;
    int                     width;
    int                     y;
    int                     x;
    int                     last;

    if (sprite_id < 0 || sprite_id > __jo_sprite_id)
        return (false);
    if (__jo_sprite_end_codes[sprite_id])
        return (true);
    // The texture may still be copied in VRAM by the DMA controller (see __jo_sprite_replace())
    jo_dma_wait();
    if (__jo_sprite_pic[sprite_id].color_mode == JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS)
    {
        if (!jo_sprite_add_palette_end_codes(sprite_id, JO_SPRITE_4BITS))
            return (false);
    }
    else if (__jo_sprite_pic[sprite_id].color_mode == JO_VDP1_TEXTURE_SIZE_SHIFT_256_COLORS)
    {
        if (!jo_sprite_add_palette_end_codes(sprite_id, JO_SPRITE_8BITS))
            return (false);
    }
    else if (__jo_sprite_pic[sprite_id].color_mode == JO_VDP1_TEXTURE_SIZE_SHIFT_32K_COLORS)
    {
        width = __jo_sprite_def[sprite_id].width;
        line = (jo_color *)(JO_VDP1_VRAM + JO_MULT_BY_8(__jo_sprite_def[sprite_id].adr));
        for (JO_ZERO(y); y < __jo_sprite_def[sprite_id].height; ++y, line += width)
        {
            for (last = width - 1; last >= 0 && line[last] == JO_COLOR_Transparent; --last)
                ;
            // The VDP1 stops drawing the line after 2 end codes (a transparent line: at its start)
            for (x = last + 1; x <= last + 2 && x < width; ++x)
                line[x] = JO_VDP1_RGB_END_CODE;
        }
    }
    else
        return (false);
    __jo_sprite_end_codes[sprite_id] = true;
    return (true);
}

void                        jo_sprite_free_from(const int sprite_id)
{
    jo_texture_definition   *texture;
#if defined(JO_COMPILE_WITH_3D_SUPPORT) || defined(JO_COMPILE_WITH_SPRITE_HASHTABLE)
    register int    i;
#endif
    // (-1: the id of a sprite not added, nothing to free)
    if (sprite_id < 0 || sprite_id > __jo_sprite_id)
        return ;
    texture = &__jo_sprite_def[sprite_id];
#ifdef JO_COMPILE_WITH_SPRITE_HASHTABLE
    for (i = sprite_id; i <= __jo_sprite_id; ++i)
        JO_ZERO(__jo_hash_table[i]);
#endif
#ifdef JO_COMPILE_WITH_3D_SUPPORT
    // The mipmaps, the tiles and the flags of the textures freed
    __jo_3d_forget_sprites_from(sprite_id);
    __jo_3d_gouraud_pool_freed(sprite_id);
    // (the copies of the color lookup tables of the models: maybe among the sprites freed; the textures of the models
    // freed by jo_sprite_free_from() or jo_sprite_free_all() too)
    __jo_3d_model_forget_lit_luts(sprite_id);
    __jo_3d_model_forget_textures_from(sprite_id);
    // The last sprite is included
    for (i = sprite_id; i <= __jo_sprite_id; ++i)
    {
        // (the table of the quads freed with the last one)
        if (__jo_sprite_quad != JO_NULL && __jo_sprite_quad[i] != JO_NULL)
            jo_3d_free_sprite_quad(i);
    }
#endif // JO_COMPILE_WITH_3D_SUPPORT
#ifdef JO_COMPILE_WITH_VIDEO_SUPPORT
    __jo_video_sprites_freed(sprite_id);
#endif
    if (sprite_id == 0)
        JO_ZERO(__jo_sprite_addr);
    else
        __jo_sprite_addr = __jo_get_next_sprite_address(JO_MULT_BY_8(texture->adr),
                           texture->width,
                           texture->height,
                           __jo_sprite_pic[sprite_id].color_mode);
    __jo_sprite_id = sprite_id - 1;
}

void	            jo_set_gouraud_shading_colors(const jo_color topleft_color,
                                            const jo_color topright_color,
                                            const jo_color bottomright_color,
                                            const jo_color bottomleft_color)
{
    jo_color        *ptr;

    // (the first table of a frame: the other set; after JO_SPRITE_GOURAUD_TABLES tables in a frame, the last one again)
    if (__jo_gouraud_shading_runtime_index < 0)
        __jo_gouraud_shading_set ^= 1;
    if (__jo_gouraud_shading_runtime_index < JO_SPRITE_GOURAUD_TABLES - 1)
        ++__jo_gouraud_shading_runtime_index;
    ptr = (jo_color *)(JO_VDP1_VRAM + JO_SPRITE_GOURAUD_OFFSET +
                       JO_MULT_BY_8(__jo_gouraud_shading_set * JO_SPRITE_GOURAUD_TABLES + __jo_gouraud_shading_runtime_index));
    *ptr = topleft_color;
    *(ptr + 1) = topright_color;
    *(ptr + 2) = bottomright_color;
    *(ptr + 3) = bottomleft_color;
}

void                jo_set_gouraud_shading_brightness(const unsigned char brightness)
{
    jo_color        color;

    color = JO_COLOR_SATURN_RGB(brightness, brightness, brightness);
    jo_set_gouraud_shading_colors(color, color, color, color);
}

void                    jo_sprite_draw_rotated_fixed(const int sprite_id, const jo_fixed x, const jo_fixed y, const jo_fixed z,
                                                     const jo_fixed half_width, const jo_fixed half_height, const int angle)
{
    jo_pos2D_fixed      p[4];
    jo_fixed            wc;
    jo_fixed            ws;
    jo_fixed            hc;
    jo_fixed            hs;

    wc = jo_fixed_mult(half_width, jo_cos(angle));
    ws = jo_fixed_mult(half_width, jo_sin(angle));
    hc = jo_fixed_mult(half_height, jo_cos(angle));
    hs = jo_fixed_mult(half_height, jo_sin(angle));
    // Corners (-w, -h), (w, -h), (w, h), (-w, h) turned: (u cos - v sin, u sin + v cos)
    p[0].x = x - wc + hs;
    p[0].y = y - ws - hc;
    p[1].x = x + wc + hs;
    p[1].y = y + ws - hc;
    p[2].x = x + wc - hs;
    p[2].y = y + ws + hc;
    p[3].x = x - wc - hs;
    p[3].y = y - ws + hc;
    jo_sprite_draw_4p_fixed(sprite_id, p, z, true);
}

void                    jo_sprite_draw_segment_fixed(const int sprite_id, const jo_fixed x0, const jo_fixed y0,
                                                     const jo_fixed x1, const jo_fixed y1, const jo_fixed half_width,
                                                     const jo_fixed z, const bool centered_style_coordinates)
{
    jo_pos2D_fixed      p[4];
    jo_fixed            ax;
    jo_fixed            ay;
    jo_fixed            across;
    jo_fixed            dx;
    jo_fixed            dy;

    ax = JO_ABS(x1 - x0);
    ay = JO_ABS(y1 - y0);
    across = JO_MAX(ax, ay) + JO_DIV_BY_2(JO_MIN(ax, ay));
    if (across <= 0)
        return;
    // The half width over the length, then the normal of the segment scaled by it
    across = jo_fixed_div(half_width, across);
    dx = jo_fixed_mult(y1 - y0, across);
    dy = -jo_fixed_mult(x1 - x0, across);
    p[0].x = x0 - dx;
    p[0].y = y0 - dy;
    p[1].x = x0 + dx;
    p[1].y = y0 + dy;
    p[2].x = x1 + dx;
    p[2].y = y1 + dy;
    p[3].x = x1 - dx;
    p[3].y = y1 - dy;
    jo_sprite_draw_4p_fixed(sprite_id, p, z, centered_style_coordinates);
}

/** @brief Fill the attribute of a sprite with the current sprite attributes (see __jo_sprite_attributes_of_state()) */
void                    jo_sprite_draw_turned_fixed(const int sprite_id, const jo_fixed x, const jo_fixed y, const jo_fixed z,
                                                    const jo_fixed pivot_x, const jo_fixed pivot_y, const jo_angle angle,
                                                    const bool centered_style_coordinates)
{
    jo_pos2D_fixed      p[4];
    jo_fixed            s;
    jo_fixed            c;
    jo_fixed            right;
    jo_fixed            bottom;

    if (sprite_id < 0)
        return;
    jo_sincos_angle(angle, &s, &c);
    right = jo_int2fixed(jo_sprite_get_width(sprite_id)) - pivot_x;
    bottom = jo_int2fixed(jo_sprite_get_height(sprite_id)) - pivot_y;
    // Corners (-pivot_x, -pivot_y), (right, -pivot_y), (right, bottom), (-pivot_x, bottom) turned: (u cos - v sin, u sin + v cos)
    p[0].x = x + jo_fixed_mult(-pivot_x, c) - jo_fixed_mult(-pivot_y, s);
    p[0].y = y + jo_fixed_mult(-pivot_x, s) + jo_fixed_mult(-pivot_y, c);
    p[1].x = x + jo_fixed_mult(right, c) - jo_fixed_mult(-pivot_y, s);
    p[1].y = y + jo_fixed_mult(right, s) + jo_fixed_mult(-pivot_y, c);
    p[2].x = x + jo_fixed_mult(right, c) - jo_fixed_mult(bottom, s);
    p[2].y = y + jo_fixed_mult(right, s) + jo_fixed_mult(bottom, c);
    p[3].x = x + jo_fixed_mult(-pivot_x, c) - jo_fixed_mult(bottom, s);
    p[3].y = y + jo_fixed_mult(-pivot_x, s) + jo_fixed_mult(bottom, c);
    jo_sprite_draw_4p_fixed(sprite_id, p, z, centered_style_coordinates);
}

void                    jo_sprite_set_anchor(const int sprite_id, const int x, const int y)
{
    if (__jo_sprite_anchors == JO_NULL)
    {
        if (x == 0 && y == 0)
            return;
        if ((__jo_sprite_anchors = (jo_sprite_anchor *)jo_malloc(JO_MAX_SPRITE * sizeof(jo_sprite_anchor))) == JO_NULL)
        {
#ifdef JO_DEBUG
            jo_core_error("Out of memory for the anchors");
#endif
            return;
        }
        jo_memset(__jo_sprite_anchors, 0, JO_MAX_SPRITE * sizeof(jo_sprite_anchor));
    }
    __jo_sprite_anchors[sprite_id].x = (short)x;
    __jo_sprite_anchors[sprite_id].y = (short)y;
}

void                    jo_sprite_draw_anchored_turned_fixed(const int sprite_id, const jo_fixed x, const jo_fixed y,
                                                             const jo_fixed z, const jo_angle angle,
                                                             const bool centered_style_coordinates)
{
    if (sprite_id < 0)
        return;
    jo_sprite_draw_turned_fixed(sprite_id, x, y, z, jo_int2fixed(jo_sprite_get_anchor_x(sprite_id)),
                                jo_int2fixed(jo_sprite_get_anchor_y(sprite_id)), angle, centered_style_coordinates);
}

void                    jo_sprite_draw_anchored(const int sprite_id, const int x, const int y, const int z, const bool flip,
                                                const bool centered_style_coordinates)
{
    unsigned short      direction;
    int                 left;
    int                 top;

    if (sprite_id < 0)
        return;
    left = x - (flip ? jo_sprite_get_width(sprite_id) - 1 - jo_sprite_get_anchor_x(sprite_id) : jo_sprite_get_anchor_x(sprite_id));
    top = y - jo_sprite_get_anchor_y(sprite_id);
    if (centered_style_coordinates)
    {
        left += __jo_tate_width_2();
        top += __jo_tate_height_2();
    }
    direction = __jo_sprite_attributes.direction;
    if (flip)
        JO_ADD_FLAG(__jo_sprite_attributes.direction, JO_VDP1_H_FLIP);
    else
        JO_REMOVE_FLAG(__jo_sprite_attributes.direction, JO_VDP1_H_FLIP);
    __jo_vdp1_draw_sprite3D2(sprite_id, left, top, z);
    __jo_sprite_attributes.direction = direction;
}

void                    jo_sprite_draw_anchored_scaled_fixed(const int sprite_id, const jo_fixed x, const jo_fixed y,
                                                             const jo_fixed z, const jo_fixed scale_x, const jo_fixed scale_y,
                                                             const bool flip, const bool centered_style_coordinates)
{
    jo_pos2D_fixed      p[4];
    jo_fixed            left;
    jo_fixed            right;
    jo_fixed            top;
    jo_fixed            bottom;
    int                 anchor;

    if (sprite_id < 0)
        return;
    anchor = flip ? jo_sprite_get_width(sprite_id) - 1 - jo_sprite_get_anchor_x(sprite_id) : jo_sprite_get_anchor_x(sprite_id);
    left = x - jo_fixed_mult(jo_int2fixed(anchor), scale_x);
    right = left + jo_fixed_mult(jo_int2fixed(jo_sprite_get_width(sprite_id)), scale_x);
    top = y - jo_fixed_mult(jo_int2fixed(jo_sprite_get_anchor_y(sprite_id)), scale_y);
    bottom = top + jo_fixed_mult(jo_int2fixed(jo_sprite_get_height(sprite_id)), scale_y);
    // (flipped: the left corners on the right, the texture read from its right edge)
    p[0].x = flip ? right : left;
    p[1].x = flip ? left : right;
    p[2].x = p[1].x;
    p[3].x = p[0].x;
    p[0].y = top;
    p[1].y = top;
    p[2].y = bottom;
    p[3].y = bottom;
    jo_sprite_draw_4p_fixed(sprite_id, p, z, centered_style_coordinates);
}

static  __jo_force_inline void __jo_set_sprite_attributes(jo_vdp1_sprite_attribute *attr, const int sprite_id)
{
    __jo_sprite_attributes_of_state(attr, sprite_id, &__jo_sprite_attributes);
}

void                    __jo_sprite_attributes_of(jo_vdp1_sprite_attribute *attr, const int sprite_id, const jo_sprite_attributes * const state)
{
    __jo_sprite_attributes_of_state(attr, sprite_id, state);
}

/** @brief Draw a sprite on 4 points (see jo_sprite_draw_4p_fixed())
 *  @param turn The points of the screen of the game (turned on the vertical screen, see jo_tate_set()), not of the screen
 *  of the TV (the 3D projected)
 */
static  __jo_force_inline void jo_sprite_draw_4p(const int sprite_id, const jo_pos2D_fixed * const four_points, const jo_fixed z,
                                                 const bool centered_style_coordinates, const bool turn)
{
    jo_pos2D_fixed      points[4];
    jo_pos2D_fixed      delta;
    register int        i;
    jo_vdp1_sprite_attribute attr;

    if (sprite_id < 0)
        return;
#ifdef JO_DEBUG
    if (__JO_SPRITE_IS_MISSING(sprite_id))
        return;
#endif
    __jo_set_sprite_attributes(&attr, sprite_id);
    // (centered: the points as they are, no copy; the standing sprites of the 3D, hundreds a frame)
    if (centered_style_coordinates && (!turn || jo_tate_get() == JO_TATE_OFF))
    {
        __jo_vdp1_draw_sprite_4p(four_points, z, &attr);
        return;
    }
    // The 4 corners from the top left of the screen: only the center of the screen moves them (not the size of the
    // sprite, the corners are given)
    delta.x = centered_style_coordinates ? 0 : jo_int2fixed(__jo_tate_width_2());
    delta.y = centered_style_coordinates ? 0 : jo_int2fixed(__jo_tate_height_2());
    for (JO_ZERO(i); i < 4; ++i)
    {
        points[i].x = four_points[i].x - delta.x;
        points[i].y = four_points[i].y - delta.y;
        __jo_tate_turn(&points[i].x, &points[i].y);
    }
    __jo_vdp1_draw_sprite_4p(points, z, &attr);
}

void                    jo_sprite_draw_4p_fixed(const int sprite_id, const jo_pos2D_fixed * const four_points, const jo_fixed z, const bool centered_style_coordinates)
{
    jo_sprite_draw_4p(sprite_id, four_points, z, centered_style_coordinates, true);
}

#ifdef JO_COMPILE_WITH_TATE_SUPPORT

void                    __jo_sprite_draw_4p_screen(const int sprite_id, const jo_pos2D_fixed * const four_points, const jo_fixed z)
{
    jo_sprite_draw_4p(sprite_id, four_points, z, true, false);
}

#endif

/** @brief Prepare a flat polygon (or a polyline, a line) with the current sprite effects and clipping.
 *  @param attr Output VDP1 attributes
 *  @param color RGB color or color of the palette (written as it is in the command: CMDCOLR)
 *  @param direction JO_VDP1_POLYGON, JO_VDP1_POLYLINE or JO_VDP1_LINE
 */
static __jo_force_inline void jo_sprite_color_polygon_attributes(jo_vdp1_sprite_attribute * const attr, const jo_color color,
                                                                 const int direction)
{
    // (the draw mode of the flat polygons of the 3D meshes: color mode RGB, no end code, no transparent pixel; the color
    // is not a texel, the VDP1 writes it as it is in the RGB and in the 8 bits frame buffers)
    attr->direction = JO_VDP1_DIRECTION_COMMAND(direction);
    attr->draw_mode = JO_VDP1_DIRECTION_DRAW_MODE(direction) | JO_VDP1_COLOR_MODE_RGB |
                     __jo_sprite_attributes.effect | __jo_sprite_attributes.clipping;
    attr->color = color;
    // (the gouraud table of the sprites, see __jo_sprite_attributes_of_state())
    attr->gouraud_table = !(__jo_sprite_attributes.effect & 4) ? JO_VDP1_NO_GOURAUD :
                         __jo_sprite_attributes.gouraud_shading_index != 0 ? (unsigned short)__jo_sprite_attributes.gouraud_shading_index :
                         __jo_gouraud_shading_runtime_index >= 0 ?
                         (unsigned short)(JO_DIV_BY_8(JO_SPRITE_GOURAUD_OFFSET) + __jo_gouraud_shading_set * JO_SPRITE_GOURAUD_TABLES +
                                          __jo_gouraud_shading_runtime_index) :
                         (unsigned short)(JO_DIV_BY_8(JO_VDP1_LIGHT_TABLE_OFFSET) + 16);
    JO_ZERO(attr->texture_id);
}

static void             jo_sprite_draw_color_polygon(const jo_pos2D_fixed * const points, const jo_color color, const jo_fixed z)
{
    jo_vdp1_sprite_attribute attr;

    jo_sprite_color_polygon_attributes(&attr, color, JO_VDP1_POLYGON);
    __jo_vdp1_draw_sprite_4p(points, z, &attr);
}

void                    jo_sprite_draw_rectangle(const int x, const int y, const int width, const int height, const jo_color color, const int z)
{
    jo_vdp1_sprite_attribute attr;
    int                 left;
    int                 top;
#ifdef JO_COMPILE_WITH_TATE_SUPPORT
    int                 right;
    int                 bottom;
#endif

    if (width <= 0 || height <= 0)
        return;
    // From the top left of the screen to the center (like jo_sprite_draw3D2()); the corners are drawn: the last pixel
    left = x - __jo_tate_width_2();
    top = y - __jo_tate_height_2();
    jo_sprite_color_polygon_attributes(&attr, color, JO_VDP1_POLYGON);
#ifdef JO_COMPILE_WITH_TATE_SUPPORT
    // (the vertical screen: the 2 corners turned, the rectangle between them, see jo_tate_set())
    if (__jo_tate != JO_TATE_OFF)
    {
        right = left + width - 1;
        bottom = top + height - 1;
        __jo_tate_turn(&left, &top);
        __jo_tate_turn(&right, &bottom);
        if (left > right)
            JO_SWAP(left, right);
        if (top > bottom)
            JO_SWAP(top, bottom);
        __jo_vdp1_draw_color_rectangle(left, top, right, bottom, jo_int2fixed(z), &attr);
        return;
    }
#endif
    __jo_vdp1_draw_color_rectangle(left, top, left + width - 1, top + height - 1, jo_int2fixed(z), &attr);
}

/** @brief A point of the screen (from its top left) relative to its center, turned on the vertical screen
 *  @param x Point (pixels)
 *  @param y Point (pixels)
 *  @param xy Output: x, y
 */
static __jo_force_inline void jo_sprite_screen_point(const int x, const int y, int * const xy)
{
    xy[0] = x - __jo_tate_width_2();
    xy[1] = y - __jo_tate_height_2();
    __jo_tate_turn(&xy[0], &xy[1]);
}

/** @brief A line between 2 points relative to the center of the screen (the 4 points of its command: a, b, b, a)
 *  @param a First point
 *  @param b Last point
 *  @param z Depth (fixed point)
 *  @param attr Attribute of a line
 */
static __jo_force_inline void jo_sprite_line_command(const int * const a, const int * const b, const jo_fixed z,
                                                     const jo_vdp1_sprite_attribute * const attr)
{
    int                 xy[JO_VDP1_POLYLINE_POINTS * 2];

    xy[0] = a[0];
    xy[1] = a[1];
    xy[2] = b[0];
    xy[3] = b[1];
    xy[4] = b[0];
    xy[5] = b[1];
    xy[6] = a[0];
    xy[7] = a[1];
    __jo_vdp1_draw_color_points(xy, z, attr);
}

void                    jo_sprite_draw_line(const int x0, const int y0, const int x1, const int y1, const jo_color color, const int z)
{
    jo_vdp1_sprite_attribute attr;
    int                 a[2];
    int                 b[2];

    jo_sprite_color_polygon_attributes(&attr, color, JO_VDP1_LINE);
    jo_sprite_screen_point(x0, y0, a);
    jo_sprite_screen_point(x1, y1, b);
    jo_sprite_line_command(a, b, jo_int2fixed(z), &attr);
}

void                    jo_sprite_draw_polyline(const jo_pos2D * const points, const int count, const bool closed,
                                                const jo_color color, const int z)
{
    jo_vdp1_sprite_attribute attr;
    int                 xy[JO_VDP1_POLYLINE_POINTS * 2];
    int                 first[2];
    int                 previous[2];
    int                 current[2];
    jo_fixed            depth;
    register int        i;

#ifdef JO_DEBUG
    if (points == JO_NULL)
    {
        jo_core_error("points is null");
        return;
    }
#endif
    if (count < 2)
        return;
    depth = jo_int2fixed(z);
    // (4 points closed: one command of the VDP1)
    if (closed && count == JO_VDP1_POLYLINE_POINTS)
    {
        jo_sprite_color_polygon_attributes(&attr, color, JO_VDP1_POLYLINE);
        for (JO_ZERO(i); i < JO_VDP1_POLYLINE_POINTS; ++i)
            jo_sprite_screen_point(points[i].x, points[i].y, xy + JO_MULT_BY_2(i));
        __jo_vdp1_draw_color_points(xy, depth, &attr);
        return;
    }
    jo_sprite_color_polygon_attributes(&attr, color, JO_VDP1_LINE);
    jo_sprite_screen_point(points[0].x, points[0].y, first);
    previous[0] = first[0];
    previous[1] = first[1];
    for (i = 1; i < count; ++i)
    {
        jo_sprite_screen_point(points[i].x, points[i].y, current);
        jo_sprite_line_command(previous, current, depth, &attr);
        previous[0] = current[0];
        previous[1] = current[1];
    }
    if (closed)
        jo_sprite_line_command(previous, first, depth, &attr);
}

#ifdef JO_COMPILE_WITH_TATE_SUPPORT

void                    __jo_sprite_draw_color_4p_screen(const jo_pos2D_fixed * const four_points, const jo_color color, const jo_fixed z)
{
    jo_sprite_draw_color_polygon(four_points, color, z);
}

#endif

void                    jo_sprite_draw_color_4p_fixed(const jo_pos2D_fixed * const four_points, const jo_color color, const jo_fixed z,
                                                      const bool centered_style_coordinates)
{
    jo_pos2D_fixed      points[4];
    register int        i;

    if (centered_style_coordinates && jo_tate_get() == JO_TATE_OFF)
    {
        jo_sprite_draw_color_polygon(four_points, color, z);
        return;
    }
    for (JO_ZERO(i); i < 4; ++i)
    {
        points[i].x = four_points[i].x - (centered_style_coordinates ? 0 : jo_int2fixed(__jo_tate_width_2()));
        points[i].y = four_points[i].y - (centered_style_coordinates ? 0 : jo_int2fixed(__jo_tate_height_2()));
        __jo_tate_turn(&points[i].x, &points[i].y);
    }
    jo_sprite_draw_color_polygon(points, color, z);
}

/** @brief Compute the position of a sprite for the VDP1
 *  @param sprite_id Sprite Id
 *  @param pos Position
 *  @param centered_style_coordinates true: (0, 0) is the center of the screen, false: (0, 0) is the top left corner
 *  @param output VDP1 sprite position
 */
static void             jo_sprite_compute_position(const int sprite_id, const jo_pos3D * const pos, const bool centered_style_coordinates, jo_vdp1_sprite_position *output)
{
    output->z = jo_int2fixed(pos->z);
    output->scale_x = __jo_sprite_attributes.fixed_scale_x;
    output->scale_y = __jo_sprite_attributes.fixed_scale_y;
    if (centered_style_coordinates)
    {
        output->x = jo_int2fixed(pos->x);
        output->y = jo_int2fixed(pos->y);
    }
    else
    {
        output->x = jo_int2fixed(pos->x - __jo_tate_width_2() + JO_DIV_BY_2(__jo_sprite_def[sprite_id].width));
        output->y = jo_int2fixed(pos->y - __jo_tate_height_2() + JO_DIV_BY_2(__jo_sprite_def[sprite_id].height));
    }
}

void                    jo_sprite_draw(const int sprite_id, const jo_pos3D * const pos, const bool centered_style_coordinates, const bool billboard)
{
    jo_sprite_draw_rotate(sprite_id, pos, 0, centered_style_coordinates, billboard);
}

void                    jo_sprite_draw_rotate(const int sprite_id, const jo_pos3D * const pos, const int angle, const bool centered_style_coordinates, const bool billboard)
{
    jo_vdp1_sprite_position position;
    jo_angle                vdp1_angle;
    jo_vdp1_sprite_attribute attr;

    // No sprite (for instance jo_get_video_sprite() when the movie is stopped)
    if (sprite_id < 0)
        return;
#ifdef JO_DEBUG
    if (__JO_SPRITE_IS_MISSING(sprite_id))
        return;
#endif
    jo_sprite_compute_position(sprite_id, pos, centered_style_coordinates, &position);
    __jo_set_sprite_attributes(&attr, sprite_id);
    vdp1_angle = jo_DEGtoANG_int(angle);
    if (billboard)
        __jo_vdp1_draw_sprite_3d(&position, &attr, vdp1_angle);
    else if (position.scale_x != position.scale_y)
        __jo_vdp1_draw_sprite_hv(&position, &attr, vdp1_angle);
    else
        __jo_vdp1_draw_sprite(&position, &attr, vdp1_angle);
}

void                    jo_sprite_set_clipping_area(const unsigned int x, const unsigned int y, const unsigned int width, const unsigned int height, const int depth)
{
    jo_vdp1_command     *cmd;

    if ((cmd = __jo_vdp1_add_command(JO_MULT_BY_65536(depth))) == JO_NULL)
        return;
    cmd->ctrl = JO_VDP1_CMD_USER_CLIP;
    cmd->xa = x;
    cmd->ya = y;
    // Inclusive coordinates
    cmd->xc = x + width - 1;
    cmd->yc = y + height - 1;
#ifdef JO_COMPILE_WITH_TATE_SUPPORT
    // (the area of the screen of the game on the screen of the TV, see jo_tate_set())
    if (__jo_tate == JO_TATE_LEFT)
    {
        cmd->xa = __jo_screen.width - y - height;
        cmd->ya = x;
        cmd->xc = __jo_screen.width - 1 - y;
        cmd->yc = x + width - 1;
    }
    else if (__jo_tate == JO_TATE_RIGHT)
    {
        cmd->xa = y;
        cmd->ya = __jo_screen.height - x - width;
        cmd->xc = y + height - 1;
        cmd->yc = __jo_screen.height - 1 - x;
    }
#endif
}

/*
** END OF FILE
*/
