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

#include <stdbool.h>
#include "jo/conf.h"

#ifdef JO_COMPILE_WITH_FS_SUPPORT

#include "jo/types.h"
#include "jo/sega_saturn.h"
#include "jo/smpc.h"
#include "jo/core.h"
#include "jo/tools.h"
#include "jo/malloc.h"
#include "jo/fs.h"
#include "jo/math.h"
#include "jo/colors.h"
#include "jo/vdp1_command_pipeline.h"
#include "jo/sprites.h"
#include "jo/palette.h"
#ifdef JO_COMPILE_WITH_3D_SUPPORT
# include "jo/list.h"
# include "jo/3d.h"
# include "jo/model.h"
# include "jo/light.h"
# include "jo/glow.h"
#endif
#include "jo/level.h"
#ifdef JO_COMPILE_WITH_3D_SUPPORT
# include "jo/lamp.h"
# include "jo/vdp2.h"
# include "jo/transparency.h"
# include "jo/scene.h"
# include "internal/3d.h"
#endif

/** @brief Sections known by this engine and their versions: a required section must be known (else the level is refused) */
static const unsigned int           __jo_level_known[][2] =
{
    {JO_LEVEL_SECTION_INFO, JO_LEVEL_INFO_VERSION},
    {JO_LEVEL_SECTION_STRS, JO_LEVEL_STRS_VERSION},
    {JO_LEVEL_SECTION_TERR, JO_LEVEL_TERR_VERSION},
    {JO_LEVEL_SECTION_PLNT, JO_LEVEL_PLNT_VERSION},
    {JO_LEVEL_SECTION_MODL, JO_LEVEL_MODL_VERSION},
    {JO_LEVEL_SECTION_MBOX, JO_LEVEL_MBOX_VERSION},
    {JO_LEVEL_SECTION_INST, JO_LEVEL_INST_VERSION},
    {JO_LEVEL_SECTION_DECL, JO_LEVEL_DECL_VERSION},
    {JO_LEVEL_SECTION_ENTI, JO_LEVEL_ENTI_VERSION},
    {JO_LEVEL_SECTION_PROP, JO_LEVEL_PROP_VERSION},
    {JO_LEVEL_SECTION_LINK, JO_LEVEL_LINK_VERSION},
    {JO_LEVEL_SECTION_CELL, JO_LEVEL_CELL_VERSION},
    {JO_LEVEL_SECTION_PRTL, JO_LEVEL_PRTL_VERSION},
    {JO_LEVEL_SECTION_WEAP, JO_LEVEL_WEAP_VERSION},
    {JO_LEVEL_SECTION_TX16, JO_LEVEL_TX16_VERSION},
    {JO_LEVEL_SECTION_TX08, JO_LEVEL_TX08_VERSION},
    {JO_LEVEL_SECTION_LGHT, JO_LEVEL_LGHT_VERSION},
};

/** @brief Refuse a level (the reason is printed with JO_DEBUG) */
static jo_level                     *jo_level_refuse(jo_level * const level, const char * const filename, const char * const reason,
                                                     const unsigned int id)
{
#ifdef JO_DEBUG
    char                            name[5];

    name[0] = (char)(id >> 24);
    name[1] = (char)(id >> 16);
    name[2] = (char)(id >> 8);
    name[3] = (char)id;
    name[4] = '\0';
    jo_core_error("%s: %s %s", filename, reason, id ? name : "");
#else
    JO_UNUSED_ARG(filename);
    JO_UNUSED_ARG(reason);
    JO_UNUSED_ARG(id);
#endif
    jo_level_free(level);
    return (JO_NULL);
}

jo_level                            *jo_level_load(const char * const filename)
{
    jo_level                        *level;
    const jo_level_file_header      *header;
    const jo_level_directory_entry  *e;
    unsigned int                    k;
    unsigned int                    j;
    int                             len;
    bool                            known;

    level = (jo_level *)jo_malloc(sizeof(*level));
    if (level == JO_NULL)
        return (JO_NULL);
    jo_memset(level, 0, sizeof(*level));
    level->data = (unsigned char *)jo_fs_read_file(filename, &len);
    if (level->data == JO_NULL)
        return (jo_level_refuse(level, filename, "file not found", 0));
    level->size = (unsigned int)len;
    header = (const jo_level_file_header *)level->data;
    if (level->size < sizeof(*header) || header->magic != JO_LEVEL_MAGIC)
        return (jo_level_refuse(level, filename, "not a level file", 0));
    if (header->version > JO_LEVEL_FORMAT_VERSION)
        return (jo_level_refuse(level, filename, "newer file format", 0));
    // (by divisions: a corrupted count must not wrap around 32 bits)
    if (header->size > level->size || header->section_count > (level->size - sizeof(*header)) / sizeof(*e))
        return (jo_level_refuse(level, filename, "file too short", 0));
    level->directory = (const jo_level_directory_entry *)(level->data + sizeof(*header));
    level->section_count = header->section_count;
    for (k = 0, e = level->directory; k < level->section_count; ++k, ++e)
    {
        // (records read in place: aligned on 4 bytes for the SH-2. Records of 0 bytes: any count passed, the copy of an
        // older version (count x the size of the engine) wrapped around 32 bits, a small block written past its end)
        if (((e->offset | e->header_size | e->record_size) & 3) != 0 || e->offset > level->size ||
            e->size > level->size - e->offset || e->header_size > e->size ||
            (e->record_count != 0 && (e->record_size == 0 || e->record_size > (e->size - e->header_size) / e->record_count)))
            return (jo_level_refuse(level, filename, "invalid section", e->id));
        // A required section: this engine must know it, in this version or an older one
        known = false;
        for (j = 0; j < (sizeof(__jo_level_known) / sizeof(__jo_level_known[0])); ++j)
            if (__jo_level_known[j][0] == e->id && e->version <= __jo_level_known[j][1])
                known = true;
        if ((e->flags & JO_LEVEL_FLAG_REQUIRED) && !known)
            return (jo_level_refuse(level, filename, "required section not supported:", e->id));
        // (the strings end with a 0: a damaged section without it, the last string was read past the end of the file)
        if (e->id == JO_LEVEL_SECTION_STRS && e->size != 0 && level->data[e->offset + e->size - 1] == '\0')
        {
            level->strings = (const char *)(level->data + e->offset);
            level->strings_size = e->size;
        }
    }
    return (level);
}

void                                jo_level_free(jo_level * const level)
{
    unsigned int                    k;

    if (level == JO_NULL)
        return;
    for (k = 0; k < level->copy_count; ++k)
        jo_free(level->copies[k]);
    if (level->data != JO_NULL)
        jo_free(level->data);
    jo_free(level);
}

const jo_level_directory_entry      *jo_level_find_section(const jo_level * const level, const unsigned int id)
{
    unsigned int                    k;

    for (k = 0; k < level->section_count; ++k)
        if (level->directory[k].id == id)
            return (&level->directory[k]);
    return (JO_NULL);
}

const void                          *jo_level_section_data(const jo_level * const level, const unsigned int id)
{
    const jo_level_directory_entry  *e;

    e = jo_level_find_section(level, id);
    return (e != JO_NULL ? level->data + e->offset : JO_NULL);
}

/** @brief Copy items of an older version (smaller) with the default values of the missing fields
 *  @param level Level (the copy is freed with it)
 *  @param src Items in the file
 *  @param src_size Size of an item in the file
 *  @param size Size of an item for the engine
 *  @param defaults Default values (one item)
 *  @param count Number of items
 *  @return The copy, JO_NULL if the memory is full
 */
static void                         *jo_level_copy_items(jo_level * const level, const unsigned char *src, const unsigned int src_size,
                                                         const unsigned int size, const void * const defaults, const unsigned int count)
{
    unsigned char                   *copy;
    unsigned int                    k;

    if (level->copy_count >= JO_LEVEL_MAX_COPIES)
    {
#ifdef JO_DEBUG
        jo_core_error("Too many copies of older sections (max=%d)", JO_LEVEL_MAX_COPIES);
#endif
        return (JO_NULL);
    }
    // (a count of a damaged file must not wrap the size of the copy)
    if (size == 0 || count > 0xFFFFFFFFu / size)
        return (JO_NULL);
    copy = (unsigned char *)jo_malloc(size * JO_MAX(count, 1));
    if (copy == JO_NULL)
        return (JO_NULL);
    for (k = 0; k < count; ++k, src += src_size)
    {
        jo_memcpy(copy + k * size, defaults, size);
        jo_memcpy(copy + k * size, src, JO_MIN(src_size, size));
    }
    level->copies[level->copy_count++] = copy;
    return (copy);
}

const void                          *jo_level_get_header(jo_level * const level, const unsigned int id, const unsigned int size,
                                                         const void * const defaults)
{
    const jo_level_directory_entry  *e;

    e = jo_level_find_section(level, id);
    if (e == JO_NULL)
        return (JO_NULL);
    if (e->header_size >= size)
        return (level->data + e->offset);
    return (jo_level_copy_items(level, level->data + e->offset, e->header_size, size, defaults, 1));
}

const void                          *jo_level_get_records(jo_level * const level, const unsigned int id, const unsigned int size,
                                                          const void * const defaults, unsigned int * const count)
{
    const jo_level_directory_entry  *e;
    const unsigned char             *records;
    const void                      *result;

    *count = 0;
    e = jo_level_find_section(level, id);
    if (e == JO_NULL || e->record_count == 0)
        return (JO_NULL);
    records = level->data + e->offset + e->header_size;
    // The records of the file are used as they are when they have the same size (a newer, bigger record can't be used in
    // place: the structure of the engine is smaller than the step between the records)
    if (e->record_size == size)
        result = records;
    else if (e->record_size > size)
    {
        // Newer file: the fields of this engine (the first ones) are copied, the other fields are skipped
        result = jo_level_copy_items(level, records, e->record_size, size, records, e->record_count);
    }
    else
        result = jo_level_copy_items(level, records, e->record_size, size, defaults, e->record_count);
    // (the count only with the records: a copy can fail, out of memory or of copies)
    if (result != JO_NULL)
        *count = e->record_count;
    return (result);
}

const void                          *jo_level_get_array(const jo_level * const level, const unsigned int id, const unsigned int offset)
{
    const jo_level_directory_entry  *e;

    e = jo_level_find_section(level, id);
    if (e == JO_NULL || offset == 0 || offset >= e->size)
        return (JO_NULL);
    return (level->data + e->offset + offset);
}

