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
#include "jo/math.h"
#include "jo/malloc.h"
#include "jo/fs.h"
#include "jo/colors.h"
#include "jo/palette.h"
#include "jo/vdp2_malloc.h"
#include "jo/vdp2.h"
#include "jo/tilemap.h"
#include "internal/vdp2.h"

/*
** The .JTM file (see Compiler/COMMON/jo_tiled.py), big endian
*/
# define JO_TILEMAP_MAGIC                   (0x4A544D31)
# define JO_TILEMAP_HEADER_SIZE             (48)
# define JO_TILEMAP_TILE_SIZE_AT            (4)
# define JO_TILEMAP_LAYER_COUNT_AT          (5)
# define JO_TILEMAP_FLAGS_AT                (6)
# define JO_TILEMAP_FLAG_16_COLORS          (2)
# define JO_TILEMAP_WIDTH_AT                (8)
# define JO_TILEMAP_HEIGHT_AT               (10)
# define JO_TILEMAP_TILE_COUNT_AT           (12)
# define JO_TILEMAP_COLOR_COUNT_AT          (14)
# define JO_TILEMAP_COLORS_AT               (16)
# define JO_TILEMAP_TILES_AT                (20)
# define JO_TILEMAP_LAYERS_AT               (24)
# define JO_TILEMAP_SIZE_AT                 (28)
# define JO_TILEMAP_BACKGROUND_AT           (32)
# define JO_TILEMAP_TILE_PALETTES_AT        (36)
# define JO_TILEMAP_LAYER_RECORD_SIZE       (32)
# define JO_TILEMAP_LAYER_NAME_SIZE         (16)
# define JO_TILEMAP_LAYER_TILES_AT          (16)
# define JO_TILEMAP_LAYER_ATTRIBUTES_AT     (20)
# define JO_TILEMAP_SMALL_TILE              (8)
# define JO_TILEMAP_BIG_TILE                (16)
# define JO_TILEMAP_SMALL_TILE_SHIFT        (3)
# define JO_TILEMAP_BIG_TILE_SHIFT          (4)

/*
** The map of the screen: 64 x 64 cells of 8 x 8 pixels (512 x 512 pixels), pattern names of 1 word with character
** numbers of 12 bits (units of 32 bytes: 2 for a cell of 256 colors, 1 for a cell of 16 colors) from the start of the
** bank of the cells, and 4 bits of palette (the palette of 256 colors of the map, or the palette of 16 colors of the tile)
*/
# define JO_TILEMAP_CELL                    (8)
# define JO_TILEMAP_WINDOW_CELLS            (64)
# define JO_TILEMAP_CHARACTERS_PER_CELL     (2)
# define JO_TILEMAP_16_COLORS_CHARACTERS_PER_CELL (1)
/** @brief The cells of a tile of 16 x 16 pixels */
# define JO_TILEMAP_BIG_TILE_CELLS          (4)
# define JO_TILEMAP_MAX_CHARACTER           (4096)
# define JO_TILEMAP_PALETTE_SHIFT           (12)
/** @brief The tiles written around the screen: one more on each side */
# define JO_TILEMAP_MARGIN                  (2)

static  __jo_force_inline unsigned int  jo_tilemap_u16(const unsigned char * const p)
{
    return (((unsigned int)p[0] << 8) | p[1]);
}

static  __jo_force_inline unsigned int  jo_tilemap_u32(const unsigned char * const p)
{
    return (((unsigned int)p[0] << 24) | ((unsigned int)p[1] << 16) | ((unsigned int)p[2] << 8) | p[3]);
}

/** @brief The record of a layer in the file */
static  __jo_force_inline const unsigned char *jo_tilemap_layer_record(const jo_tilemap * const map, const int layer)
{
    return (map->data + jo_tilemap_u32(map->data + JO_TILEMAP_LAYERS_AT) + layer * JO_TILEMAP_LAYER_RECORD_SIZE);
}

