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
#include "jo/malloc.h"
#include "jo/fs.h"
#include "jo/image.h"
#include "jo/math.h"
#include "jo/colors.h"
#include "jo/vdp1_command_pipeline.h"
#include "jo/sprites.h"
#include "jo/tga.h"

#ifdef JO_COMPILE_WITH_SPRITE_HASHTABLE
extern int      __jo_hash_table[JO_MAX_SPRITE];
#endif

/** @brief The pixels of a BIN image: their 2 bytes swapped, the transparent color replaced
 *  @param dest Pixels (can be src - 2 pixels: the image read in place, after its header)
 *  @param src Pixels of the file
 *  @param size Pixel count
 *  @param transparent_color Color replaced by JO_COLOR_Transparent (JO_COLOR_Transparent: none)
 *  @remarks 2 pixels per step when both are aligned on 4 bytes (15 cycles per pixel by 16 bits)
 */
static void             jo_bin_copy_pixels(jo_color *dest, const unsigned short *src, int size, const jo_color transparent_color)
{
    __jo_uint32_alias       *d32;
    const __jo_uint32_alias *s32;
    unsigned int        w;
    register int        i;

    if ((((unsigned int)dest | (unsigned int)src) & 3) == 0)
    {
        d32 = (__jo_uint32_alias *)dest;
        s32 = (const __jo_uint32_alias *)src;
        for (i = size >> 1; i > 0; --i)
        {
            w = *s32++;
            w = ((w >> 8) & 0x00FF00FFu) | ((w << 8) & 0xFF00FF00u);
            if (transparent_color != JO_COLOR_Transparent)
            {
                if ((w >> 16) == transparent_color)
                    w = (w & 0xFFFFu) | ((unsigned int)JO_COLOR_Transparent << 16);
                if ((w & 0xFFFFu) == transparent_color)
                    w = (w & 0xFFFF0000u) | JO_COLOR_Transparent;
            }
            *d32++ = w;
        }
        dest = (jo_color *)d32;
        src = (const unsigned short *)s32;
        size &= 1;
    }
    for (i = 0; i < size; ++i)
    {
        dest[i] = jo_swap_endian_ushort(src[i]);
        if (transparent_color != JO_COLOR_Transparent && dest[i] == transparent_color)
            dest[i] = JO_COLOR_Transparent;
    }
}

#ifdef JO_COMPILE_WITH_FS_SUPPORT

unsigned short      *__jo_bin_load(jo_img *img, const char * const sub_dir, const char * const filename)
{
    unsigned short  *stream;
    int             len;

    stream = (unsigned short *)jo_fs_read_file_in_dir(filename, sub_dir, &len);
    if (stream == JO_NULL)
        return (JO_NULL);
    // (a file shorter than its header and its pixels, truncated or not a BIN image: the pixels were read after the end of
    // its buffer)
    if (len < 4 || (unsigned int)jo_swap_endian_ushort(*stream) * jo_swap_endian_ushort(*(stream + 1)) > (unsigned int)(len - 4) / 2)
    {
#ifdef JO_DEBUG
        jo_core_error("%s: Bad BIN image", filename);
#endif
        jo_free(stream);
        return (JO_NULL);
    }
    img->width = jo_swap_endian_ushort(*stream);
    img->height = jo_swap_endian_ushort(*(stream + 1));
    if (img->data == JO_NULL)
        img->data = stream;
    if (img->data == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("Out of memory");
#endif
        jo_free(stream);
        return (JO_NULL);
    }
    return (stream);
}

#endif /* !JO_COMPILE_WITH_FS_SUPPORT */

void	                jo_free_img(void * const img)
{
#ifdef JO_DEBUG
    if (img == JO_NULL)
    {
        jo_core_error("img is null");
        return ;
    }
#endif
    jo_free(((jo_raw_img *)img)->data);
    ((jo_raw_img *)img)->data = JO_NULL;
}