const char                          *jo_level_string(const jo_level * const level, const unsigned int offset)
{
    if (level->strings == JO_NULL || offset >= level->strings_size)
        return ("");
    return (level->strings + offset);
}

/*
** Textures of 16 colors (section TX16)
*/

/** @brief An array of a section with all its bytes in the section (a damaged file: not read past its section)
 *  @return The array, JO_NULL if its offset is 0, if it is not aligned on align bytes or if it goes past the section
 */
static const void                   *jo_level_array_in_section(const jo_level * const level, const unsigned int id,
                                                               const unsigned int offset, const unsigned int size,
                                                               const unsigned int align)
{
    const jo_level_directory_entry  *e;

    e = jo_level_find_section(level, id);
    if (e == JO_NULL || offset == 0 || (offset & (align - 1)) != 0 || offset > e->size || size > e->size - offset)
        return (JO_NULL);
    return (level->data + e->offset + offset);
}

/** @brief The palette of the textures (color_count colors)
 *  @return The colors, JO_NULL if there are none, more than JO_PALETTE_MAX_COLORS or outside of the section
 */
static const jo_color               *jo_level_textures16_colors(jo_level * const level, const jo_level_tx16_header * const header)
{
    if (header == JO_NULL || header->color_count == 0 || header->color_count > JO_PALETTE_MAX_COLORS)
        return (JO_NULL);
    return ((const jo_color *)jo_level_array_in_section(level, JO_LEVEL_SECTION_TX16, header->colors,
                                                        header->color_count * sizeof(jo_color), sizeof(jo_color)));
}

bool                                jo_level_set_textures16_palette(jo_level * const level, const jo_palette * const palette)
{
    const jo_level_tx16_header      *header;
    const jo_color                  *colors;
    int                             k;

#ifdef JO_DEBUG
    if (level == JO_NULL || palette == JO_NULL)
    {
        jo_core_error("level or palette is null");
        return (false);
    }
#endif
    header = JO_LEVEL_HEADER(level, TX16, tx16);
    if ((colors = jo_level_textures16_colors(level, header)) == JO_NULL || palette->data == JO_NULL)
        return (false);
    // (the color RAM: written 16 bits at a time)
    for (JO_ZERO(k); k < header->color_count; ++k)
        palette->data[k] = colors[k];
    return (true);
}

bool                                jo_level_add_textures16(jo_level * const level, const jo_palette * const palette,
                                                            const int first, const int count, int * const sprite_ids)
{
    const jo_level_tx16_header      *header;
    const jo_level_tx16_record      *records;
    const jo_level_tx16_record      *t;
    const jo_color                  *colors;
    const unsigned char             *pixels;
    jo_color                        lut[16];
    unsigned int                    record_count;
    unsigned int                    c;
    int                             k;
    int                             v;

#ifdef JO_DEBUG
    if (level == JO_NULL || sprite_ids == JO_NULL)
    {
        jo_core_error("level or sprite_ids is null");
        return (false);
    }
#endif
    header = JO_LEVEL_HEADER(level, TX16, tx16);
    records = JO_LEVEL_RECORDS(level, TX16, tx16, &record_count);
    if (header == JO_NULL || records == JO_NULL || first < 0 || count < 0 || (unsigned int)count > record_count ||
        (unsigned int)first > record_count - (unsigned int)count)
        return (false);
    // (the colors: read for the RGB tables only, their array checked in both cases: a damaged section is refused)
    colors = jo_level_textures16_colors(level, header);
    pixels = (const unsigned char *)jo_level_array_in_section(level, JO_LEVEL_SECTION_TX16, header->pixels, header->pixel_size, 4);
    if (pixels == JO_NULL || (colors == JO_NULL && (palette == JO_NULL || header->color_count != 0)) ||
        (palette != JO_NULL && palette->id < 0))
        return (false);
    // The textures checked first: a damaged one, no sprite made (the pixels in the array, aligned for the DMA; the colors in
    // the palette)
    for (t = records + first, k = 0; k < count; ++k, ++t)
    {
        if (t->width == 0 || (t->width & 7) != 0 || t->height == 0 || (t->pixels & 3) != 0 || t->pixels > header->pixel_size ||
            (unsigned int)t->width * t->height / 2 > header->pixel_size - t->pixels)
            return (false);
        for (JO_ZERO(v); v < 16; ++v)
            if (t->colors[v] > header->color_count)
                return (false);
    }
    for (t = records + first, k = 0; k < count; ++k, ++t)
    {
        // The table: a color code of the palette (its blend ratio in the bits 12-11) or an RGB color (the MSB set: an entry
        // without it is a color code); 0 for a transparent pixel value
        for (JO_ZERO(v); v < 16; ++v)
        {
            c = t->colors[v];
            if (c == 0)
                JO_ZERO(lut[v]);
            else if (palette != JO_NULL)
                lut[v] = (jo_color)(((t->ratios[v] & 3) << 11) | jo_palette_color(palette, (int)c));
            else
                lut[v] = (jo_color)(colors[c - 1] | JO_COLOR_SATURN_MSB);
        }
        if ((sprite_ids[k] = jo_sprite_add_4bits_lut(pixels + t->pixels, t->width, t->height, lut)) < 0)
            return (false);
    }
    return (true);
}

/*
** Textures of 256 colors (section TX08)
*/

bool                                jo_level_set_textures8_palette(jo_level * const level, const jo_palette * const palette)
{
    const jo_level_tx08_header      *header;
    const jo_color                  *colors;
    int                             k;

#ifdef JO_DEBUG
    if (level == JO_NULL || palette == JO_NULL)
    {
        jo_core_error("level or palette is null");
        return (false);
    }
#endif
    header = JO_LEVEL_HEADER(level, TX08, tx08);
    if (header == JO_NULL || header->color_count == 0 || header->color_count > JO_PALETTE_MAX_COLORS || palette->data == JO_NULL ||
        (colors = (const jo_color *)jo_level_array_in_section(level, JO_LEVEL_SECTION_TX08, header->colors,
                                                              header->color_count * sizeof(jo_color), sizeof(jo_color))) == JO_NULL)
        return (false);
    // (the color RAM: written 16 bits at a time; the pixel value n is the color n of the palette: its data[n - 1])
    for (JO_ZERO(k); k < header->color_count; ++k)
        palette->data[k] = colors[k];
    return (true);
}

/** @brief The bytes of a texture of 256 colors and of its copies (each one at a multiple of 4 bytes) */
static unsigned int                 jo_level_texture8_size(const jo_level_tx08_record * const t)
{
    unsigned int                    size;
    int                             c;

    size = (unsigned int)t->width * t->height;
    for (JO_ZERO(c); c < t->copies; ++c)
        size = ((size + 3) & ~3u) + (unsigned int)(t->width >> (c + 1)) * (t->height >> (c + 1));
    return (size);
}

bool                                jo_level_add_textures8(jo_level * const level, const int first, const int count,
                                                           int * const sprite_ids)
{
    const jo_level_tx08_header      *header;
    const jo_level_tx08_record      *records;
    const jo_level_tx08_record      *t;
    const unsigned char             *pixels;
    jo_img_8bits                    img;
    unsigned int                    record_count;
    unsigned int                    offset;
    int                             k;
    int                             c;
    int                             id;

#ifdef JO_DEBUG
    if (level == JO_NULL || sprite_ids == JO_NULL)
    {
        jo_core_error("level or sprite_ids is null");
        return (false);
    }
#endif
    header = JO_LEVEL_HEADER(level, TX08, tx08);
    records = JO_LEVEL_RECORDS(level, TX08, tx08, &record_count);
    if (header == JO_NULL || records == JO_NULL || first < 0 || count < 0 || (unsigned int)count > record_count ||
        (unsigned int)first > record_count - (unsigned int)count)
        return (false);
    pixels = (const unsigned char *)jo_level_array_in_section(level, JO_LEVEL_SECTION_TX08, header->pixels, header->pixel_size, 4);
    if (pixels == JO_NULL)
        return (false);
    // The textures checked first: a damaged one, no sprite made (the pixels and the copies in the array, aligned for the DMA)
    for (t = records + first, k = 0; k < count; ++k, ++t)
    {
        if (t->width == 0 || (t->width & 7) != 0 || t->height == 0 || (t->pixels & 3) != 0 || t->copies > 2 ||
            t->pixels > header->pixel_size || jo_level_texture8_size(t) > header->pixel_size - t->pixels)
            return (false);
        for (c = 1; c <= t->copies; ++c)
            if ((t->width >> c) == 0 || ((t->width >> c) & 7) != 0 || (t->height >> c) == 0)
                return (false);
    }
    for (t = records + first, k = 0; k < count; ++k, ++t)
    {
        // (the texture, then its copies: the sprites after it, see jo_3d_set_texture_mipmap_copies())
        offset = t->pixels;
        for (JO_ZERO(c); c <= t->copies; ++c)
        {
            offset = (offset + 3) & ~3u;
            img.width = (unsigned short)(t->width >> c);
            img.height = (unsigned short)(t->height >> c);
            img.data = (unsigned char *)pixels + offset;
            if ((id = jo_sprite_add_8bits_image(&img)) < 0)
                return (false);
            if (c == 0)
                sprite_ids[k] = id;
            offset += (unsigned int)img.width * img.height;
        }
#ifdef JO_COMPILE_WITH_3D_SUPPORT
        if (t->copies > 0)
            jo_3d_set_texture_mipmap_copies(sprite_ids[k], sprite_ids[k] + 1, t->copies);
#endif
    }
    // (the pixels copied to the VRAM by the DMA from the level: the game may free it next)
    jo_dma_wait();
    return (true);
}

#ifdef JO_COMPILE_WITH_3D_SUPPORT

/*
** Lamps: see jo/lamp.h
*/

/** @brief A flame falls to JO_3D_LAMP_FULL - JO_LAMP_FLICKER_DEPTH; a lamp that pulses to JO_LAMP_PULSE_MIN, a turn of its
 *  wave in 360 / 6 units of time; the hue of a lamp that changes color for each unit of time */