bool                    jo_tilemap_load_from_memory(const void * const data, const unsigned int size, jo_tilemap * const map)
{
    const unsigned char *p;
    unsigned int        colors;
    register unsigned int i;

#ifdef JO_DEBUG
    if (data == JO_NULL || map == JO_NULL)
    {
        jo_core_error("data or map is null");
        return (false);
    }
#endif
    p = (const unsigned char *)data;
    map->data = JO_NULL;
    map->own_data = false;
    if (size < JO_TILEMAP_HEADER_SIZE || jo_tilemap_u32(p) != JO_TILEMAP_MAGIC || jo_tilemap_u32(p + JO_TILEMAP_SIZE_AT) > size ||
        (p[JO_TILEMAP_TILE_SIZE_AT] != JO_TILEMAP_SMALL_TILE && p[JO_TILEMAP_TILE_SIZE_AT] != JO_TILEMAP_BIG_TILE) ||
        p[JO_TILEMAP_LAYER_COUNT_AT] == 0)
    {
#ifdef JO_DEBUG
        jo_core_error("not a tile map (.JTM)");
#endif
        return (false);
    }
    jo_create_palette(&map->palette);
    if (map->palette.data == JO_NULL)
        return (false);
    map->data = p;
    map->tile_size = p[JO_TILEMAP_TILE_SIZE_AT];
    map->tile_shift = map->tile_size == JO_TILEMAP_BIG_TILE ? JO_TILEMAP_BIG_TILE_SHIFT : JO_TILEMAP_SMALL_TILE_SHIFT;
    map->layer_count = p[JO_TILEMAP_LAYER_COUNT_AT];
    map->width = (unsigned short)jo_tilemap_u16(p + JO_TILEMAP_WIDTH_AT);
    map->height = (unsigned short)jo_tilemap_u16(p + JO_TILEMAP_HEIGHT_AT);
    map->tile_count = (unsigned short)jo_tilemap_u16(p + JO_TILEMAP_TILE_COUNT_AT);
    map->background = (jo_color)jo_tilemap_u16(p + JO_TILEMAP_BACKGROUND_AT);
    map->tile_palettes = (jo_tilemap_u16(p + JO_TILEMAP_FLAGS_AT) & JO_TILEMAP_FLAG_16_COLORS) ?
                         p + jo_tilemap_u32(p + JO_TILEMAP_TILE_PALETTES_AT) : JO_NULL;
    colors = jo_tilemap_u16(p + JO_TILEMAP_COLOR_COUNT_AT);
    for (JO_ZERO(i); i < colors && i < JO_PALETTE_MAX_COLORS; ++i)
        map->palette.data[i] = (jo_color)jo_tilemap_u16(p + jo_tilemap_u32(p + JO_TILEMAP_COLORS_AT) + JO_MULT_BY_2(i));
    return (true);
}

#ifdef JO_COMPILE_WITH_FS_SUPPORT

bool                    jo_tilemap_load(const char * const filename, jo_tilemap * const map)
{
    char                *file;
    int                 len;

#ifdef JO_DEBUG
    if (filename == JO_NULL || map == JO_NULL)
    {
        jo_core_error("filename or map is null");
        return (false);
    }
#endif
    map->data = JO_NULL;
    if ((file = jo_fs_read_file(filename, &len)) == JO_NULL)
        return (false);
    if (!jo_tilemap_load_from_memory(file, (unsigned int)len, map))
    {
        jo_free(file);
        return (false);
    }
    map->own_data = true;
    return (true);
}

#endif

void                    jo_tilemap_free(jo_tilemap * const map)
{
    if (map->own_data && map->data != JO_NULL)
        jo_free((void *)map->data);
    map->data = JO_NULL;
    map->own_data = false;
}

int                     jo_tilemap_find_layer(const jo_tilemap * const map, const char * const name)
{
    const unsigned char *rec;
    register int        k;
    register int        i;

    for (JO_ZERO(k); k < map->layer_count; ++k)
    {
        rec = jo_tilemap_layer_record(map, k);
        for (JO_ZERO(i); i < JO_TILEMAP_LAYER_NAME_SIZE && rec[i] == (unsigned char)name[i] && name[i] != '\0'; ++i)
            ;
        if (i < JO_TILEMAP_LAYER_NAME_SIZE && rec[i] == '\0' && name[i] == '\0')
            return (k);
    }
    return (-1);
}

/** @brief The column (or the row) of the map shown at a column (or a row) of tiles of a layer
 *  @param t Column (or row) of the layer
 *  @param size Width (or height) of the map in tiles
 *  @param repeat The map again out of it
 *  @return Column (or row) of the map, -1: none
 */