bool                    jo_bin_loader_from_stream(jo_img *img, char *stream, const jo_color transparent_color)
{
    register int        size;
    unsigned short      *data;

    // The header and the pixels are 16 bits values (little endian, swapped below)
    data = (unsigned short *)stream;
    img->width = jo_swap_endian_ushort(*data);
    img->height = jo_swap_endian_ushort(*(data + 1));
    if (img->data == JO_NULL)
        img->data = (unsigned short *)jo_malloc(img->height * img->width * sizeof(*img->data));
    if (img->data == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("Out of memory");
#endif
        return (false);
    }
    data += 2; /* Jump header */
    size = img->width * img->height;
    jo_bin_copy_pixels(img->data, data, size, transparent_color);
    return (true);
}

#ifdef JO_COMPILE_WITH_FS_SUPPORT

bool                    jo_bin_loader(jo_img *img, const char * const sub_dir, const char *const filename, const jo_color transparent_color)
{
    register int        size;
    unsigned short      *stream;
    unsigned short      *stream_begin;

    stream = __jo_bin_load(img, sub_dir, filename);
    if (stream == JO_NULL)
        return (false);
    stream_begin = stream;
    stream += 2; /* Jump header */
    size = img->width * img->height;
    jo_bin_copy_pixels(img->data, stream, size, transparent_color);
    if (stream_begin != img->data)
        jo_free(stream_begin);
    return (true);
}

#endif /* !JO_COMPILE_WITH_FS_SUPPORT */

void	                jo_replace_color(const jo_img * const img, const jo_color src_color, const jo_color dest_color)
{
    register int        i;
    register int        end;
#ifdef JO_DEBUG
    if (img == JO_NULL)
    {
        jo_core_error("img is null");
        return ;
    }
#endif
    end = img->width * img->height;
    for (JO_ZERO(i); i < end; ++i)
        if (img->data[i] == src_color)
            img->data[i] = dest_color;
}

#ifdef JO_COMPILE_WITH_FS_SUPPORT

int		                    jo_sprite_add_bin_tileset(const char * const sub_dir, const char * const filename, const jo_color transparent_color, const jo_tile * const tileset, const unsigned int tile_count)
{
    unsigned short          *stream;
    unsigned short          *stream_begin;
    jo_img                  full_image;
    jo_img                  tile_image;
    register int		    x;
    register int		    y;
    register unsigned int   i;
    int						first_id;

#ifdef JO_DEBUG
    if (filename == JO_NULL)
    {
        jo_core_error("filename is null");
        return (-1);
    }
#endif
    full_image.data = (unsigned short *)-1;/* Disable allocation in __jo_bin_load() */
    stream = __jo_bin_load(&full_image, sub_dir, filename);
    if (stream == JO_NULL)
        return (-1);
    stream_begin = stream;
    stream += 2; /* Jump header */
    first_id = -1;
    for (JO_ZERO(i); i < tile_count; ++i)
    {
#ifdef JO_DEBUG
        if (JO_MOD_POW2(tileset[i].width, 8) != 0)
        {
            jo_core_error("%s: Image width must be a multiple of 8", filename);
            if (first_id >= 0)
                jo_sprite_free_from(first_id);
            jo_free(stream_begin);
            return (-1);
        }
#endif
        // (a tile out of the image: read after the file)
        if (tileset[i].x < 0 || tileset[i].y < 0 || tileset[i].x + tileset[i].width > full_image.width || tileset[i].y + tileset[i].height > full_image.height)
        {
#ifdef JO_DEBUG
            jo_core_error("%s: tile %d out of the image", filename, i);
#endif
            if (first_id >= 0)
                jo_sprite_free_from(first_id);
            jo_free(stream_begin);
            return (-1);
        }
        tile_image.width = tileset[i].width;
        tile_image.height = tileset[i].height;
        tile_image.data = (unsigned short *)jo_malloc_with_behaviour(tile_image.height * tile_image.width * sizeof(*tile_image.data), JO_MALLOC_TRY_REUSE_BLOCK);
        if (tile_image.data == JO_NULL)
        {
#ifdef JO_DEBUG
            jo_core_error("%s: Out of memory", filename);
#endif
            // Remove the tiles already added
            if (first_id >= 0)
                jo_sprite_free_from(first_id);
            jo_free(stream_begin);
            return (-1);
        }
        // (a row at a time)
        for (JO_ZERO(y); y < tile_image.height; ++y)
            jo_bin_copy_pixels(tile_image.data + y * tile_image.width, stream + tileset[i].x + (y + tileset[i].y) * full_image.width,
                               tile_image.width, transparent_color);
        x = jo_sprite_add(&tile_image);
        jo_free_img(&tile_image);
        // (the sprites full: the ids after the last one added were given to the font)
        if (x < 0)
        {
            if (first_id >= 0)
                jo_sprite_free_from(first_id);
            jo_free(stream_begin);
            return (-1);
        }
        if (first_id < 0)
            first_id = x;
    }
    jo_free(stream_begin);
    return (first_id);
}