#define JO_LAMP_FLICKER_DEPTH               (120)
#define JO_LAMP_PULSE_MIN                   (60)
#define JO_LAMP_PULSE_SPEED                 JO_DEG_TO_ANGLE(6)
#define JO_LAMP_HUE_SPEED                   (6)
/** @brief The sphere of a lamp: its sides, its color (the color of the lamp mixed with white), its turn for each unit of
 *  time (degrees) */
#define JO_LAMP_CORE_SLICES                 (6)
#define JO_LAMP_CORE_STACKS                 (4)
#define JO_LAMP_CORE_WHITE                  (128)
#define JO_LAMP_CORE_SPIN                   (4)
#define JO_LAMP_DEGREES_PER_TURN            (360)
/** @brief The value of a material lit by a lamp: the lamp + 1, the level of its table */
#define JO_LAMP_MATERIAL_LAMP_SHIFT         (8)
#define JO_LAMP_MATERIAL_LEVEL_MASK         (0xFF)
#define JO_LAMP_TABLE_COLORS                (16)
/** @brief The light of a table: the color of its lamp (8 bits) x the light of a level (x 256) x its level x the part of the
 *  lamp over its lowest (out of JO_3D_LAMP_FULL) */
#define JO_LAMP_TABLE_LIGHT_SHIFT           (24)

typedef struct
{
    jo_pos3D_fixed                  position;
    jo_3d_mesh                      *core;          // The lamp itself, JO_NULL: not seen
    jo_fixed                        core_bound;     // Radius of its bounding sphere
    short                           light;          // Id of its point light, -1: none (baked)
    short                           glow;           // Id of its glow, -1: none
    short                           glow_intensity; // Intensity of the glow of the lamp at its full intensity
    short                           intensity;      // 0 to JO_3D_LAMP_FULL
    short                           over_lowest;    // What its tables add: 0 (the lamp at its lowest) to JO_3D_LAMP_FULL
    unsigned short                  table_light;    // LGHT.table_light
    unsigned char                   effect;         // LGHT.effect
    unsigned char                   r;
    unsigned char                   g;
    unsigned char                   b;
    bool                            reflected;      // LGHT.reflected
    bool                            changed;        // Its tables are to write
}                                   jo_lamp;

/** @brief A color lookup table lit by a lamp: its colors in the VRAM, its colors without the lamp */
typedef struct
{
    jo_color                        *colors;
    jo_color                        base[JO_LAMP_TABLE_COLORS];
    unsigned char                   lamp;
    unsigned char                   level;
}                                   jo_lamp_table;

static jo_lamp                      *__jo_lamps = JO_NULL;
static int                          __jo_lamp_count = 0;
static jo_lamp_table                *__jo_lamp_tables = JO_NULL;
static int                          __jo_lamp_table_count = 0;

static __jo_force_inline jo_lamp    *jo_lamp_get(const int id)
{
    return (id < 0 || id >= __jo_lamp_count ? JO_NULL : &__jo_lamps[id]);
}

/** @brief The color of a lamp on its halo, on its sphere and on its light */
static void                         jo_lamp_apply_color(jo_lamp * const lamp)
{
    lamp->changed = true;
    if (lamp->glow >= 0)
        jo_3d_glow_set_color(lamp->glow, lamp->r, lamp->g, lamp->b);
    if (lamp->light >= 0)
        jo_3d_point_light_set_color(lamp->light, lamp->r, lamp->g, lamp->b);
    if (lamp->core != JO_NULL)
        jo_3d_set_mesh_color(lamp->core, jo_color_mix(JO_COLOR_RGB(lamp->r, lamp->g, lamp->b), JO_COLOR_White, JO_LAMP_CORE_WHITE));
}

/** @brief The intensity of a lamp on its halo and on its light; over_lowest: what its tables add */
static void                         jo_lamp_apply_intensity(jo_lamp * const lamp, const int intensity, const int over_lowest)
{
    if (lamp->intensity == intensity && lamp->over_lowest == over_lowest)
        return;
    lamp->intensity = (short)intensity;
    lamp->over_lowest = (short)over_lowest;
    lamp->changed = true;
    if (lamp->glow >= 0)
        jo_3d_glow_set_intensity(lamp->glow, lamp->glow_intensity * intensity / JO_3D_LAMP_FULL);
    if (lamp->light >= 0)
        jo_3d_point_light_set_intensity(lamp->light, intensity);
}

int                                 jo_3d_lamp_add(const jo_level_lght_record * const record)
{
    jo_lamp                         *lamp;

    if (__jo_lamps == JO_NULL && (__jo_lamps = (jo_lamp *)jo_malloc(JO_3D_LAMP_MAX * sizeof(*__jo_lamps))) == JO_NULL)
        return (-1);
    if (__jo_lamp_count >= JO_3D_LAMP_MAX)
        return (-1);
    lamp = &__jo_lamps[__jo_lamp_count];
    jo_memset(lamp, 0, sizeof(*lamp));
    lamp->position.x = jo_int2fixed(record->x);
    lamp->position.y = jo_int2fixed(record->y);
    lamp->position.z = jo_int2fixed(record->z);
    lamp->effect = (unsigned char)record->effect;
    lamp->table_light = record->table_light;
    lamp->glow_intensity = (short)record->glow_intensity;
    lamp->reflected = record->reflected != 0;
    lamp->r = record->r;
    lamp->g = record->g;
    lamp->b = record->b;
    lamp->intensity = JO_3D_LAMP_FULL;
    lamp->over_lowest = JO_3D_LAMP_FULL;
    lamp->light = (short)(record->baked ? -1 : jo_3d_point_light_add(&lamp->position, record->r, record->g, record->b, record->radius,
                                                                     record->strength));
    if (lamp->light >= 0 && record->moving)
    {
        jo_3d_point_light_set_shadows(lamp->light, false);
        jo_3d_point_light_set_sampled(lamp->light, false);
        jo_3d_point_light_set_dynamic(lamp->light, true);
    }
    lamp->glow = (short)(record->glow_radius == 0 ? -1 : jo_3d_glow_add(&lamp->position, record->r, record->g, record->b,
                                                                        record->glow_radius, record->glow_intensity));
    if (record->core_radius > 0 &&
        (lamp->core = jo_3d_create_sphere(record->core_radius, JO_LAMP_CORE_SLICES, JO_LAMP_CORE_STACKS)) != JO_NULL)
        lamp->core_bound = jo_int2fixed(record->core_radius + 1);
    jo_lamp_apply_color(lamp);
    return (__jo_lamp_count++);
}

int                                 jo_3d_lamps_add_level(jo_level * const level)
{
    const jo_level_lght_record      *records;
    unsigned int                    count;
    unsigned int                    i;
    int                             added;

    if (level == JO_NULL)
        return (0);
    records = JO_LEVEL_RECORDS(level, LGHT, lght, &count);
    for (JO_ZERO(i), JO_ZERO(added); i < count; ++i)
        if (jo_3d_lamp_add(&records[i]) >= 0)
            ++added;
    return (added);
}

/** @brief Keep a color lookup table lit by a lamp (once) */
static void                         jo_lamp_add_table(const int sprite_id, const int lamp, const int level)
{
    jo_lamp_table                   *table;
    jo_color                        *colors;
    int                             i;

    if (lamp < 0 || lamp >= __jo_lamp_count || (colors = jo_sprite_get_lut(sprite_id)) == JO_NULL)
        return;
    for (JO_ZERO(i); i < __jo_lamp_table_count; ++i)
        if (__jo_lamp_tables[i].colors == colors)
            return;
    if (__jo_lamp_tables == JO_NULL &&
        (__jo_lamp_tables = (jo_lamp_table *)jo_malloc(JO_3D_LAMP_TABLE_MAX * sizeof(*__jo_lamp_tables))) == JO_NULL)
        return;
    if (__jo_lamp_table_count >= JO_3D_LAMP_TABLE_MAX)
    {
#ifdef JO_DEBUG
        jo_core_error("Too many tables of lamps (max=%d)", JO_3D_LAMP_TABLE_MAX);
#endif
        return;
    }
    table = &__jo_lamp_tables[__jo_lamp_table_count++];
    table->colors = colors;
    table->lamp = (unsigned char)lamp;
    table->level = (unsigned char)level;
    for (JO_ZERO(i); i < JO_LAMP_TABLE_COLORS; ++i)
        table->base[i] = colors[i];
    __jo_lamps[lamp].changed = true;
}

void                                jo_3d_lamps_add_model_tables(const jo_3d_model * const model)
{
    unsigned int                    i;
    int                             sprite_id;

    if (model == JO_NULL)
        return;
    for (JO_ZERO(i); i < model->material_count; ++i)
        if (model->materials[i].user != 0 && (sprite_id = jo_3d_model_material_lut(model, i)) >= 0)
            jo_lamp_add_table(sprite_id, (int)(model->materials[i].user >> JO_LAMP_MATERIAL_LAMP_SHIFT) - 1,
                              (int)(model->materials[i].user & JO_LAMP_MATERIAL_LEVEL_MASK));
}

void                                jo_3d_lamps_reflect_in_floor(const jo_fixed floor_y, const int intensity)
{
    int                             i;

    for (JO_ZERO(i); i < __jo_lamp_count; ++i)
        if (__jo_lamps[i].reflected && __jo_lamps[i].glow >= 0)
            jo_3d_glow_add_reflection(__jo_lamps[i].glow, floor_y, intensity);
}