static  __jo_force_inline int   jo_tilemap_wrap(int t, const int size, const bool repeat)
{
    if (t >= 0 && t < size)
        return (t);
    if (!repeat)
        return (-1);
    if (JO_IS_POW2(size))
        return (JO_MOD_POW2(t, size));
    t %= size;
    return (t < 0 ? t + size : t);
}

/** @brief The column (or the row) of tiles of a place in pixels: a constant shift for each size of tile (the CPU has no variable one). Rounded down */
static  __jo_force_inline int   jo_tilemap_tile_of(const jo_tilemap * const map, const int pixel)
{
    return (map->tile_size == JO_TILEMAP_SMALL_TILE ? pixel >> JO_TILEMAP_SMALL_TILE_SHIFT : pixel >> JO_TILEMAP_BIG_TILE_SHIFT);
}

/** @brief The pattern name of the first cell of a tile
 *  @param view The layer shown
 *  @param tile Tile
 *  @return Pattern name (its next cells: + view->cell_characters each)
 */
static  __jo_force_inline unsigned int  jo_tilemap_tile_name(const jo_tilemap_layer * const view, const unsigned int tile)
{
    unsigned int                name;

    name = view->first_cell + tile * view->tile_characters;
    if (view->map->tile_palettes != JO_NULL)
        name |= (unsigned int)view->map->tile_palettes[tile] << JO_TILEMAP_PALETTE_SHIFT;
    return (name);
}

#ifdef JO_COMPILE_WITH_TATE_SUPPORT

/** @brief Pixels of a cell: 8 x 8 */
# define JO_TILEMAP_CELL_PIXELS             (JO_TILEMAP_CELL * JO_TILEMAP_CELL)
/** @brief Bytes of a character (a cell of 16 colors: 1, of 256 colors: 2) */
# define JO_TILEMAP_CHARACTER_BYTES         (32)
# define JO_TILEMAP_NIBBLE_BITS             (4)
# define JO_TILEMAP_NIBBLE_MASK             (0xF)

/** @brief A pixel of a cell
 *  @param cell The cell
 *  @param i Pixel (row x 8 + column)
 *  @param colors_16 Cell of 16 colors (2 pixels in a byte, the left one in the high bits)
 *  @return Color index
 */
static  __jo_force_inline unsigned int  jo_tilemap_cell_pixel(const unsigned char * const cell, const int i, const bool colors_16)
{
    if (!colors_16)
        return (cell[i]);
    return ((i & 1) ? cell[JO_DIV_BY_2(i)] & JO_TILEMAP_NIBBLE_MASK : cell[JO_DIV_BY_2(i)] >> JO_TILEMAP_NIBBLE_BITS);
}

/** @brief Copy the tiles of a map to the VRAM, each cell turned for the vertical screen (see jo_tate_set())
 *  @param src The cells of the tiles
 *  @param dst VRAM
 *  @param bytes Size
 *  @param colors_16 Cells of 16 colors (32 bytes each), else of 256 colors (64 bytes each)
 */
static void                     jo_tilemap_tate_copy(const unsigned char *src, unsigned char *dst, const unsigned int bytes,
                                                     const bool colors_16)
{
    unsigned char               turned[JO_TILEMAP_CELL_PIXELS] __attribute__((aligned(4)));
    const unsigned char         *end;
    unsigned int                cell_bytes;
    unsigned int                pixel;
    register int                x;
    register int                y;

    cell_bytes = colors_16 ? JO_TILEMAP_CHARACTER_BYTES : JO_TILEMAP_CELL_PIXELS;
    for (end = src + bytes; src < end; src += cell_bytes, dst += cell_bytes)
    {
        if (colors_16)
            jo_memset(turned, 0, cell_bytes);
        // (turned to the left: the pixel (x, y) shows the pixel (y, 7 - x) of the cell; to the right: (7 - y, x))
        for (JO_ZERO(y); y < JO_TILEMAP_CELL; ++y)
            for (JO_ZERO(x); x < JO_TILEMAP_CELL; ++x)
            {
                pixel = jo_tilemap_cell_pixel(src, __jo_tate == JO_TATE_LEFT ? (JO_TILEMAP_CELL - 1 - x) * JO_TILEMAP_CELL + y :
                                              x * JO_TILEMAP_CELL + JO_TILEMAP_CELL - 1 - y, colors_16);
                if (!colors_16)
                    turned[y * JO_TILEMAP_CELL + x] = (unsigned char)pixel;
                else
                    turned[JO_DIV_BY_2(y * JO_TILEMAP_CELL + x)] |= (unsigned char)((x & 1) ? pixel : pixel << JO_TILEMAP_NIBBLE_BITS);
            }
        jo_memcpy(dst, turned, cell_bytes);
    }
}