int						jo_sprite_add_bin(const char * const sub_dir, const char * const filename, const jo_color transparent_color)
{
    jo_img				img;
    int					id;

#ifdef JO_DEBUG
    if (filename == JO_NULL)
    {
        jo_core_error("filename is null");
        return (-1);
    }
#endif
    img.data = JO_NULL;
    if (!jo_bin_loader(&img, sub_dir, filename, transparent_color))
        return (-1);
#ifdef JO_DEBUG
    if (JO_MOD_POW2(img.width, 8) != 0)
    {
        jo_core_error("%s: Image width must be a multiple of 8", filename);
        jo_free(img.data);
        return (-1);
    }
#endif
    id = jo_sprite_add(&img);
    jo_free_img(&img);
#ifdef JO_COMPILE_WITH_SPRITE_HASHTABLE
    if (id >= 0)
        __jo_hash_table[id] = jo_4_char_hash(filename);
#endif
    return (id);
}

int						jo_sprite_add_bin_4bits_lut(const char * const sub_dir, const char * const filename, const jo_color transparent_color)
{
    jo_img				img;
    int					id;

    img.data = JO_NULL;
    if (!jo_bin_loader(&img, sub_dir, filename, transparent_color))
        return (-1);
    // (more than 15 colors: RGB)
    id = jo_sprite_add_image_4bits_lut(&img);
    if (id < 0)
        id = jo_sprite_add(&img);
    jo_free_img(&img);
#ifdef JO_COMPILE_WITH_SPRITE_HASHTABLE
    if (id >= 0)
        __jo_hash_table[id] = jo_4_char_hash(filename);
#endif
    return (id);
}

#endif /* !JO_COMPILE_WITH_FS_SUPPORT */

int						jo_sprite_add_bin_from_stream(char *stream, const jo_color transparent_color)
{
    jo_img				img;
    int					id;

#ifdef JO_DEBUG
    if (stream == JO_NULL)
    {
        jo_core_error("stream is null");
        return (-1);
    }
#endif
    img.data = JO_NULL;
    if (!jo_bin_loader_from_stream(&img, stream, transparent_color))
        return (-1);
#ifdef JO_DEBUG
    if (JO_MOD_POW2(img.width, 8) != 0)
    {
        jo_core_error("Image width must be a multiple of 8");
        jo_free(img.data);
        return (-1);
    }
#endif
    id = jo_sprite_add(&img);
    jo_free_img(&img);
    return (id);
}

#ifdef JO_COMPILE_WITH_FS_SUPPORT

