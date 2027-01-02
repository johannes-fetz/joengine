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
#include "jo/font.h"
#include "jo/image.h"
#include "jo/tga.h"
#include "jo/malloc.h"
#include "jo/math.h"
#include "jo/colors.h"
#include "jo/vdp1_command_pipeline.h"
#include "jo/sprites.h"
#include "internal/vdp2.h"

#ifdef JO_COMPILE_WITH_FS_SUPPORT

jo_font             *jo_font_load(const char * const sub_dir, const char * const filename, const jo_color transparent_color, const int letter_width, const int letter_height, const int letter_spacing, const char * const mapping)
{
    int             char_count;
    int             first_sprite_id;
    jo_tile         *font_tileset;
    jo_font         *font;
    int             x;
    int             y;
    int             i;
    int             c;
    int             newlines;
    int             end;

#ifdef JO_DEBUG
    if (filename == JO_NULL)
    {
        jo_core_error("filename is null");
        return (JO_NULL);
    }
    if (mapping == JO_NULL)
    {
        jo_core_error("mapping is null");
        return (JO_NULL);
    }
#endif
    font = (jo_font *)jo_malloc_with_behaviour(sizeof(*font), JO_MALLOC_TRY_REUSE_BLOCK);
    if (font == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("Out of memory #1");
#endif
        return (JO_NULL);
    }
    char_count = jo_strlen(mapping);
    font_tileset = (jo_tile *)jo_malloc_with_behaviour(sizeof(*font_tileset) * char_count, JO_MALLOC_TRY_REUSE_BLOCK);
    if (font_tileset == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("Out of memory #2");
#endif
        jo_free(font);
        return (JO_NULL);
    }
    font->spacing = letter_width + letter_spacing;
    font->start_ascii = 127;
    JO_ZERO(font->end_ascii);
    JO_ZERO(x);
    JO_ZERO(y);
    font->z_index = 100;

    // track number of newline characters
    JO_ZERO(newlines);

    // we need to iterate every character of the input
    // regardless of changes to char_count
    end = char_count;

    // actual map of characters without newlines
    // that will correspond to the updated char_count
    char charmap[char_count];

    for (JO_ZERO(i); i < end; i++) {
        // the index in the tileset of the current character
        c = i - newlines;

        if (mapping[i] == '\n') {
            --char_count;
            ++newlines;
            x = 0;
            y = newlines * letter_height;
            continue;
        }

        font->start_ascii = JO_MIN(mapping[i], font->start_ascii);
        font->end_ascii   = JO_MAX(mapping[i], font->end_ascii);

        font_tileset[c].width  = letter_width;
        font_tileset[c].height = letter_height;
        font_tileset[c].x      = x;
        font_tileset[c].y      = y;

        // used later for the lookup table
        charmap[c] = mapping[i];
        x += letter_width;
    }
#ifdef JO_COMPILE_WITH_TGA_SUPPORT
    if (jo_endwith(filename, ".BIN"))
#endif
        first_sprite_id = jo_sprite_add_bin_tileset(sub_dir, filename, transparent_color, font_tileset, char_count);
#ifdef JO_COMPILE_WITH_TGA_SUPPORT
    else
        first_sprite_id = jo_sprite_add_tga_tileset(sub_dir, filename, transparent_color, font_tileset, char_count);
#endif
    if (first_sprite_id < 0)
    {
#ifdef JO_DEBUG
        jo_core_error("Fail to load %s", filename);
#endif
        jo_free(font);
        jo_free(font_tileset);
        return (JO_NULL);
    }
    font->lookup_table = (short *)jo_malloc_with_behaviour(sizeof(*font->lookup_table) * (font->end_ascii - font->start_ascii + 1), JO_MALLOC_TRY_REUSE_BLOCK);
    if (font->lookup_table == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("Out of memory #3");
#endif
        // (the sprites of the characters too: the last ones)
        if (first_sprite_id + char_count - 1 == jo_get_last_sprite_id())
            jo_sprite_free_from(first_sprite_id);
        jo_free(font);
        jo_free(font_tileset);
        return (JO_NULL);
    }
    // Unknown characters are displayed with the first sprite
    for (JO_ZERO(i); i <= font->end_ascii - font->start_ascii; ++i)
        font->lookup_table[i] = first_sprite_id;
    for (JO_ZERO(i); i < char_count; ++i)
    {
        font->lookup_table[(charmap[i] -  font->start_ascii)] = first_sprite_id + i;
        __jo_pc_letter(JO_MULT_BY_8(__jo_sprite_def[first_sprite_id + i].adr), letter_width, letter_height, charmap[i], i == 0);
    }
    jo_free(font_tileset);
    return (font);
}

#endif /* !JO_COMPILE_WITH_FS_SUPPORT */

