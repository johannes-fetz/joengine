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
/** @file image.h
 *  @author Johannes Fetz
 *
 *  @brief Jo Engine Image definition and tools
 *  @bug No known bugs.
 */

#ifndef __JO_IMAGE_H__
# define __JO_IMAGE_H__

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Get tile count in table (see Tileset Demo)
 *  @param TILE_TABLE jo_tile[] TABLE
 */
# define JO_TILE_COUNT(TILE_TABLE)    (sizeof(TILE_TABLE) / sizeof(jo_tile))

/** @brief Add a sprite
 *  @param img Pointer to an image struct
 *  @param src_color Color to replace
 *  @param dest_color New color
 */
void	jo_replace_color(const jo_img * const img, const jo_color src_color, const jo_color dest_color);

#ifdef JO_COMPILE_WITH_FS_SUPPORT

/** @brief Load a BIN image
 *  @remarks The BIN format: the width and the height (16 bits each), then the colors of the pixels row after row (16 bits
 *  each, the format of jo_color), all in little endian (the bytes swapped at the loading)
 *  @param img Image (set data to NULL for dynamic allocation)
 *  @param sub_dir Sub directory name (use JO_ROOT_DIR if the file is on the root directory)
 *  @param filename Filename (upper case and shorter as possible like "A.BIN")
 *  @param transparent_color Transparent color (see colors.h). Use JO_COLOR_Transparent by default
 *  @return true if succeeded otherwise false
 */
bool        jo_bin_loader(jo_img *img, const char * const sub_dir, const char *const filename, const jo_color transparent_color);

/** @brief Add tileset sprites from a BIN file
 *  @param sub_dir Sub directory name (use JO_ROOT_DIR if the file is on the root directory)
 *  @param filename Filename (upper case and shorter as possible like "A.BIN")
 *  @param transparent_color Transparent color (see colors.h). Use JO_COLOR_Transparent by default
 *  @param tileset Table of tiles
 *  @param tile_count Number of tile in the entire image
 *  @return Sprite Id of the first image or -1 if failed
 */
int		jo_sprite_add_bin_tileset(const char * const sub_dir, const char * const filename, const jo_color transparent_color, const jo_tile * const tileset, const unsigned int tile_count);

/** @brief Add a sprite from a BIN file
 *  @param sub_dir Sub directory name (use JO_ROOT_DIR if the file is on the root directory)
 *  @param filename Filename (upper case and shorter as possible like "A.BIN")
 *  @param transparent_color Transparent color (see colors.h). Use JO_COLOR_Transparent by default
 *  @return Sprite Id or -1 if failed
 */
int		jo_sprite_add_bin(const char * const sub_dir, const char * const filename, const jo_color transparent_color);

/** @brief Add a sprite from a BIN file as a 16 colors texture with its color lookup table when it has 14 colors at most (the index 15 is the end code) (see
 *  jo_sprite_add_image_4bits_lut(): 4 times less VRAM), else as an RGB sprite
 *  @param sub_dir Sub directory name (use JO_ROOT_DIR if the file is on the root directory)
 *  @param filename Filename (upper case and shorter as possible like "A.BIN")
 *  @param transparent_color Transparent color (see colors.h). Use JO_COLOR_Transparent by default
 *  @return Sprite Id or -1 if failed
 */
int		jo_sprite_add_bin_4bits_lut(const char * const sub_dir, const char * const filename, const jo_color transparent_color);

/** @brief Add a set of image from a TEX file format
 *  @param sub_dir Sub directory name (use JO_ROOT_DIR if the file is on the root directory)
 *  @param filename Filename (upper case and shorter as possible like "A.TEX")
 *  @param transparent_color Transparent color (see colors.h). Use JO_COLOR_Transparent by default
 *  @remarks  Sample file with 3 Textures (it's very similar to the MAP file format):
 *  @remarks  1.TGA
 *  @remarks  2.BIN
 *  @remarks  3.TGA
 *  @return Sprite Id of the first image or -1 if failed
 */
int		jo_sprite_add_image_pack(const char * const sub_dir, const char * const filename, const jo_color transparent_color);