void                                jo_3d_lamps_update(const int time)
{
    const jo_lamp_table             *table;
    jo_lamp                         *lamp;
    unsigned char                   r;
    unsigned char                   g;
    unsigned char                   b;
    int                             intensity;
    int                             light;
    int                             i;

    for (JO_ZERO(i), lamp = __jo_lamps; i < __jo_lamp_count; ++i, ++lamp)
        switch (lamp->effect)
        {
        case JO_LEVEL_LIGHT_FLICKER:
            intensity = jo_3d_light_flicker(time, i, JO_3D_LAMP_FULL, JO_LAMP_FLICKER_DEPTH);
            jo_lamp_apply_intensity(lamp, intensity, (intensity - (JO_3D_LAMP_FULL - JO_LAMP_FLICKER_DEPTH)) * JO_3D_LAMP_FULL /
                                    JO_LAMP_FLICKER_DEPTH);
            break;
        case JO_LEVEL_LIGHT_PULSE:
            intensity = jo_fixed2int(JO_DIV_BY_2(jo_sin_angle((jo_angle)(time * JO_LAMP_PULSE_SPEED)) + JO_FIXED_1) * JO_3D_LAMP_FULL);
            jo_lamp_apply_intensity(lamp, JO_LAMP_PULSE_MIN + intensity * (JO_3D_LAMP_FULL - JO_LAMP_PULSE_MIN) / JO_3D_LAMP_FULL,
                                    intensity);
            break;
        case JO_LEVEL_LIGHT_HUE:
            jo_color_hue_rgb(time * JO_LAMP_HUE_SPEED, &r, &g, &b);
            if (lamp->r != r || lamp->g != g || lamp->b != b)
            {
                lamp->r = r;
                lamp->g = g;
                lamp->b = b;
                jo_lamp_apply_color(lamp);
            }
            break;
        default:
            break;
        }
    for (JO_ZERO(i), table = __jo_lamp_tables; i < __jo_lamp_table_count; ++i, ++table)
    {
        lamp = &__jo_lamps[table->lamp];
        if (!lamp->changed)
            continue;
        light = lamp->table_light * table->level * lamp->over_lowest;
        jo_lut_add_light(table->colors, table->base, (lamp->r * light) >> JO_LAMP_TABLE_LIGHT_SHIFT,
                         (lamp->g * light) >> JO_LAMP_TABLE_LIGHT_SHIFT, (lamp->b * light) >> JO_LAMP_TABLE_LIGHT_SHIFT);
    }
    for (JO_ZERO(i), lamp = __jo_lamps; i < __jo_lamp_count; ++i, ++lamp)
        lamp->changed = false;
}

void                                jo_3d_lamps_draw(const int time)
{
    const jo_lamp                   *lamp;
    const jo_fixed                  stretch = __jo_3d_get_matrix_stretch();
    int                             i;

    for (JO_ZERO(i), lamp = __jo_lamps; i < __jo_lamp_count; ++i, ++lamp)
    {
        if (lamp->core == JO_NULL || !__jo_3d_is_stretched_sphere_seen(&lamp->position, lamp->core_bound, stretch))
            continue;
        jo_3d_push_matrix();
        {
            jo_3d_translate_matrix_fixed(lamp->position.x, lamp->position.y, lamp->position.z);
            jo_3d_rotate_matrix_y((short)((time * JO_LAMP_CORE_SPIN) % JO_LAMP_DEGREES_PER_TURN));
            jo_3d_mesh_draw(lamp->core);
        }
        jo_3d_pop_matrix();
    }
}

void                                jo_3d_lamp_set_position(const int id, const jo_pos3D_fixed * const position)
{
    jo_lamp                         *lamp;

    if ((lamp = jo_lamp_get(id)) == JO_NULL)
        return;
    lamp->position = *position;
    if (lamp->glow >= 0)
        jo_3d_glow_set_position(lamp->glow, position);
    if (lamp->light >= 0)
        jo_3d_point_light_set_position(lamp->light, position);
}

const jo_pos3D_fixed                *jo_3d_lamp_get_position(const int id)
{
    const jo_lamp                   *lamp;

    return ((lamp = jo_lamp_get(id)) == JO_NULL ? JO_NULL : &lamp->position);
}

void                                jo_3d_lamp_set_color(const int id, const unsigned char r, const unsigned char g, const unsigned char b)
{
    jo_lamp                         *lamp;

    if ((lamp = jo_lamp_get(id)) == JO_NULL)
        return;
    lamp->r = r;
    lamp->g = g;
    lamp->b = b;
    jo_lamp_apply_color(lamp);
}

void                                jo_3d_lamp_set_intensity(const int id, const int intensity)
{
    jo_lamp                         *lamp;
    int                             clamped;

    if ((lamp = jo_lamp_get(id)) == JO_NULL)
        return;
    clamped = JO_MIN(JO_MAX(intensity, 0), JO_3D_LAMP_FULL);
    jo_lamp_apply_intensity(lamp, clamped, clamped);
}

int                                 jo_3d_lamp_get_light(const int id)
{
    const jo_lamp                   *lamp;

    return ((lamp = jo_lamp_get(id)) == JO_NULL ? -1 : lamp->light);
}

int                                 jo_3d_lamp_get_glow(const int id)
{
    const jo_lamp                   *lamp;

    return ((lamp = jo_lamp_get(id)) == JO_NULL ? -1 : lamp->glow);
}

int                                 jo_3d_lamps_count(void)
{
    return (__jo_lamp_count);
}

void                                jo_3d_lamps_clear(void)
{
    int                             i;

    for (JO_ZERO(i); i < __jo_lamp_count; ++i)
        if (__jo_lamps[i].core != JO_NULL)
            jo_3d_free_mesh(__jo_lamps[i].core);
    if (__jo_lamps != JO_NULL)
        jo_free(__jo_lamps);
    if (__jo_lamp_tables != JO_NULL)
        jo_free(__jo_lamp_tables);
    __jo_lamps = JO_NULL;
    __jo_lamp_tables = JO_NULL;
    JO_ZERO(__jo_lamp_count);
    JO_ZERO(__jo_lamp_table_count);
}

/*
** Scenes: see jo/scene.h
*/

/** @brief The halo of a lamp in a floor that reflects, for a halo at its full intensity (out of 256) */
#define JO_SCENE_GLOW_REFLECTION            (100)
#define JO_SCENE_DEGREES_PER_TURN           (360)
/* The boxes that stop the light: a little thinner (a ray to a point of their faces doesn't hit them) */
#define JO_SCENE_OCCLUDER_MARGIN            (2)
/** @brief The automatic draw distance (see jo_3d_scene_set_auto_draw_distance()): shorter by 1 / this of the far distance
 *  after a frame of many polygons or a late frame alone, twice more for each late frame that follows another one within CALM
 *  frames, up to 1 / LATE (one late frame took 1 / LATE: an eighth of the view lost at once, for a frame late by a few
 *  cycles), longer by 1 / UP per light frame after CALM light frames */
#define JO_3D_SCENE_AUTO_DOWN_STEPS         (64)
#define JO_3D_SCENE_AUTO_LATE_STEPS         (8)
#define JO_3D_SCENE_AUTO_UP_STEPS           (256)
#define JO_3D_SCENE_AUTO_CALM_FRAMES        (30)
/** @brief The share of the draws of the slave CPU (see jo_3d_scene_draw()), in 1 / this of a draw: an odd share is a draw cut
 *  between the CPUs, they take its polygons until none is left (see jo_scene_balance(), __jo_3d_cut_mesh_begin()) */
#define JO_SCENE_SHARE_PARTS                (2)
#define JO_SCENE_SHARE_CUT                  (1)
/** @brief The share moves by a draw when the master CPU waited for the slave CPU more than WAIT microseconds, or when the
 *  slave CPU waited for its work more than IDLE microseconds, then stays for FRAMES frames. A draw cut between the CPUs: when a
 *  CPU took none of its polygons, the slave CPU waited more than SPLIT_IDLE microseconds (the mean of 2 frames: counted every
 *  other frame) */
#define JO_SCENE_BALANCE_WAIT               (3000)
#define JO_SCENE_BALANCE_IDLE               (9000)
#define JO_SCENE_BALANCE_SPLIT_IDLE         (3000)
#define JO_SCENE_BALANCE_FRAMES             (4)
/** @brief The pack of the models of a level (MPAK): its read buffer (sectors of 2048 bytes: 32 KB a call of the CD), the
 *  memory blocks of its models */
#define JO_3D_SCENE_PACK_SECTORS            (16)
#define JO_3D_SCENE_PACK_BLOCK              (64 * 1024)

_Static_assert(JO_3D_SCENE_MAX <= 256, "JO_3D_SCENE_MAX: the draws of the scene are indexed on 8 bits");

typedef struct
{
    jo_3d_mesh                      *mesh;
    jo_3d_mesh                      *near_mesh;     // INST.near_model (JO_NULL: none)
    jo_pos3D_fixed                  center;         // Its box in the world
    jo_pos3D_fixed                  half_size;
    jo_pos3D_fixed                  position;
    short                           yaw;            // Degrees
    unsigned short                  model;          // MODL
    short                           half_x;         // INST.half_x, INST.half_z
    short                           half_z;
    short                           depth_bias;     // INST.depth_bias
    bool                            placed;         // Not at the origin or turned: drawn with its own matrix
    bool                            reflected;
    bool                            mirror;
    bool                            mask;
    unsigned char                   fade;           // The fade level of its mesh (jo_3d_scene_set_fade())
}                                   jo_scene_item;

typedef struct
{
    jo_level                        *level;
    const jo_level_modl_record      *models;
    const jo_level_mbox_record      *boxes;
    unsigned int                    box_count;
    jo_scene_item                   *items;
    int                             item_count;
    // The draws: the instances that are not masks, then the ones seen in the floor (indexes of items)
    unsigned char                   *draws;
    unsigned char                   *seen;          // The ones that can be seen, in this frame (see jo_scene_cull())
    int                             plain_count;
    int                             draw_count;
    int                             slave_count;    // The first draws: the slave CPU, in this frame
    const jo_scene_item             *cut_item;      // The draw after them cut between the CPUs (see JO_SCENE_SHARE_PARTS), when it is
                                                    // seen, JO_NULL: none
    bool                            cut;            // The draw after them is cut (seen or not)
    int                             slave_last;     // The last draw the slave CPU saw in this frame (written by it), -1: none
    int                             master_first;   // The first draw the master CPU saw in this frame, -1: none
    int                             balance_idle;   // jo_core_slave_idle_time() of the frame before
    jo_3d_light_box                 *occluders;
    int                             occluder_count;
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    jo_core_balance                 balance;
    jo_3d_saved_matrix              view;           // The camera of the scene, for the draw cut (see jo_3d_scene_draw_end())
#endif
    jo_fixed                        floor_y;
    int                             reflection_bias;
    int                             depth_bias;     // The depth bias of the game when the scene is drawn (this frame)
    jo_fixed                        near_distance;  // jo_3d_scene_set_draw_distance(), 0: off
    jo_fixed                        far_distance;
    jo_fixed                        fade_start;     // jo_3d_scene_set_fade(), 0: off
    jo_fixed                        set_near;       // The distances given by the game: the longest ones with the automatic
    jo_fixed                        set_far;        // distance (see jo_3d_scene_set_auto_draw_distance())
    jo_fixed                        set_fade;
    jo_fixed                        auto_least;     // 0: off
    unsigned int                    auto_high;
    unsigned int                    auto_low;
    unsigned int                    auto_late;      // jo_core_get_late_frame_count() seen last
    int                             auto_late_steps; // The last late frame made the far distance shorter by 1 / this
    int                             auto_since_late; // Frames since the last late frame (counted up to CALM + 1)
    int                             auto_calm;      // Light frames in a row
    jo_vector_fixed                 eye;            // The camera in the world, this frame (with the distances)
    bool                            has_mirror;
    bool                            has_mask;
    bool                            reflection;
    bool                            lit;            // Lamps that are not baked: point lights on the meshes
    jo_3d_model_pool                pack;           // The models read from the pack of the level (MPAK)
}                                   jo_scene;