void            jo_font_print(const jo_font * const font, int x, int y, float scale, char *str)
{
    int         spacing;
    jo_fixed    fixed_scale;

    if (font == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("font is null");
#endif
        return ;
    }
    if (str == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("str is null");
#endif
        return ;
    }
    // (the scale in fixed numbers: no float computed)
    fixed_scale = jo_float2fixed(scale);
    jo_sprite_change_sprite_scale_fixed(fixed_scale);
    spacing = jo_fixed2int(font->spacing * fixed_scale);
    const int first = font->start_ascii;
    const unsigned int count = JO_MAX(0, font->end_ascii - first + 1);
    const short * const lookup = font->lookup_table;
    const int z = font->z_index;
    char ch;
    while ((ch = *str++) != 0)
    {
        const unsigned int index = (unsigned int)(ch - first);
        if (ch == '\t')
            x += JO_MULT_BY_4(spacing);
        else if (ch != ' ' && index < count)
            jo_sprite_draw3D2(lookup[index], x, y, z);
        x += spacing;
    }
    jo_sprite_restore_sprite_scale();
}

void            jo_font_print_centered(const jo_font * const font, int x, int y, float scale, char *str)
{
    int         spacing;
    int         len;
    jo_fixed    fixed_scale;

    if (font == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("font is null");
#endif
        return ;
    }
    if (str == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("str is null");
#endif
        return ;
    }
    len = jo_strlen(str);
    fixed_scale = jo_float2fixed(scale);
    jo_sprite_change_sprite_scale_fixed(fixed_scale);
    spacing = jo_fixed2int(font->spacing * fixed_scale);
    x -= JO_DIV_BY_2(jo_fixed2int((len - 1) * font->spacing * fixed_scale));
    const int first = font->start_ascii;
    const unsigned int count = JO_MAX(0, font->end_ascii - first + 1);
    const short * const lookup = font->lookup_table;
    const int z = font->z_index;
    char ch;
    while ((ch = *str++) != 0)
    {
        const unsigned int index = (unsigned int)(ch - first);
        if (ch == '\t')
            x += JO_MULT_BY_4(spacing);
        else if (ch != ' ' && index < count)
            jo_sprite_draw3D(lookup[index], x, y, z);
        x += spacing;
    }
    jo_sprite_restore_sprite_scale();
}

void                jo_font_free(jo_font * const font)
{
#ifdef JO_DEBUG
    if (font == JO_NULL)
    {
        jo_core_error("font is null");
        return ;
    }
#endif
    int             first;
    int             last;
    int             i;

    // The sprites of its characters (from the smallest id to the biggest in its table): given back when they are the last
    // sprites, a font loaded at each screen used up the sprites
    first = font->lookup_table[0];
    last = first;
    for (JO_ZERO(i); i <= font->end_ascii - font->start_ascii; ++i)
    {
        first = JO_MIN(first, font->lookup_table[i]);
        last = JO_MAX(last, font->lookup_table[i]);
    }
    if (first >= 0 && last == jo_get_last_sprite_id())
        jo_sprite_free_from(first);
    jo_free(font->lookup_table);
    jo_free(font);
}

/** @brief The characters of jo_font_create_printf(): the ones of the ASCII code that are seen */
# define JO_FONT_PRINTF_FIRST       (' ')
# define JO_FONT_PRINTF_LAST        ('~')
# define JO_FONT_PRINTF_SIZE        (8)

// (without the font of jo_printf(): the linker of the Saturn drops this function when nothing calls it, Windows' refuses it)
#if !defined(JO_PC) || defined(JO_COMPILE_WITH_PRINTF_SUPPORT)
jo_font             *jo_font_create_printf(const jo_color color)
{
    jo_color                pixels[JO_FONT_PRINTF_SIZE * JO_FONT_PRINTF_SIZE];
    const unsigned char     *glyph;
    jo_font                 *font;
    jo_img                  image;
    unsigned int            line;
    int                     i;
    int                     c;

    font = (jo_font *)jo_malloc(sizeof(*font));
    if (font == JO_NULL)
        return (JO_NULL);
    font->lookup_table = (short *)jo_malloc((JO_FONT_PRINTF_LAST - JO_FONT_PRINTF_FIRST + 1) * sizeof(*font->lookup_table));
    if (font->lookup_table == JO_NULL)
    {
        jo_free(font);
        return (JO_NULL);
    }
    font->start_ascii = JO_FONT_PRINTF_FIRST;
    font->end_ascii = JO_FONT_PRINTF_LAST;
    font->spacing = JO_FONT_PRINTF_SIZE;
    font->z_index = 100;
    image.width = image.height = JO_FONT_PRINTF_SIZE;
    image.data = pixels;
    for (c = JO_FONT_PRINTF_FIRST; c <= JO_FONT_PRINTF_LAST; ++c)
    {
        glyph = __jo_vdp2_get_printf_glyph((char)c);
        for (JO_ZERO(i); i < JO_FONT_PRINTF_SIZE; ++i)
            for (line = 0; line < JO_FONT_PRINTF_SIZE; ++line)
                pixels[i * JO_FONT_PRINTF_SIZE + line] = glyph[i] & (0x80 >> line) ? color : JO_COLOR_Transparent;
        font->lookup_table[c - JO_FONT_PRINTF_FIRST] = (short)jo_sprite_add_image_4bits_lut(&image);
    }
    return (font);
}
#endif

/*
** END OF FILE
*/