int							jo_sprite_add_image_pack(const char * const sub_dir, const char * const filename, const jo_color transparent_color)
{
    char                    *stream_begin;
    char                    *stream;
    register int			i;
    int						first_id;
    int						res;
    int						count;
    char                    filenames[JO_MAX_FILE_IN_IMAGE_PACK][JO_MAX_FILENAME_LENGTH];

    first_id = -1;
    JO_ZERO(count);
    JO_ZERO(res);
    if ((stream = jo_fs_read_file_in_dir(filename, sub_dir, 0)) == JO_NULL)
        return (-1);
    stream_begin = stream;
    while (*stream)
    {
        while (*stream && jo_tools_is_whitespace(*stream))
            ++stream;
        if (!*stream)
            break;
        // (checked in all the builds: the names are in a table of the stack)
        if (count >= JO_MAX_FILE_IN_IMAGE_PACK)
        {
#ifdef JO_DEBUG
            jo_core_error("Please increase JO_MAX_FILE_IN_IMAGE_PACK");
#endif
            jo_free(stream_begin);
            return (-1);
        }
        // (a name longer than JO_MAX_FILENAME_LENGTH - 1 characters is cut: not written after its place)
        for (JO_ZERO(i); *stream && !jo_tools_is_whitespace(*stream); ++stream)
            if (i < JO_MAX_FILENAME_LENGTH - 1)
                filenames[count][i++] = *stream;
        JO_ZERO(filenames[count][i]);
        ++count;
    }
    for (JO_ZERO(i); i < count; ++i)
    {
        if (jo_endwith(filenames[i], ".BIN"))
            res = jo_sprite_add_bin(sub_dir, filenames[i], transparent_color);
#ifdef JO_COMPILE_WITH_TGA_SUPPORT
        else
            res = jo_sprite_add_tga(sub_dir, filenames[i], transparent_color);
#endif
        if (first_id < 0)
            first_id = res;
    }
    jo_free(stream_begin);
    return (first_id);
}

#endif /* !JO_COMPILE_WITH_FS_SUPPORT */

/*
** Sprite packs (see Documentation/sprite_pack_format.md)
*/

/** @brief "JSP1", the count of textures; each texture: width, height, anchor x and y, 16 colors, the pixels (2 per byte) */
#define JO_SPRITE_PACK_MAGIC                "JSP1"
#define JO_SPRITE_PACK_MAGIC_SIZE           (4)
#define JO_SPRITE_PACK_COUNT_SIZE           (2)
#define JO_SPRITE_PACK_HEADER_WORDS         (4)
#define JO_SPRITE_PACK_COLORS               (16)
#define JO_SPRITE_PACK_PIXELS_PER_BYTE      (2)
#define JO_SPRITE_PACK_WIDTH_STEP           (8)
#define JO_SPRITE_PACK_ENTRY_BYTES          ((JO_SPRITE_PACK_HEADER_WORDS + JO_SPRITE_PACK_COLORS) * sizeof(unsigned short))
/** @brief The sectors read at once from a pack (its textures one after the other: few calls of the CD) */
#define JO_SPRITE_PACK_READ_SECTORS         (16)

/** @brief A pack read from a file or from the memory */
typedef struct
{
#ifdef JO_COMPILE_WITH_FS_SUPPORT
    jo_file                                 *file;
#endif
    const unsigned char                     *data;
    int                                     left;
}                                           jo_sprite_pack_reader;

static bool                                 jo_sprite_pack_read(jo_sprite_pack_reader * const r, void * const dst, const unsigned int n)
{
#ifdef JO_COMPILE_WITH_FS_SUPPORT
    if (r->file != JO_NULL)
        return (jo_fs_read_exact(r->file, dst, n));
#endif
    if ((int)n > r->left)
        return (false);
    jo_memcpy(dst, r->data, n);
    r->data += n;
    r->left -= (int)n;
    return (true);
}

static  __jo_force_inline unsigned short    jo_sprite_pack_word(const unsigned char * const p, const int index)
{
    return ((unsigned short)((p[2 * index] << 8) | p[2 * index + 1]));
}

/** @brief The pixels and the colors of a 16 colors texture put in the place of the ones of a sprite of the same size
 *  @return false if its size is not the same or the sprite has no table */