/*
** Sprite packs: the 16 colors textures of a game in one file, each with its color lookup table and its anchor (see
** jo_sprite_set_anchor()), written by Compiler/COMMON/jo_sprite_pack.py (format: Documentation/sprite_pack_format.md).
** The textures are read one after the other (a pack of several hundreds of KB needs no buffer of its size in the work
** RAM); a pack compressed by jo_lz.py -f is read as it is
*/

/** @brief Add the sprites of a sprite pack: the colors of the tables are RGB (drawn like RGB textures: gouraud shading,
 *  half transparency)
 *  @param filename File name in the current directory (upper case, like "COMMON.SPR")
 *  @return Sprite Id of the first texture (the others follow it), -1 if the file is missing, is not a sprite pack, is
 *  empty, or the work RAM or the VRAM is full (the sprites added by the call are then freed)
 */
int     jo_sprite_add_pack(const char * const filename);

/** @brief Add the sprites of a sprite pack whose tables hold palette indexes (1 to 255: the colors of a palette, see
 *  jo_palette_load()): the VDP1 writes palette codes, the VDP2 shows them with the colors of the color RAM (its color
 *  calculations, the priority of the sprites)
 *  @param filename File name in the current directory
 *  @param palette_code Code added to each index of the tables (not to 0, the transparent pixels): the color code of the
 *  palette (jo_palette_color(palette, 0)) plus the bits of the sprite type used by the game (priority, color calculation)
 *  @return Sprite Id of the first texture, -1 if failed (see jo_sprite_add_pack())
 */
int     jo_sprite_add_pack_palette(const char * const filename, const int palette_code);

/** @brief Add the sprites of a sprite pack in color bank mode: no table in the VRAM, the first color of the table of each
 *  texture in the file is its sub-palette of 16 colors (0 to 127 of a palette)
 *  @param filename File name in the current directory
 *  @param palette_code Color code of the palette (jo_palette_color(palette, 0)) plus the bits of the sprite type
 *  @param color_codes Output: the color code of each texture (palette_code + 16 x its sub-palette), to draw it with
 *  (jo_sprite_set_palette_code())
 *  @param max_count Size of color_codes (a pack with more textures fails)
 *  @return Sprite Id of the first texture, -1 if failed (see jo_sprite_add_pack())
 */
int     jo_sprite_add_pack_bank(const char * const filename, const int palette_code, unsigned short * const color_codes,
                                const int max_count);

/** @brief Put the textures of a sprite pack in the place of sprites of the same sizes (another player's colors and
 *  face, another set of frames): their pixels, their tables and their anchors, no new sprite
 *  @param filename File name in the current directory
 *  @param first_sprite_id Sprite Id of the first sprite replaced (the others follow it)
 *  @return false if the file is missing or not a sprite pack, or a texture has not the size of the sprite it replaces
 *  (the textures before it are replaced)
 */
bool    jo_sprite_replace_pack(const char * const filename, const int first_sprite_id);

#endif /* !JO_COMPILE_WITH_FS_SUPPORT */

/** @brief Add the sprites of a sprite pack already in the memory (read beforehand by jo_fs_read_file(), kept to be added
 *  again quickly: the sprites of a boss freed and added again in the middle of a level)
 *  @param data Content of the file (decompressed)
 *  @param length Bytes
 *  @return Sprite Id of the first texture, -1 if failed (see jo_sprite_add_pack())
 */
int     jo_sprite_add_pack_from_memory(const void * const data, const int length);

/** @brief Load a BIN image from stream
 *  @param img Image (set data to NULL for dynamic allocation)
 *  @param stream Raw bin file contents
 *  @param transparent_color Transparent color (see colors.h). Use JO_COLOR_Transparent by default
 *  @return true if succeeded otherwise false
 */
bool        jo_bin_loader_from_stream(jo_img *img, char *stream, const jo_color transparent_color);

/** @brief Add a sprite from a BIN file
 *  @param stream Raw bin file contents
 *  @param transparent_color Transparent color (see colors.h). Use JO_COLOR_Transparent by default
 *  @return Sprite Id or -1 if failed
 */
int     jo_sprite_add_bin_from_stream(char *stream, const jo_color transparent_color);

/** @brief Free an image loaded from CD
 *  @param img Pointer to an image struct (jo_img, jo_img_8bits or jo_raw_img)
 */
void	jo_free_img(void * const img);

#ifdef __cplusplus
}
#endif

#endif /* !__JO_IMAGE_H__ */

/*
** END OF FILE
*/