/** @brief Write a cell of the screen as the player sees it in the map of the screen of the TV (see jo_tate_set())
 *  @param view The layer shown
 *  @param cx Column of the cell
 *  @param cy Row of the cell
 *  @param name Pattern name
 */
static  __jo_force_inline void  jo_tilemap_tate_write_cell(const jo_tilemap_layer * const view, const int cx, const int cy,
                                                           const unsigned int name)
{
    int                         x;
    int                         y;

    // (turned to the left: the cell (x, y) of the screen of the game is the cell (-1 - y, x) of the TV; to the right
    // (y, -1 - x))
    x = __jo_tate == JO_TATE_LEFT ? -1 - cy : cy;
    y = __jo_tate == JO_TATE_LEFT ? cx : -1 - cx;
    view->vram_map[JO_MOD_POW2(y, JO_TILEMAP_WINDOW_CELLS) * JO_TILEMAP_WINDOW_CELLS + JO_MOD_POW2(x, JO_TILEMAP_WINDOW_CELLS)] =
        (unsigned short)name;
}

#endif

/** @brief Write a tile of the layer in the map of the screen (its place in the window: its column and its row modulo the
 *  window)
 *  @param view The layer shown
 *  @param tx Column of the tile in the map
 *  @param ty Row of the tile in the map
 *  @param tile The tile (0: out of the map)
 */
static void                     jo_tilemap_write_tile(const jo_tilemap_layer * const view, const int tx, const int ty, const unsigned int tile)
{
    unsigned short              *cell;
    unsigned int                name;
    unsigned int                next;

    name = jo_tilemap_tile_name(view, tile);
    next = view->cell_characters;
#ifdef JO_COMPILE_WITH_TATE_SUPPORT
    if (__jo_tate != JO_TATE_OFF)
    {
        if (view->map->tile_size == JO_TILEMAP_SMALL_TILE)
        {
            jo_tilemap_tate_write_cell(view, tx, ty, name);
            return;
        }
        jo_tilemap_tate_write_cell(view, JO_MULT_BY_2(tx), JO_MULT_BY_2(ty), name);
        jo_tilemap_tate_write_cell(view, JO_MULT_BY_2(tx) + 1, JO_MULT_BY_2(ty), name + next);
        jo_tilemap_tate_write_cell(view, JO_MULT_BY_2(tx), JO_MULT_BY_2(ty) + 1, name + 2 * next);
        jo_tilemap_tate_write_cell(view, JO_MULT_BY_2(tx) + 1, JO_MULT_BY_2(ty) + 1, name + 3 * next);
        return;
    }
#endif
    if (view->map->tile_size == JO_TILEMAP_SMALL_TILE)
    {
        cell = view->vram_map + JO_MOD_POW2(ty, JO_TILEMAP_WINDOW_CELLS) * JO_TILEMAP_WINDOW_CELLS +
               JO_MOD_POW2(tx, JO_TILEMAP_WINDOW_CELLS);
        *cell = (unsigned short)name;
        return;
    }
    // (a tile of 16 x 16: its 4 cells, top left, top right, bottom left, bottom right)
    cell = view->vram_map + JO_MULT_BY_2(JO_MOD_POW2(ty, JO_TILEMAP_WINDOW_CELLS / 2)) * JO_TILEMAP_WINDOW_CELLS +
           JO_MULT_BY_2(JO_MOD_POW2(tx, JO_TILEMAP_WINDOW_CELLS / 2));
    cell[0] = (unsigned short)name;
    cell[1] = (unsigned short)(name + next);
    cell[JO_TILEMAP_WINDOW_CELLS] = (unsigned short)(name + 2 * next);
    cell[JO_TILEMAP_WINDOW_CELLS + 1] = (unsigned short)(name + 3 * next);
}

/** @brief Write some tiles of the layer in the map of the screen, one after the other. The map is looked for once: from a tile to the next one, its place
 *  goes on, back to the start of the map at its end with repeat
 *  @param tx Column of the first one
 *  @param ty Row of the first one
 *  @param count Tiles
 *  @param down A column, else a row
 */