static bool                                 jo_sprite_pack_replace(const int sprite_id, unsigned char * const pixels, const int width,
                                                                   const int height, const jo_color * const lut)
{
    jo_img_4bits                            img;
    jo_color                                *colors;
    int                                     c;

    if (sprite_id > jo_get_last_sprite_id())
        return (false);
    colors = jo_sprite_get_lut(sprite_id);
    if (jo_sprite_get_width(sprite_id) != width || jo_sprite_get_height(sprite_id) != height || colors == JO_NULL)
        return (false);
    img.width = (unsigned short)width;
    img.height = (unsigned short)height;
    img.data = pixels;
    jo_sprite_replace_4bits_image(&img, sprite_id);
    for (JO_ZERO(c); c < JO_SPRITE_PACK_COLORS; ++c)
        colors[c] = lut[c];
    return (true);
}

/** @brief Read the textures of a pack
 *  @param r The pack
 *  @param palette_code -1: RGB tables; else added to the palette indexes of the tables (see jo_sprite_add_pack_palette())
 *  @param color_codes JO_NULL: each texture with its table; else color bank mode (see jo_sprite_add_pack_bank())
 *  @param max_count Size of color_codes
 *  @param replace -1: the textures added; else the sprite Id of the first sprite replaced (see jo_sprite_replace_pack())
 *  @return Sprite Id of the first texture, -1 if failed
 */
static int                                  jo_sprite_pack_load(jo_sprite_pack_reader * const r, const int palette_code,
                                                                unsigned short * const color_codes, const int max_count,
                                                                const int replace)
{
    jo_img_4bits                            img;
    unsigned char                           head[JO_SPRITE_PACK_ENTRY_BYTES];
    unsigned char                           *pixels;
    unsigned int                            capacity;
    unsigned int                            bytes;
    jo_color                                lut[JO_SPRITE_PACK_COLORS];
    bool                                    ok;
    int                                     first;
    int                                     count;
    int                                     width;
    int                                     height;
    int                                     id;
    int                                     i;
    int                                     c;

    if (!jo_sprite_pack_read(r, head, JO_SPRITE_PACK_MAGIC_SIZE + JO_SPRITE_PACK_COUNT_SIZE))
        return (-1);
    if (jo_memcmp(head, JO_SPRITE_PACK_MAGIC, JO_SPRITE_PACK_MAGIC_SIZE) != 0)
    {
#ifdef JO_DEBUG
        jo_core_error("Not a sprite pack (JSP1)");
#endif
        return (-1);
    }
    count = jo_sprite_pack_word(head + JO_SPRITE_PACK_MAGIC_SIZE, 0);
    if (color_codes != JO_NULL && count > max_count)
        return (-1);
    pixels = JO_NULL;
    JO_ZERO(capacity);
    first = -1;
    ok = count > 0;
    for (JO_ZERO(i); ok && i < count; ++i)
    {
        ok = false;
        if (!jo_sprite_pack_read(r, head, JO_SPRITE_PACK_ENTRY_BYTES))
            break;
        width = jo_sprite_pack_word(head, 0);
        height = jo_sprite_pack_word(head, 1);
        if (width == 0 || height == 0 || JO_MOD_POW2(width, JO_SPRITE_PACK_WIDTH_STEP) != 0)
        {
#ifdef JO_DEBUG
            jo_core_error("Sprite pack: texture %d is %d x %d (a width multiple of 8)", i, width, height);
#endif
            break;
        }
        bytes = (unsigned int)(width * height / JO_SPRITE_PACK_PIXELS_PER_BYTE);
        // (the buffer of the biggest texture so far: one allocation for most of the pack)
        if (bytes > capacity)
        {
            if (pixels != JO_NULL)
                jo_free(pixels);
            pixels = (unsigned char *)jo_malloc(bytes);
            capacity = bytes;
        }
        if (pixels == JO_NULL || !jo_sprite_pack_read(r, pixels, bytes))
            break;
        if (color_codes != JO_NULL)
        {
            color_codes[i] = (unsigned short)(palette_code + JO_MULT_BY_16(jo_sprite_pack_word(head, JO_SPRITE_PACK_HEADER_WORDS)));
            img.width = (unsigned short)width;
            img.height = (unsigned short)height;
            img.data = pixels;
            id = jo_sprite_add_4bits_image(&img);
        }
        else
        {
            for (JO_ZERO(c); c < JO_SPRITE_PACK_COLORS; ++c)
            {
                lut[c] = jo_sprite_pack_word(head, JO_SPRITE_PACK_HEADER_WORDS + c);
                if (palette_code >= 0 && lut[c] != 0)
                    lut[c] = (jo_color)(palette_code + lut[c]);
            }
            if (replace >= 0)
                id = jo_sprite_pack_replace(replace + i, pixels, width, height, lut) ? replace + i : -1;
            else
                id = jo_sprite_add_4bits_lut(pixels, (unsigned short)width, (unsigned short)height, lut);
        }
        if (id < 0)
            break;
        jo_sprite_set_anchor(id, (short)jo_sprite_pack_word(head, 2), (short)jo_sprite_pack_word(head, 3));
        if (i == 0)
            first = id;
        ok = true;
    }
    if (pixels != JO_NULL)
        jo_free(pixels);
    if (ok)
        return (first);
    // (the sprites added by the call freed: the next ones are added in their place)
    if (replace < 0 && first >= 0)
        jo_sprite_free_from(first);
    return (-1);
}

