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
/** @file tilemap.h
 *  @author Johannes Fetz
 *
 *  @brief Jo Engine maps of tiles made with the Tiled editor, shown on a scroll screen of the VDP2 and loaded in it as the
 *  camera moves
 *  @bug No known bugs.
 */

#ifndef __JO_TILEMAP_H__
# define __JO_TILEMAP_H__

#ifdef __cplusplus
extern "C" {
#endif

/*
** A map of Tiled (.tmx) converted by Compiler/COMMON/jo_tiled.py into a .JTM file:
**
**     python3 ../../Compiler/COMMON/jo_tiled.py level.tmx cd/LEVEL.JTM
**
** Its tiles (8 x 8 or 16 x 16 pixels, 256 colors) go in the VRAM of the screen once; the map of the screen is a window
** of 512 x 512 pixels around the camera: jo_tilemap_move_layer() writes only the columns and the rows of tiles that come
** in (a few dozen words), the VDP2 displays them and scrolls the screen. A map can be thousands of tiles wide.
**
** Tiles of 16 colors (--colors16): each tile uses one of 16 palettes of 15 colors (the converter shares them between the
** tiles), half the VRAM of the tiles of 256 colors and half the reads of the VDP2 (more room for the other screens):
**
**     python3 ../../Compiler/COMMON/jo_tiled.py level.tmx cd/LEVEL.JTM --colors16
*/

/** @brief A map loaded (jo_tilemap_load()) */
typedef struct
{
    const unsigned char *data;          // The .JTM file
    unsigned short      width;          // Tiles
    unsigned short      height;         // Tiles
    unsigned char       tile_size;      // 8 or 16 pixels
    unsigned char       tile_shift;     // log2(tile_size)
    unsigned char       layer_count;
    bool                own_data;       // data allocated by jo_tilemap_load() (freed by jo_tilemap_free())
    unsigned short      tile_count;     // The tile 0 is empty
    jo_color            background;     // The background color of the map in Tiled (0: none)
    jo_palette          palette;        // The colors of the map (tiles of 16 colors: its 16 palettes of 16 colors)
    const unsigned char *tile_palettes; // Tiles of 16 colors: the palette of each tile (0 to 15), JO_NULL: 256 colors
}                       jo_tilemap;

/** @brief A layer of a map shown on a scroll screen (jo_tilemap_show_layer()) */
typedef struct
{
    const jo_tilemap    *map;
    const unsigned short *tiles;        // The tiles of the layer, row after row
    unsigned short      *vram_map;      // The map of the screen (64 x 64 cells)
    unsigned short      first_cell;     // The pattern name of the first cell of the tiles (palette of 256 colors included)
    unsigned char       cell_characters; // Characters of a cell: 2 (256 colors) or 1 (16 colors)
    unsigned char       tile_characters; // Characters of a tile
    jo_scroll_screen    screen;
    bool                repeat;         // Out of the map: the map again (else no tile)
    bool                written;        // The window holds the tiles around the camera
    bool                fixed_columns;  // Repeated map whose width divides the window: all its columns written once
    bool                fixed_rows;     // The same for its height
    int                 left;           // The first column and the first row of tiles written in the window
    int                 top;
    unsigned short      columns;        // The columns and the rows written (the screen, a tile more on each side)
    unsigned short      rows;
    int                 x;              // The camera (pixels)
    int                 y;
}                       jo_tilemap_layer;

#ifdef JO_COMPILE_WITH_FS_SUPPORT

/** @brief Load a map (.JTM) of the CD
 *  @param filename Filename (upper case, like "LEVEL.JTM")
 *  @param map The map
 *  @return false if the file is missing, is not a .JTM file, or no palette is left in the color RAM
 *  @remarks The file stays in the work RAM (its layers, for jo_tilemap_get_tile()) until jo_tilemap_free()
 */
bool                    jo_tilemap_load(const char * const filename, jo_tilemap * const map);

#endif

/** @brief A map (.JTM) already in memory (built in the game, or read by another way)
 *  @param data The content of the .JTM file (kept: not copied)
 *  @param size Its size (bytes)
 *  @param map The map
 *  @return false if the data is not a .JTM file or no palette is left in the color RAM
 */
bool                    jo_tilemap_load_from_memory(const void * const data, const unsigned int size, jo_tilemap * const map);

/** @brief Free the file of a map loaded by jo_tilemap_load() (the screens that show it keep their image)
 *  @param map The map
 */
void                    jo_tilemap_free(jo_tilemap * const map);

/** @brief Find a layer by its name in Tiled
 *  @param map The map
 *  @param name Name (15 characters at most)
 *  @return Index of the layer, -1 if there is none
 */
int                     jo_tilemap_find_layer(const jo_tilemap * const map, const char * const name);

/** @brief Show a layer of a map on a scroll screen, the camera at (0, 0)
 *  @param map The map
 *  @param layer Index of the layer (0: the first layer of the map)
 *  @param screen JO_NBG1_SCREEN, JO_NBG2_SCREEN, JO_NBG3_SCREEN, or JO_NBG0_SCREEN in a game without jo_printf()
 *  (JO_COMPILE_WITH_PRINTF_MODULE = 0: NBG0 holds its text). NBG1: its bitmap is freed. Their order:
 *  jo_core_set_screens_order(); the 4 screens together are a parallax of 4 planes, and NBG1 can scroll each line on its
 *  own (jo_vdp2_next_nbg1_line_scroll_xy(): bands of clouds at their own speed)
 *  @param repeat Out of the map: the map again (a background without end), else no tile (transparent)
 *  @param view The layer shown (keep it: jo_tilemap_move_layer())
 *  @return false if the screen is not one of them, the VRAM is full, or the tiles don't fit in a bank of the VRAM
 *  @remarks The tiles of the map are copied in the VRAM of the screen: A for NBG0 and NBG1, B0 for NBG2, B1 for NBG3 (each
 *  bank read 4 times at most by the VDP2 for each pixel: the 4 screens in 256 colors fit). The rotation screen RBG0 is not
 *  supported (it takes 2 banks for itself)
 *  @remarks A repeated map whose width (or height) in tiles is a power of 2 that divides the window (512 pixels: 32 tiles
 *  of 16 x 16, 64 of 8 x 8) is written once in it: its moves write nothing
 */
bool                    jo_tilemap_show_layer(const jo_tilemap * const map, const int layer, const jo_scroll_screen screen,
                                              const bool repeat, jo_tilemap_layer * const view);

/** @brief Hide a layer shown by jo_tilemap_show_layer(): its screen is hidden, its tiles and its map are freed in the
 *  VRAM (a level left)
 *  @param view The layer shown
 *  @remarks The map stays loaded (jo_tilemap_free()), and its palette (jo_palette_free_from())
 */
void                    jo_tilemap_hide_layer(jo_tilemap_layer * const view);

/** @brief Move the camera of a layer: the tiles that come in the screen are written in its map, the screen scrolls
 *  @param view The layer shown (jo_tilemap_show_layer())
 *  @param x Left of the screen in the map (pixels)
 *  @param y Top of the screen in the map (pixels)
 *  @remarks Called by a callback of jo_core_run(): the screen scrolls with the image of the frame (see jo_vdp2_move_nbg1()).
 *  A parallax: the same x and y divided for the layers further away
 */
void                    jo_tilemap_move_layer(jo_tilemap_layer * const view, const int x, const int y);

/** @brief The tile at a point of a layer
 *  @param map The map
 *  @param layer Index of the layer
 *  @param x Point in the map (pixels)
 *  @param y Point in the map (pixels)
 *  @return Tile (0: none, out of the map too)
 */
int                     jo_tilemap_get_tile(const jo_tilemap * const map, const int layer, const int x, const int y);

/** @brief The attribute at a point of a layer: the property "attribute" of its tile in Tiled (or 1 for its property
 *  "solid"), for the collisions
 *  @param map The map
 *  @param layer Index of the layer
 *  @param x Point in the map (pixels)
 *  @param y Point in the map (pixels)
 *  @return Attribute (0: none, out of the map too)
 */
unsigned char           jo_tilemap_get_attribute(const jo_tilemap * const map, const int layer, const int x, const int y);

/** @brief Change the tile at a point of a layer (an animated tile, a door that opens, a block broken): the screen that
 *  shows the layer shows it at once
 *  @param map The map
 *  @param layer Index of the layer
 *  @param x Point in the map (pixels)
 *  @param y Point in the map (pixels)
 *  @param tile Tile (0: none, up to map->tile_count - 1)
 *  @param view The layer shown (jo_tilemap_show_layer()), JO_NULL: the layer is not shown (its next jo_tilemap_show_layer()
 *  shows the tile)
 *  @return false if the point is out of the map, or the tile or the layer doesn't exist
 *  @remarks The map is changed in the work RAM (a map of jo_tilemap_load_from_memory(): its data). Its attribute stays
 *  (jo_tilemap_set_attribute()). A few words written in the VRAM: it can be called at each frame
 */
bool                    jo_tilemap_set_tile(const jo_tilemap * const map, const int layer, const int x, const int y,
                                            const int tile, const jo_tilemap_layer * const view);

/** @brief Change the attribute at a point of a layer (see jo_tilemap_get_attribute(): the door open is not solid)
 *  @param map The map
 *  @param layer Index of the layer
 *  @param x Point in the map (pixels)
 *  @param y Point in the map (pixels)
 *  @param attribute Attribute
 *  @return false if the point is out of the map, or the layer has no attributes (no property "attribute" or "solid" in
 *  its tiles in Tiled)
 */
bool                    jo_tilemap_set_attribute(const jo_tilemap * const map, const int layer, const int x, const int y,
                                                 const unsigned char attribute);

#ifdef __cplusplus
}
#endif

#endif /* !__JO_TILEMAP_H__ */

/*
** END OF FILE
*/