static jo_scene                     __jo_scene;
static jo_3d_scene_load_callback    jo_scene_load_callback;

/** @brief The collision box of a model placed by an instance, in the world (center, half sizes: world units) */
static void                         jo_scene_place_box(const jo_scene_item * const item, const int x, const int z, const int half_x,
                                                       const int half_z, jo_pos3D_fixed * const center, jo_pos3D_fixed * const half_size)
{
    const jo_fixed                  sine = jo_sin(item->yaw);
    const jo_fixed                  cosine = jo_cos(item->yaw);
    const bool                      turned = JO_ABS(sine) > JO_ABS(cosine);

    center->x = item->position.x + x * cosine + z * sine;
    center->z = item->position.z + z * cosine - x * sine;
    half_size->x = jo_int2fixed(turned ? half_z : half_x);
    half_size->z = jo_int2fixed(turned ? half_x : half_z);
}

static void                         jo_scene_add_item(const jo_level_inst_record * const instance, jo_3d_mesh * const mesh,
                                                      jo_3d_mesh * const near_mesh)
{
    jo_scene_item                   *item;
    jo_pos3D_fixed                  center;
    jo_pos3D_fixed                  half_size;

    item = &__jo_scene.items[__jo_scene.item_count++];
    jo_memset(item, 0, sizeof(*item));
    item->mesh = mesh;
    item->near_mesh = near_mesh;
    item->model = instance->model;
    item->position.x = jo_int2fixed(instance->x);
    item->position.y = jo_int2fixed(instance->y);
    item->position.z = jo_int2fixed(instance->z);
    item->yaw = (short)(instance->yaw % JO_SCENE_DEGREES_PER_TURN);
    item->half_x = instance->half_x;
    item->half_z = instance->half_z;
    item->depth_bias = instance->depth_bias;
    item->placed = instance->x != 0 || instance->y != 0 || instance->z != 0 || item->yaw != 0;
    item->reflected = instance->reflected != 0;
    item->mirror = instance->mirror != 0;
    item->mask = instance->mask != 0;
    jo_3d_mesh_get_bounding_box(mesh, &center, &half_size);
    // (its box in the world: turned, a box that holds it at any angle)
    if (item->yaw != 0)
        half_size.x = half_size.z = JO_MAX(JO_ABS(center.x), JO_ABS(center.z)) + JO_MAX(half_size.x, half_size.z);
    item->center.x = item->position.x + (item->yaw != 0 ? 0 : center.x);
    item->center.y = item->position.y + center.y;
    item->center.z = item->position.z + (item->yaw != 0 ? 0 : center.z);
    item->half_size = half_size;
    if (item->mirror)
    {
        __jo_scene.has_mirror = true;
        __jo_scene.floor_y = item->position.y;
    }
    if (item->mask)
        __jo_scene.has_mask = true;
    // (the reflection behind the whole scene: farther than its size)
    __jo_scene.reflection_bias = JO_MAX(__jo_scene.reflection_bias,
                                        JO_MULT_BY_2(jo_fixed2int(JO_ABS(item->center.x) + JO_ABS(item->center.z) + half_size.x + half_size.z)));
}

/** @brief A ray of light is stopped by a box of the scene (see jo_3d_point_lights_set_occlusion()) */
static bool                         jo_scene_ray_hits(const jo_pos3D_fixed * const origin, const jo_pos3D_fixed * const dir,
                                                      const jo_fixed max_t)
{
    const jo_3d_light_box           *occluder;
    int                             i;

    for (JO_ZERO(i), occluder = __jo_scene.occluders; i < __jo_scene.occluder_count; ++i, ++occluder)
        if (jo_3d_ray_box_hit(origin, dir, max_t, &occluder->center, &occluder->half_size))
            return (true);
    return (false);
}

/** @brief The occluder boxes of the models of an instance (out: JO_NULL to count them)
 *  @return Their number
 */
static int                          jo_scene_place_occluders(const jo_scene_item * const item, jo_3d_light_box *out)
{
    const jo_level_modl_record      *model = &__jo_scene.models[item->model];
    const jo_level_mbox_record      *box;
    unsigned int                    k;
    int                             count;

    JO_ZERO(count);
    for (JO_ZERO(k), box = &__jo_scene.boxes[model->first_box]; k < model->box_count && model->first_box + k < __jo_scene.box_count;
         ++k, ++box)
    {
        if (!box->occluder)
            continue;
        ++count;
        if (out == JO_NULL)
            continue;
        jo_scene_place_box(item, box->x, box->z, box->half_x - JO_SCENE_OCCLUDER_MARGIN, box->half_z - JO_SCENE_OCCLUDER_MARGIN,
                           &out->center, &out->half_size);
        out->center.y = item->center.y;
        out->half_size.y = item->half_size.y;
        ++out;
    }
    return (count);
}

/** @brief The lamps that are not baked: the meshes they light, the boxes that cast their shadows (before the lamps are
 *  added: a light finds its meshes when it is added) */
static void                         jo_scene_add_lights(void)
{
    const jo_scene_item             *item;
    int                             i;
    int                             count;

    for (JO_ZERO(i), JO_ZERO(count), item = __jo_scene.items; i < __jo_scene.item_count; ++i, ++item)
    {
        if (!item->mask && !item->placed)
            jo_3d_point_lights_add_mesh(item->mesh);
        count += jo_scene_place_occluders(item, JO_NULL);
    }
    if (count == 0 || (__jo_scene.occluders = (jo_3d_light_box *)jo_malloc(count * sizeof(*__jo_scene.occluders))) == JO_NULL)
        return;
    for (JO_ZERO(i), item = __jo_scene.items; i < __jo_scene.item_count; ++i, ++item)
        __jo_scene.occluder_count += jo_scene_place_occluders(item, &__jo_scene.occluders[__jo_scene.occluder_count]);
    jo_3d_point_lights_set_occlusion(jo_scene_ray_hits);
    jo_3d_point_lights_set_shadow_boxes(__jo_scene.occluders, __jo_scene.occluder_count);
}

void                                jo_3d_scene_set_moving_shadows(const bool enabled)
{
    int                             i;

    for (JO_ZERO(i); i < __jo_lamp_count; ++i)
        if (__jo_lamps[i].light >= 0)
            jo_3d_point_light_set_dynamic_shadows(__jo_lamps[i].light, enabled);
}

void                                jo_3d_scene_set_light_detail(const bool enabled)
{
    const jo_scene_item             *item;
    int                             i;

    for (JO_ZERO(i), item = __jo_scene.items; __jo_scene.lit && i < __jo_scene.item_count; ++i, ++item)
        if (!item->mask && !item->placed)
            jo_3d_point_lights_set_mesh_detail(item->mesh, enabled);
}

void                                jo_3d_scene_set_load_callback(jo_3d_scene_load_callback const callback)
{
    jo_scene_load_callback = callback;
}

/** @brief Open the pack of the models of a level (MPAK, a bigger read buffer: many small models), false: none or not found */
static bool                         jo_scene_open_pack(jo_level * const level, jo_file * const file)
{
    const jo_level_mpak_header      *pack;
    int                             sectors;
    bool                            opened;

    pack = JO_LEVEL_HEADER(level, MPAK, mpak);
    if (pack == JO_NULL || pack->file == JO_LEVEL_NO_STRING)
        return (false);
    sectors = jo_fs_get_read_sector_count();
    jo_fs_set_read_sector_count(JO_3D_SCENE_PACK_SECTORS);
    opened = jo_fs_open(file, jo_level_string(level, pack->file));
    jo_fs_set_read_sector_count(sectors);
    if (opened)
        jo_3d_model_pool_init(&__jo_scene.pack, JO_3D_SCENE_PACK_BLOCK, pack->size);
#ifdef JO_DEBUG
    else
        jo_core_error("%s not found", jo_level_string(level, pack->file));
#endif
    return (opened);
}

/** @brief A model of the scene: the next one of the pack, or its JOM file */
static jo_3d_model                  *jo_scene_load_model(jo_level * const level, const jo_level_modl_record * const record,
                                                         jo_file * const pack)
{
    if (pack != JO_NULL && record->pack_size > 0)
        return (jo_3d_model_pool_read(&__jo_scene.pack, pack, record->pack_size));
    return (jo_3d_load_model(jo_level_string(level, record->file)));
}