int                                         jo_sprite_add_pack_from_memory(const void * const data, const int length)
{
    jo_sprite_pack_reader                   r;

    if (data == JO_NULL)
        return (-1);
#ifdef JO_COMPILE_WITH_FS_SUPPORT
    r.file = JO_NULL;
#endif
    r.data = (const unsigned char *)data;
    r.left = length;
    return (jo_sprite_pack_load(&r, -1, JO_NULL, 0, -1));
}

#ifdef JO_COMPILE_WITH_FS_SUPPORT

static int                                  jo_sprite_pack_load_file(const char * const filename, const int palette_code,
                                                                     unsigned short * const color_codes, const int max_count,
                                                                     const int replace)
{
    jo_sprite_pack_reader                   r;
    jo_file                                 file;
    bool                                    opened;
    int                                     sectors;
    int                                     first;

    sectors = jo_fs_get_read_sector_count();
    jo_fs_set_read_sector_count(JO_SPRITE_PACK_READ_SECTORS);
    opened = jo_fs_open(&file, filename);
    jo_fs_set_read_sector_count(sectors);
    if (!opened)
        return (-1);
    r.file = &file;
    r.data = JO_NULL;
    JO_ZERO(r.left);
    first = jo_sprite_pack_load(&r, palette_code, color_codes, max_count, replace);
    jo_fs_close(&file);
    return (first);
}

int                                         jo_sprite_add_pack(const char * const filename)
{
    return (jo_sprite_pack_load_file(filename, -1, JO_NULL, 0, -1));
}

int                                         jo_sprite_add_pack_palette(const char * const filename, const int palette_code)
{
    return (jo_sprite_pack_load_file(filename, palette_code, JO_NULL, 0, -1));
}

int                                         jo_sprite_add_pack_bank(const char * const filename, const int palette_code,
                                                                    unsigned short * const color_codes, const int max_count)
{
    if (color_codes == JO_NULL)
        return (-1);
    return (jo_sprite_pack_load_file(filename, palette_code, color_codes, max_count, -1));
}

bool                                        jo_sprite_replace_pack(const char * const filename, const int first_sprite_id)
{
    if (first_sprite_id < 0)
        return (false);
    return (jo_sprite_pack_load_file(filename, -1, JO_NULL, 0, first_sprite_id) >= 0);
}

#endif /* !JO_COMPILE_WITH_FS_SUPPORT */

/*
** END OF FILE
*/