static  __jo_force_inline void  jo_tilemap_write_band(const jo_tilemap_layer * const view, int tx, int ty, int count, const bool down)
{
    const unsigned short        *tiles;
    int                         width;
    int                         size;
    int                         place;
    int                         fixed;

    width = view->map->width;
    size = down ? view->map->height : width;
    fixed = down ? jo_tilemap_wrap(tx, width, view->repeat) : jo_tilemap_wrap(ty, view->map->height, view->repeat);
    place = down ? ty : tx;
    if (view->repeat)
        place = jo_tilemap_wrap(place, size, true);
    // (out of the map: the tile 0 everywhere)
    else if (fixed < 0)
        size = fixed = 0;
    tiles = view->tiles + (down ? fixed : fixed * width);
    for (; count > 0; --count)
    {
        jo_tilemap_write_tile(view, tx, ty, place >= 0 && place < size ? tiles[down ? place * width : place] : 0);
        if (++place == size && view->repeat)
            JO_ZERO(place);
        if (down)
            ++ty;
        else
            ++tx;
    }
}

static void                     jo_tilemap_write_column(const jo_tilemap_layer * const view, const int tx)
{
    jo_tilemap_write_band(view, tx, view->top, view->rows, true);
}

static void                     jo_tilemap_write_row(const jo_tilemap_layer * const view, const int ty)
{
    jo_tilemap_write_band(view, view->left, ty, view->columns, false);
}

static void                     jo_tilemap_scroll_screen(const jo_tilemap_layer * const view)
{
    int                         x;
    int                         y;

    x = view->x;
    y = view->y;
#ifdef JO_COMPILE_WITH_TATE_SUPPORT
    // (the screen of the TV that shows the screen of the game, see jo_tilemap_tate_write_cell())
    if (__jo_tate == JO_TATE_LEFT)
    {
        x = -__jo_screen.background_width - view->y;
        y = view->x;
    }
    else if (__jo_tate == JO_TATE_RIGHT)
    {
        x = view->y;
        y = -__jo_screen.background_height - view->x;
    }
#endif
    switch (view->screen)
    {
        case JO_NBG0_SCREEN:
            jo_vdp2_move_nbg0(x, y);
            break;
        case JO_NBG1_SCREEN:
            jo_vdp2_move_nbg1(x, y);
            break;
        case JO_NBG2_SCREEN:
            jo_vdp2_move_nbg2(x, y);
            break;
        case JO_NBG3_SCREEN:
            jo_vdp2_move_nbg3(x, y);
            break;
        default:
            break;
    }
}