bool                                jo_3d_scene_load(jo_level * const level)
{
    jo_file                         file;
    jo_file                         *pack;
    const jo_level_inst_record      *instances;
    const jo_level_lght_record      *lights;
    jo_3d_model                     **loaded;
    unsigned int                    model_count;
    unsigned int                    instance_count;
    unsigned int                    light_count;
    unsigned int                    i;
    int                             tables;
    bool                            done;

    jo_3d_scene_clear();
    if (level == JO_NULL)
        return (false);
    __jo_scene.level = level;
    __jo_scene.models = JO_LEVEL_RECORDS(level, MODL, modl, &model_count);
    __jo_scene.boxes = JO_LEVEL_RECORDS(level, MBOX, mbox, &__jo_scene.box_count);
    instances = JO_LEVEL_RECORDS(level, INST, inst, &instance_count);
#ifdef JO_DEBUG
    if (instance_count > JO_3D_SCENE_MAX)
        jo_core_error("Too many instances in the level: %d (max=%d)", (int)instance_count, JO_3D_SCENE_MAX);
#endif
    instance_count = JO_MIN(instance_count, JO_3D_SCENE_MAX);
    lights = JO_LEVEL_RECORDS(level, LGHT, lght, &light_count);
    for (JO_ZERO(i), JO_ZERO(tables); i < light_count; ++i)
        if (lights[i].baked)
            ++tables;
    __jo_scene.lit = tables < (int)light_count;
    __jo_scene.items = (jo_scene_item *)jo_malloc(instance_count * sizeof(*__jo_scene.items));
    __jo_scene.draws = (unsigned char *)jo_malloc(JO_MULT_BY_4(instance_count));
    __jo_scene.seen = __jo_scene.draws + JO_MULT_BY_2(instance_count);
    loaded = (jo_3d_model **)jo_malloc(model_count * sizeof(*loaded));
    done = __jo_scene.items != JO_NULL && __jo_scene.draws != JO_NULL && loaded != JO_NULL;
    // (with baked lamps, a polygon lit the same at its 4 corners keeps its gouraud: the engine would draw it with a copy
    // of its color lookup table made now, that the lamps would not write)
    if (tables > 0)
        jo_3d_set_uniform_gouraud_skipped(false);
    pack = done && jo_scene_open_pack(level, &file) ? &file : JO_NULL;
    for (JO_ZERO(i); done && i < model_count; ++i)
        if ((loaded[i] = jo_scene_load_model(level, &__jo_scene.models[i], pack)) == JO_NULL)
        {
#ifdef JO_DEBUG
            jo_core_error("%s not loaded", jo_level_string(level, __jo_scene.models[i].file));
#endif
            done = false;
        }
        else if (jo_scene_load_callback != JO_NULL)
            jo_scene_load_callback((int)i + 1, (int)model_count);
    if (pack != JO_NULL)
        jo_fs_close(pack);
    if (tables > 0)
        jo_3d_set_uniform_gouraud_skipped(true);
    for (JO_ZERO(i); done && i < instance_count; ++i)
        if (instances[i].model < model_count)
            jo_scene_add_item(&instances[i], loaded[instances[i].model]->mesh,
                              instances[i].near_model < model_count ? loaded[instances[i].near_model]->mesh : JO_NULL);
    if (done && __jo_scene.lit)
        jo_scene_add_lights();
    if (done)
        jo_3d_lamps_add_level(level);
    for (JO_ZERO(i); done && i < model_count; ++i)
        jo_3d_lamps_add_model_tables(loaded[i]);
    if (loaded != JO_NULL)
        jo_free(loaded);
    if (!done)
    {
        jo_3d_scene_clear();
        return (false);
    }
    for (JO_ZERO(i); (int)i < __jo_scene.item_count; ++i)
        if (!__jo_scene.items[i].mask)
            __jo_scene.draws[__jo_scene.draw_count++] = (unsigned char)i;
    __jo_scene.plain_count = __jo_scene.draw_count;
    for (JO_ZERO(i); (int)i < __jo_scene.item_count; ++i)
        if (__jo_scene.items[i].reflected && !__jo_scene.items[i].mask)
            __jo_scene.draws[__jo_scene.draw_count++] = (unsigned char)i;
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    __jo_scene.balance.share = __jo_scene.draw_count * JO_SCENE_SHARE_PARTS;
#endif
    if (__jo_scene.has_mirror)
    {
        jo_3d_lamps_reflect_in_floor(__jo_scene.floor_y, JO_SCENE_GLOW_REFLECTION);
        jo_3d_scene_set_reflection(true);
    }
    return (true);
}

void                                jo_3d_scene_set_reflection(const bool enabled)
{
    int                             i;

    __jo_scene.reflection = enabled && __jo_scene.has_mirror;
    for (JO_ZERO(i); i < __jo_scene.item_count; ++i)
        if (__jo_scene.items[i].mirror)
            jo_3d_set_mesh_screen_doors(__jo_scene.items[i].mesh, __jo_scene.reflection);
}

/** @brief The distance from the camera of this frame to the box of an instance (world, Q16.16) */
static jo_fixed                     jo_scene_distance(const jo_scene_item * const item)
{
    jo_fixed                        d;
    jo_fixed                        dy;
    jo_fixed                        dz;

    // (the distance from the camera to the box, the largest of the 3 axes: no square, no overflow)
    d = JO_ABS(__jo_scene.eye.x - item->center.x) - item->half_size.x;
    dy = JO_ABS(__jo_scene.eye.y - item->center.y) - item->half_size.y;
    dz = JO_ABS(__jo_scene.eye.z - item->center.z) - item->half_size.z;
    return (JO_MAX(d, JO_MAX(dy, dz)));
}

/** @brief The mesh of an instance at its distance from the camera (jo_3d_scene_set_draw_distance())
 *  @return Its mesh, its near mesh, or JO_NULL: too far
 */
static jo_3d_mesh                   *jo_scene_mesh_at_distance(const jo_scene_item * const item)
{
    const jo_fixed                  d = jo_scene_distance(item);

    if (__jo_scene.far_distance > 0 && d > __jo_scene.far_distance)
        return (JO_NULL);
    if (item->near_mesh != JO_NULL && d < __jo_scene.near_distance)
        return (item->near_mesh);
    return (item->mesh);
}

/** @brief A draw distance is set (see jo_3d_scene_set_draw_distance()) */
static __jo_force_inline bool       jo_scene_has_distances(void)
{
    return ((__jo_scene.far_distance | __jo_scene.near_distance) != 0);
}

/** @brief The instances of the draws [first, last[ that can be seen, in __jo_scene.seen from first
 *  @param is_seen jo_3d_is_bounding_box_seen() or jo_3d_slave_is_bounding_box_seen()
 *  @param first_seen Output: the first draw seen, -1: none
 *  @param last_seen Output: the last draw seen, -1: none
 *  @return The end of the instances seen
 *  @remarks All of them are tested before the first one is drawn: the test and the draw are bigger than the cache together,
 *           each one was read again from the RAM for each instance
 */
static __jo_force_inline int        jo_scene_cull(const int first, const int last,
                                                  bool (* const is_seen)(const jo_pos3D_fixed * const, const jo_pos3D_fixed * const),
                                                  int * const first_seen, int * const last_seen)
{
    const bool                      distances = jo_scene_has_distances();
    const unsigned char             *draw = __jo_scene.draws + first;
    const unsigned char * const     end = __jo_scene.draws + last;
    unsigned char                   *seen = __jo_scene.seen + first;
    const jo_scene_item             *item;

    *first_seen = -1;
    *last_seen = -1;
    for (; draw < end; ++draw)
    {
        item = &__jo_scene.items[*draw];
        if ((!distances || jo_scene_mesh_at_distance(item) != JO_NULL) && is_seen(&item->center, &item->half_size))
        {
            *seen++ = *draw;
            *last_seen = (int)(draw - __jo_scene.draws);
            if (*first_seen < 0)
                *first_seen = *last_seen;
        }
    }
    return ((int)(seen - __jo_scene.seen));
}

/** @brief The mesh of an instance that can be seen */
static __jo_force_inline jo_3d_mesh *jo_scene_mesh(const jo_scene_item * const item)
{
    return (item->near_mesh != JO_NULL && jo_scene_has_distances() ? jo_scene_mesh_at_distance(item) : item->mesh);
}

/** @brief Draw an instance (master CPU)
 *  @param bias The depth bias of the draws around it (INST.depth_bias added to it)
 *  @param cut It is the draw cut between the CPUs: the polygons that the master CPU takes
 */
static void                         jo_scene_draw_item(const jo_scene_item * const item, const int bias, const bool cut)
{
    jo_3d_mesh * const              mesh = jo_scene_mesh(item);

    if (item->depth_bias != 0)
        jo_3d_set_depth_bias(bias + item->depth_bias);
    if (item->placed)
    {
        jo_3d_push_matrix();
        jo_3d_translate_matrix_fixed(item->position.x, item->position.y, item->position.z);
        jo_3d_rotate_matrix_y(item->yaw);
    }
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    if (cut)
        __jo_3d_cut_mesh_draw(mesh);
    else
#else
    JO_UNUSED_ARG(cut);
#endif
        jo_3d_mesh_draw(mesh);
    if (item->placed)
        jo_3d_pop_matrix();
    if (item->depth_bias != 0)
        jo_3d_set_depth_bias(bias);
}

/** @brief Draw the instances of the draws [first, last[ (master CPU), not the draw cut between the CPUs: after all the others
 *  (see jo_scene_draw_cut())
 *  @param bias The depth bias of the draws around them (INST.depth_bias added to it)
 */
static void                         jo_scene_draw_items(int first, const int last, const int bias)
{
    int                             first_seen;
    int                             last_seen;
    int                             seen;
    int                             i;

    if (__jo_scene.cut && first == __jo_scene.slave_count && first < last)
        ++first;
    seen = jo_scene_cull(first, last, jo_3d_is_bounding_box_seen, &first_seen, &last_seen);
    if (__jo_scene.master_first < 0)
        __jo_scene.master_first = first_seen;
    for (i = first; i < seen; ++i)
        jo_scene_draw_item(&__jo_scene.items[__jo_scene.seen[i]], bias, false);
}

/** @brief The draws [first, last[ of the master CPU: the instances, then their reflection */
static void                         jo_scene_draw_range(const int first, const int last)
{
    jo_scene_draw_items(first, JO_MIN(last, __jo_scene.plain_count), __jo_scene.depth_bias);
    if (!__jo_scene.reflection || last <= __jo_scene.plain_count)
        return;
    jo_3d_floor_reflection_begin(__jo_scene.floor_y, __jo_scene.reflection_bias);
    jo_scene_draw_items(JO_MAX(first, __jo_scene.plain_count), last, __jo_scene.reflection_bias);
    jo_3d_floor_reflection_end();
}

#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT

/** @brief Find the draw cut between the CPUs in this frame, before the slave CPU starts */
static void                         jo_scene_begin_cut(void)
{
    const jo_scene_item             *item;
    bool                            reflected;
    bool                            seen;

    __jo_scene.cut_item = JO_NULL;
    if (!__jo_scene.cut)
        return;
    item = &__jo_scene.items[__jo_scene.draws[__jo_scene.slave_count]];
    reflected = __jo_scene.slave_count >= __jo_scene.plain_count;
    if (jo_scene_has_distances() && jo_scene_mesh_at_distance(item) == JO_NULL)
        return;
    if (reflected)
        jo_3d_floor_reflection_begin(__jo_scene.floor_y, __jo_scene.reflection_bias);
    seen = jo_3d_is_bounding_box_seen(&item->center, &item->half_size);
    if (reflected)
        jo_3d_floor_reflection_end();
    if (!seen)
        return;
    __jo_scene.cut_item = item;
    __jo_3d_save_matrix(&__jo_scene.view);
    __jo_3d_cut_mesh_begin(jo_scene_mesh(item));
}

/** @brief The polygons of the draw cut between the CPUs that the master CPU takes: after all its other work of the frame (the
 *  objects of the game drawn after the scene), then both CPUs end together */
static void                         jo_scene_draw_cut(void)
{
    const bool                      reflected = __jo_scene.slave_count >= __jo_scene.plain_count;
    int                             bias;

    if (__jo_scene.cut_item == JO_NULL)
        return;
    bias = jo_3d_get_depth_bias();
    __jo_3d_push_saved_matrix(&__jo_scene.view);
    if (reflected)
        jo_3d_floor_reflection_begin(__jo_scene.floor_y, __jo_scene.reflection_bias);
    else
        jo_3d_set_depth_bias(__jo_scene.depth_bias);
    jo_scene_draw_item(__jo_scene.cut_item, reflected ? __jo_scene.reflection_bias : __jo_scene.depth_bias, true);
    if (reflected)
        jo_3d_floor_reflection_end();
    jo_3d_pop_matrix();
    jo_3d_set_depth_bias(bias);
}

/** @brief Draw an instance (slave CPU, see jo_scene_draw_item()) */
static void                         jo_scene_slave_draw_item(const jo_scene_item * const item, const int bias, const bool cut)
{
    jo_3d_mesh * const              mesh = jo_scene_mesh(item);

    if (item->placed && !jo_3d_slave_push_matrix())
        return;
    if (item->depth_bias != 0)
        jo_3d_slave_set_depth_bias(bias + item->depth_bias);
    if (item->placed)
    {
        jo_3d_slave_translate_matrix_fixed(item->position.x, item->position.y, item->position.z);
        jo_3d_slave_rotate_matrix(0, item->yaw, 0);
    }
    if (cut)
        __jo_3d_slave_cut_mesh_draw(mesh);
    else
        jo_3d_slave_mesh_draw(mesh);
    if (item->placed)
        jo_3d_slave_pop_matrix();
    if (item->depth_bias != 0)
        jo_3d_slave_set_depth_bias(bias);
}

/** @brief Draw the instances of the draws [first, last[ (slave CPU, see jo_scene_draw_items()), then the polygons it takes from
 *  the draw cut between the CPUs
 *  @param cut The draw last is cut between the CPUs
 */
static void                         jo_scene_slave_draw_items(const int first, const int last, const int bias, const bool cut)
{
    int                             first_seen;
    int                             last_seen;
    int                             seen;
    int                             i;

    seen = jo_scene_cull(first, last, jo_3d_slave_is_bounding_box_seen, &first_seen, &last_seen);
    if (last_seen >= 0)
        __jo_scene.slave_last = last_seen;
    for (i = first; i < seen; ++i)
        jo_scene_slave_draw_item(&__jo_scene.items[__jo_scene.seen[i]], bias, false);
    if (cut && __jo_scene.cut_item != JO_NULL)
        jo_scene_slave_draw_item(__jo_scene.cut_item, bias, true);
}

/** @brief The first draws of the scene (runs on the slave CPU, with the camera of jo_3d_slave_begin()) */
static void                         jo_scene_slave_draw(void)
{
    const int                       last = __jo_scene.slave_count;

    jo_scene_slave_draw_items(0, JO_MIN(last, __jo_scene.plain_count), __jo_scene.depth_bias, __jo_scene.cut && last < __jo_scene.plain_count);
    if (!__jo_scene.reflection || last < __jo_scene.plain_count || (last == __jo_scene.plain_count && !__jo_scene.cut))
        return;
    jo_3d_slave_floor_reflection_begin(__jo_scene.floor_y, __jo_scene.reflection_bias);
    jo_scene_slave_draw_items(__jo_scene.plain_count, last, __jo_scene.reflection_bias, __jo_scene.cut);
    jo_3d_slave_floor_reflection_end();
}

/** @brief Move the draw cut between the CPUs when one of them took none of its polygons: the draw after it or before it is cut
 *  when that CPU still waited for the other one, else no draw is cut (both CPUs transform the points of a draw cut)
 *  @param last The last draw that can be cut
 *  @param idle Time the slave CPU waited (microseconds)
 */
static void                         jo_scene_move_cut(const int last, const int idle)
{
    const int                       cut = __jo_scene.slave_count;
    jo_core_balance * const         balance = &__jo_scene.balance;
    int                             next;

    next = -1;
    if (__jo_scene.cut_item != JO_NULL && __jo_3d_cut_mesh_taken(true) != 0)
    {
        if (__jo_3d_cut_mesh_taken(false) != 0)
            return;
        if (idle > JO_SCENE_BALANCE_SPLIT_IDLE && cut < last)
            next = JO_MIN(JO_MAX(cut + 1, __jo_scene.master_first), last);
        balance->share = (cut + 1) * JO_SCENE_SHARE_PARTS;
    }
    else
    {
        if (jo_core_master_wait_time() > JO_SCENE_BALANCE_WAIT && __jo_scene.slave_last >= 0)
            next = JO_MIN(cut - 1, __jo_scene.slave_last);
        balance->share = cut * JO_SCENE_SHARE_PARTS;
    }
    if (next >= 0)
        balance->share = next * JO_SCENE_SHARE_PARTS + JO_SCENE_SHARE_CUT;
    JO_ZERO(balance->calm);
}

/** @brief Move the share of the slave CPU from the balance of the CPUs in the frame that ends (see JO_SCENE_BALANCE_WAIT): by a
 *  draw, over the draws that the CPU that gives does not see (the pieces seen of a long track are a few draws that follow
 *  each other: by one draw at a time, the share took seconds to reach them). A draw given to the slave CPU that makes the
 *  master CPU wait at once is bigger than what is left to balance (a piece next to the camera took most of the frame: the
 *  share went up and down, one CPU drew it while the other one waited): cut between the CPUs. (By fixed parts of its polygons
 *  moved from a frame to the next one, a few polygons next to the camera took 10 ms of a CPU or of the other one: the parts
 *  never settled) */
static void                         jo_scene_balance(void)
{
    const int                       draws = __jo_scene.reflection ? __jo_scene.draw_count : __jo_scene.plain_count;
    const int                       max = draws * JO_SCENE_SHARE_PARTS;
    const int                       idle = __jo_scene.cut ? JO_DIV_BY_2(jo_core_slave_idle_time() + __jo_scene.balance_idle) :
                                           jo_core_slave_idle_time();
    jo_core_balance * const         balance = &__jo_scene.balance;

    __jo_scene.balance_idle = jo_core_slave_idle_time();
    balance->share = JO_MIN(JO_MAX(balance->share, 0), max);
    if (++balance->calm < JO_SCENE_BALANCE_FRAMES)
        return;
    if (__jo_scene.cut)
    {
        balance->given = false;
        jo_scene_move_cut(draws - 1, idle);
    }
    else if (jo_core_master_wait_time() > JO_SCENE_BALANCE_WAIT && balance->share > 0)
    {
        if (balance->given)
            balance->share -= JO_SCENE_SHARE_PARTS - JO_SCENE_SHARE_CUT;
        else
        {
            if (__jo_scene.slave_last + 1 < balance->share / JO_SCENE_SHARE_PARTS)
                balance->share = (__jo_scene.slave_last + 1) * JO_SCENE_SHARE_PARTS;
            balance->share = JO_MAX(balance->share - JO_SCENE_SHARE_PARTS, 0);
        }
        balance->given = false;
        JO_ZERO(balance->calm);
    }
    else if (idle > JO_SCENE_BALANCE_IDLE && balance->share < max)
    {
        if (__jo_scene.master_first > balance->share / JO_SCENE_SHARE_PARTS)
            balance->share = __jo_scene.master_first * JO_SCENE_SHARE_PARTS;
        balance->share += JO_SCENE_SHARE_PARTS;
        balance->given = true;
        JO_ZERO(balance->calm);
    }
    else
        balance->given = false;
}

#endif

/** @brief The automatic draw distance for this frame (see jo_3d_scene_set_auto_draw_distance()): the far distance shorter
 *  after a frame of many polygons (more after a late frame), longer slowly after light frames; the near distance and the
 *  start of the fade scaled with it */
static void                         jo_scene_auto_distance(void)
{
    const unsigned int              polygons = jo_3d_get_last_frame_polygon_count();
    const jo_fixed                  range = __jo_scene.set_far;
    jo_fixed                        far;
    jo_fixed                        scale;

    far = __jo_scene.far_distance;
    if (jo_core_get_late_frame_count() != __jo_scene.auto_late)
    {
        __jo_scene.auto_late = jo_core_get_late_frame_count();
        __jo_scene.auto_late_steps = __jo_scene.auto_since_late > JO_3D_SCENE_AUTO_CALM_FRAMES ? JO_3D_SCENE_AUTO_DOWN_STEPS :
                                     JO_MAX(JO_DIV_BY_2(__jo_scene.auto_late_steps), JO_3D_SCENE_AUTO_LATE_STEPS);
        JO_ZERO(__jo_scene.auto_since_late);
        far -= range / __jo_scene.auto_late_steps;
        JO_ZERO(__jo_scene.auto_calm);
    }
    else
    {
        if (__jo_scene.auto_since_late <= JO_3D_SCENE_AUTO_CALM_FRAMES)
            ++__jo_scene.auto_since_late;
        if (polygons > __jo_scene.auto_high)
        {
            far -= range / JO_3D_SCENE_AUTO_DOWN_STEPS;
            JO_ZERO(__jo_scene.auto_calm);
        }
        else if (polygons < __jo_scene.auto_low && ++__jo_scene.auto_calm > JO_3D_SCENE_AUTO_CALM_FRAMES)
            far += range / JO_3D_SCENE_AUTO_UP_STEPS;
    }
    far = JO_MIN(JO_MAX(far, __jo_scene.auto_least), range);
    scale = jo_fixed_div(far, range);
    __jo_scene.far_distance = far;
    __jo_scene.near_distance = jo_fixed_mult(__jo_scene.set_near, scale);
    __jo_scene.fade_start = jo_fixed_mult(__jo_scene.set_fade, scale);
}