bool                            jo_tilemap_show_layer(const jo_tilemap * const map, const int layer, const jo_scroll_screen screen,
                                                      const bool repeat, jo_tilemap_layer * const view)
{
    const unsigned char         *rec;
    unsigned char               *cell;
    unsigned int                bytes;
    unsigned int                first;
    int                         window;
    bool                        colors_16;

#ifdef JO_DEBUG
    if (map == JO_NULL || map->data == JO_NULL || view == JO_NULL)
    {
        jo_core_error("map or view is null");
        return (false);
    }
    if (__JO_INDEX_IS_WRONG(layer, map->layer_count, "layer"))
        return (false);
#endif
    if (layer < 0 || layer >= map->layer_count)
        return (false);
    colors_16 = map->tile_palettes != JO_NULL;
    bytes = (unsigned int)map->tile_count * map->tile_size * map->tile_size;
    if (colors_16)
        bytes = JO_DIV_BY_2(bytes);
    if (!__jo_vdp2_set_tile_screen(screen, bytes, colors_16 ? map->palette.id : -1, &cell, &view->vram_map))
        return (false);
    first = JO_VDP2_CELL_TO_MAP_OFFSET(cell);
    if (first + JO_DIV_BY_32(bytes) > JO_TILEMAP_MAX_CHARACTER)
    {
#ifdef JO_DEBUG
        jo_core_error("the tiles of the map cross a bank of the VRAM (%d bytes)", bytes);
#endif
        return (false);
    }
#ifdef JO_COMPILE_WITH_TATE_SUPPORT
    if (__jo_tate != JO_TATE_OFF)
        jo_tilemap_tate_copy(map->data + jo_tilemap_u32(map->data + JO_TILEMAP_TILES_AT), cell, bytes, colors_16);
    else
#endif
    jo_dma_copy(map->data + jo_tilemap_u32(map->data + JO_TILEMAP_TILES_AT), cell, bytes);
    rec = jo_tilemap_layer_record(map, layer);
    view->map = map;
    view->tiles = (const unsigned short *)(map->data + jo_tilemap_u32(rec + JO_TILEMAP_LAYER_TILES_AT));
    // (16 colors: the palette of 256 colors of the map is the supplementary palette of the screen, the pattern names
    // hold the palette of 16 colors of each tile)
    view->first_cell = (unsigned short)(colors_16 ? first : first | ((unsigned int)map->palette.id << JO_TILEMAP_PALETTE_SHIFT));
    view->cell_characters = (unsigned char)(colors_16 ? JO_TILEMAP_16_COLORS_CHARACTERS_PER_CELL : JO_TILEMAP_CHARACTERS_PER_CELL);
    view->tile_characters = (unsigned char)(map->tile_size == JO_TILEMAP_SMALL_TILE ? view->cell_characters :
                                            JO_TILEMAP_BIG_TILE_CELLS * view->cell_characters);
    view->screen = screen;
    view->repeat = repeat;
    view->written = false;
    window = (JO_TILEMAP_WINDOW_CELLS * JO_TILEMAP_CELL) >> map->tile_shift;
    // (a repeated map whose width divides the window fills it once: the screen scrolls without any write, its lines can
    // show any part of it, see jo_vdp2_next_nbg1_line_scroll_xy())
    view->fixed_columns = repeat && JO_MOD_POW2(window, map->width) == 0 && (map->width & (map->width - 1)) == 0;
    view->fixed_rows = repeat && JO_MOD_POW2(window, map->height) == 0 && (map->height & (map->height - 1)) == 0;
    // (the screen of the game: the TV turned on the vertical screen, see jo_tate_set())
    view->columns = (unsigned short)(view->fixed_columns ? window : JO_MIN(window,
                                     ((jo_tate_get() == JO_TATE_OFF ? JO_TV_WIDTH : JO_TV_HEIGHT) >> map->tile_shift) + JO_TILEMAP_MARGIN));
    view->rows = (unsigned short)(view->fixed_rows ? window : JO_MIN(window,
                                  ((jo_tate_get() == JO_TATE_OFF ? JO_TV_HEIGHT : JO_TV_WIDTH) >> map->tile_shift) + JO_TILEMAP_MARGIN));
    jo_tilemap_move_layer(view, 0, 0);
    return (true);
}

void                            jo_tilemap_hide_layer(jo_tilemap_layer * const view)
{
    if (view->map == JO_NULL)
        return;
    __jo_vdp2_free_tile_screen(view->screen);
    view->map = JO_NULL;
    view->written = false;
}

void                            jo_tilemap_move_layer(jo_tilemap_layer * const view, const int x, const int y)
{
    int                         left;
    int                         top;
    register int                k;

    left = view->fixed_columns ? 0 : jo_tilemap_tile_of(view->map, x);
    top = view->fixed_rows ? 0 : jo_tilemap_tile_of(view->map, y);
    view->x = x;
    view->y = y;
    if (!view->written || JO_ABS(left - view->left) >= view->columns || JO_ABS(top - view->top) >= view->rows)
    {
        view->left = left;
        view->top = top;
        for (k = top; k < top + view->rows; ++k)
            jo_tilemap_write_row(view, k);
        view->written = true;
    }
    else
    {
        while (view->left < left)
        {
            jo_tilemap_write_column(view, view->left + view->columns);
            ++view->left;
        }
        while (view->left > left)
            jo_tilemap_write_column(view, --view->left);
        while (view->top < top)
        {
            jo_tilemap_write_row(view, view->top + view->rows);
            ++view->top;
        }
        while (view->top > top)
            jo_tilemap_write_row(view, --view->top);
    }
    jo_tilemap_scroll_screen(view);
}

int                             jo_tilemap_get_tile(const jo_tilemap * const map, const int layer, const int x, const int y)
{
    int                         tx;
    int                         ty;

    tx = jo_tilemap_tile_of(map, x);
    ty = jo_tilemap_tile_of(map, y);
    if (layer < 0 || layer >= map->layer_count || x < 0 || y < 0 || tx >= map->width || ty >= map->height)
        return (0);
    return (((const unsigned short *)(map->data + jo_tilemap_u32(jo_tilemap_layer_record(map, layer) + JO_TILEMAP_LAYER_TILES_AT)))
            [ty * map->width + tx]);
}