/** @brief The fade level of the instances between the start of the fade and the far distance (before the CPUs draw: the
 *  cache of the slave CPU is purged before its job) */
static void                         jo_scene_fade(void)
{
    const jo_fixed                  length = __jo_scene.far_distance - __jo_scene.fade_start;
    const int                       levels = jo_3d_get_fade_levels();
    jo_scene_item                   *item;
    jo_fixed                        d;
    int                             level;
    int                             i;

    for (JO_ZERO(i), item = __jo_scene.items; i < __jo_scene.item_count; ++i, ++item)
    {
        d = jo_scene_distance(item);
        if (item->near_mesh != JO_NULL && d < __jo_scene.near_distance)
            continue;
        JO_ZERO(level);
        // (in whole units: a piece far beyond the start of the fade, (d - start) x levels in 16.16 went past 32 bits, a
        // negative level wrote the bits above the fade level in the color codes of its polygons: wrong colors)
        if (d >= __jo_scene.far_distance)
            level = levels;
        else if (d > __jo_scene.fade_start)
            level = JO_MIN(1 + jo_fixed2int(d - __jo_scene.fade_start) * levels / JO_MAX(jo_fixed2int(length), 1), levels);
        if (level == item->fade)
            continue;
        item->fade = (unsigned char)level;
        jo_3d_set_mesh_fade_level(item->mesh, level);
    }
}

#ifdef JO_PC
/** @brief The distances of the game, farther, and the near models up to the start of the fade (the settings of the player:
 *  each frame, as they can change) */
static void                         jo_scene_pc_distances(void)
{
    const int                       farther = __jo_pc_draw_distance();
    const jo_fixed                  most = jo_int2fixed(32767);

    __jo_scene.far_distance = __jo_scene.set_far > most / farther ? most : __jo_scene.set_far * farther;
    __jo_scene.fade_start = __jo_scene.set_fade > most / farther ? most : __jo_scene.set_fade * farther;
    __jo_scene.near_distance = __jo_scene.set_near;
    if (__jo_scene.set_near > 0 && __jo_pc_full_models())
        __jo_scene.near_distance = __jo_scene.fade_start > 0 ? __jo_scene.fade_start : __jo_scene.far_distance > 0 ? __jo_scene.far_distance : most;
}
#endif

/** @brief Once per frame, before the instances are drawn: the camera, the draw distance, the fade */
static void                         jo_scene_prepare(void)
{
#ifdef JO_PC
    // (this computer is fast enough: no automatic distance then)
    if (__jo_scene.auto_least == 0 || __jo_pc_draw_distance() > 1 || __jo_pc_full_models())
        jo_scene_pc_distances();
    else
#endif
    if (__jo_scene.auto_least > 0 && __jo_scene.set_far > 0)
        jo_scene_auto_distance();
    if (jo_scene_has_distances())
        jo_3d_get_light_and_eye_in_object(JO_NULL, &__jo_scene.eye);
    if (__jo_scene.fade_start > 0 && __jo_scene.far_distance > __jo_scene.fade_start)
        jo_scene_fade();
    __jo_scene.depth_bias = jo_3d_get_depth_bias();
}

void                                jo_3d_scene_draw_shared(void)
{
    const jo_scene_item             *item;
    int                             first_seen;
    int                             last_seen;
    int                             seen;
    int                             i;

    jo_scene_prepare();
    seen = jo_scene_cull(0, __jo_scene.plain_count, jo_3d_is_bounding_box_seen, &first_seen, &last_seen);
    for (JO_ZERO(i); i < seen; ++i)
    {
        item = &__jo_scene.items[__jo_scene.seen[i]];
        jo_3d_set_depth_bias(__jo_scene.depth_bias + item->depth_bias);
        if (item->placed)
        {
            jo_3d_push_matrix();
            jo_3d_translate_matrix_fixed(item->position.x, item->position.y, item->position.z);
            jo_3d_rotate_matrix_y(item->yaw);
        }
        jo_3d_shared_mesh_draw(jo_scene_mesh(item));
        if (item->placed)
            jo_3d_pop_matrix();
    }
    jo_3d_set_depth_bias(__jo_scene.depth_bias);
}

void                                jo_3d_scene_draw(const int time)
{
    const int                       count = __jo_scene.reflection ? __jo_scene.draw_count : __jo_scene.plain_count;

    jo_scene_prepare();
    // (the point lights are computed while the slave CPU draws)
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    __jo_scene.slave_count = JO_MIN(__jo_scene.balance.share, count * JO_SCENE_SHARE_PARTS) / JO_SCENE_SHARE_PARTS;
    __jo_scene.cut = JO_MIN(__jo_scene.balance.share, count * JO_SCENE_SHARE_PARTS) % JO_SCENE_SHARE_PARTS != 0;
    __jo_scene.slave_last = -1;
    __jo_scene.master_first = -1;
    if (__jo_scene.lit)
        jo_3d_point_lights_start_update();
    jo_scene_begin_cut();
    jo_3d_slave_begin();
    jo_core_exec_on_slave(jo_scene_slave_draw);
#else
    JO_ZERO(__jo_scene.slave_count);
    __jo_scene.cut = false;
#endif
    if (__jo_scene.lit)
        jo_3d_point_lights_update();
    jo_scene_draw_range(__jo_scene.slave_count, count);
    if (jo_3d_lamps_count() == 0)
        return;
    jo_3d_lamps_draw(time);
    if (!__jo_scene.reflection)
        return;
    jo_3d_floor_reflection_begin(__jo_scene.floor_y, __jo_scene.reflection_bias);
    jo_3d_lamps_draw(time);
    jo_3d_floor_reflection_end();
}

void                                jo_3d_scene_draw_glows(const jo_pos3D_fixed * const eye)
{
    const jo_scene_item             *item;
    int                             i;

    jo_3d_glows_draw(eye);
    if (!__jo_scene.has_mask)
        return;
    jo_3d_transparency_begin();
    for (JO_ZERO(i), item = __jo_scene.items; i < __jo_scene.item_count; ++i, ++item)
    {
        if (!item->mask)
            continue;
        if (!item->placed)
        {
            jo_3d_transparency_mask(item->mesh);
            continue;
        }
        jo_3d_push_matrix();
        jo_3d_translate_matrix_fixed(item->position.x, item->position.y, item->position.z);
        jo_3d_rotate_matrix_y(item->yaw);
        jo_3d_transparency_mask(item->mesh);
        jo_3d_pop_matrix();
    }
    jo_3d_transparency_end();
}

void                                jo_3d_scene_draw_end(void)
{
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    jo_scene_draw_cut();
    jo_core_wait_for_slave();
    jo_3d_slave_end();
    jo_scene_balance();
#endif
}

bool                                jo_3d_scene_push_out(jo_pos3D_fixed * const position, const int radius)
{
    const jo_scene_item             *item;
    const jo_level_modl_record      *model;
    const jo_level_mbox_record      *box;
    jo_pos3D_fixed                  center;
    jo_pos3D_fixed                  half_size;
    unsigned int                    k;
    int                             i;
    bool                            pushed;

    // (vertical boxes: at the height of the point)
    center.y = position->y;
    half_size.y = JO_FIXED_1;
    JO_ZERO(pushed);
    for (JO_ZERO(i), item = __jo_scene.items; i < __jo_scene.item_count; ++i, ++item)
    {
        model = &__jo_scene.models[item->model];
        if (model->box_count == 0 && item->half_x > 0)
        {
            jo_scene_place_box(item, 0, 0, item->half_x + radius, item->half_z + radius, &center, &half_size);
            pushed |= jo_3d_push_out_of_box(position, &center, &half_size);
        }
        for (JO_ZERO(k), box = &__jo_scene.boxes[model->first_box]; k < model->box_count && model->first_box + k < __jo_scene.box_count;
             ++k, ++box)
        {
            jo_scene_place_box(item, box->x, box->z, box->half_x + radius, box->half_z + radius, &center, &half_size);
            pushed |= jo_3d_push_out_of_box(position, &center, &half_size);
        }
    }
    return (pushed);
}

jo_3d_mesh                          *jo_3d_scene_get_mesh(const int instance)
{
    return (instance < 0 || instance >= __jo_scene.item_count ? JO_NULL : __jo_scene.items[instance].mesh);
}

void                                jo_3d_scene_set_draw_distance(const int near_distance, const int far_distance)
{
    __jo_scene.near_distance = __jo_scene.set_near = jo_int2fixed(near_distance);
    __jo_scene.far_distance = __jo_scene.set_far = jo_int2fixed(far_distance);
}

void                                jo_3d_scene_set_fade(const int start)
{
    __jo_scene.fade_start = __jo_scene.set_fade = jo_int2fixed(start);
}

void                                jo_3d_scene_set_auto_draw_distance(const int least, const unsigned int polygons_high,
                                                                       const unsigned int polygons_low)
{
    __jo_scene.auto_least = jo_int2fixed(least);
    __jo_scene.auto_high = polygons_high;
    __jo_scene.auto_low = polygons_low;
    __jo_scene.auto_late = jo_core_get_late_frame_count();
    __jo_scene.auto_late_steps = JO_3D_SCENE_AUTO_DOWN_STEPS;
    __jo_scene.auto_since_late = JO_3D_SCENE_AUTO_CALM_FRAMES + 1;
    JO_ZERO(__jo_scene.auto_calm);
}

int                                 jo_3d_scene_get_draw_distance(void)
{
    return (jo_fixed2int(__jo_scene.far_distance));
}

int                                 jo_3d_scene_get_fade(void)
{
    return (jo_fixed2int(__jo_scene.fade_start));
}

void                                jo_3d_scene_clear(void)
{
    if (__jo_scene.items != JO_NULL)
        jo_free(__jo_scene.items);
    if (__jo_scene.draws != JO_NULL)
        jo_free(__jo_scene.draws);
    if (__jo_scene.occluders != JO_NULL)
    {
        jo_3d_point_lights_set_occlusion(JO_NULL);
        jo_3d_point_lights_set_shadow_boxes(JO_NULL, 0);
        jo_free(__jo_scene.occluders);
    }
    jo_memset(&__jo_scene, 0, sizeof(__jo_scene));
}

#endif /* !JO_COMPILE_WITH_3D_SUPPORT */

#endif /* !JO_COMPILE_WITH_FS_SUPPORT */

/*
** END OF FILE
*/