unsigned char                   jo_tilemap_get_attribute(const jo_tilemap * const map, const int layer, const int x, const int y)
{
    unsigned int                at;
    int                         tx;
    int                         ty;

    tx = jo_tilemap_tile_of(map, x);
    ty = jo_tilemap_tile_of(map, y);
    if (layer < 0 || layer >= map->layer_count || x < 0 || y < 0 || tx >= map->width || ty >= map->height)
        return (0);
    at = jo_tilemap_u32(jo_tilemap_layer_record(map, layer) + JO_TILEMAP_LAYER_ATTRIBUTES_AT);
    if (at == 0)
        return (0);
    return (map->data[at + ty * map->width + tx]);
}

/** @brief The first place of a column (or a row) of the map in the window of the screen. With repeat, the next ones: + size each
 *  @param t Column (or row) of the map
 *  @param size Width (or height) of the map in tiles
 *  @param start The one of the layer at the start of the window
 *  @param repeat The map again out of it
 *  @return Tiles from the start of the window (out of it: not seen)
 */
static  __jo_force_inline int   jo_tilemap_find(const int t, const int size, const int start, const bool repeat)
{
    int                         place;

    place = t - (repeat ? jo_tilemap_wrap(start, size, true) : start);
    if (place >= 0)
        return (place);
    return (repeat ? place + size : JO_TILEMAP_WINDOW_CELLS);
}

bool                            jo_tilemap_set_tile(const jo_tilemap * const map, const int layer, const int x, const int y,
                                                    const int tile, const jo_tilemap_layer * const view)
{
    int                         tx;
    int                         ty;
    register int                c;
    register int                r;
    int                         first;

#ifdef JO_DEBUG
    if (map == JO_NULL || map->data == JO_NULL)
    {
        jo_core_error("map is null");
        return (false);
    }
#endif
    tx = jo_tilemap_tile_of(map, x);
    ty = jo_tilemap_tile_of(map, y);
    if (layer < 0 || layer >= map->layer_count || x < 0 || y < 0 || tx >= map->width || ty >= map->height ||
        tile < 0 || tile >= map->tile_count)
        return (false);
    ((unsigned short *)(map->data + jo_tilemap_u32(jo_tilemap_layer_record(map, layer) + JO_TILEMAP_LAYER_TILES_AT)))
        [ty * map->width + tx] = (unsigned short)tile;
    if (view == JO_NULL || !view->written || view->map != map ||
        view->tiles != (const unsigned short *)(map->data + jo_tilemap_u32(jo_tilemap_layer_record(map, layer) + JO_TILEMAP_LAYER_TILES_AT)))
        return (true);
    // (the tile in the window of the screen: once, or at each copy of the map that the window holds with repeat)
    first = jo_tilemap_find(tx, map->width, view->left, view->repeat);
    for (r = jo_tilemap_find(ty, map->height, view->top, view->repeat); r < view->rows; r += view->repeat ? map->height : view->rows)
        for (c = first; c < view->columns; c += view->repeat ? map->width : view->columns)
            jo_tilemap_write_tile(view, view->left + c, view->top + r, (unsigned int)tile);
    return (true);
}

bool                            jo_tilemap_set_attribute(const jo_tilemap * const map, const int layer, const int x, const int y,
                                                         const unsigned char attribute)
{
    unsigned int                at;
    int                         tx;
    int                         ty;

#ifdef JO_DEBUG
    if (map == JO_NULL || map->data == JO_NULL)
    {
        jo_core_error("map is null");
        return (false);
    }
#endif
    tx = jo_tilemap_tile_of(map, x);
    ty = jo_tilemap_tile_of(map, y);
    if (layer < 0 || layer >= map->layer_count || x < 0 || y < 0 || tx >= map->width || ty >= map->height)
        return (false);
    at = jo_tilemap_u32(jo_tilemap_layer_record(map, layer) + JO_TILEMAP_LAYER_ATTRIBUTES_AT);
    if (at == 0)
        return (false);
    ((unsigned char *)map->data)[at + ty * map->width + tx] = attribute;
    return (true);
}

/*
** END OF FILE
*/
