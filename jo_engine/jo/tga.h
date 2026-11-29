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
/** @file tga.h
 *  @author Johannes Fetz
 *
 *  @brief Jo Engine Truevision Targa format support
 *  @remarks 8 bits (color mapped), 24 and 32 bits (true color), raw or compressed (RLE), rows from the bottom or the top
 *  @bug jo_tga_tileset_loader is not tested
 */

#ifndef __JO_TGA_H__
# define __JO_TGA_H__

#ifdef __cplusplus
extern "C" {
#endif

#ifdef JO_COMPILE_WITH_TGA_SUPPORT

/*
** TYPEDEFS
*/
/** @brief Function prototype for () */
typedef jo_palette*	(*jo_tga_palette_handling_callback)(void);

/** @brief tga error code */
typedef enum
{
    JO_TGA_OK = 0,
    JO_TGA_FILE_NOT_FOUND = 1,
    JO_TGA_UNSUPPORTED_FORMAT = 2,
    JO_TGA_OUT_OF_MEMORY = 3
}					t_tga_error_code;

/** @brief The transparent_color of a 8 bits TGA to make a color of its palette transparent
 *  @param INDEX Index of the color in the palette of the TGA file (0 to 254)
 *  @details The pixels of a 8 bits TGA are stored with their index + 1 (the value 0 is transparent on the Saturn), so the
 *  transparent color is given with the same + 1. 0 (JO_COLOR_Transparent) adds no transparent color.
 *  Example: jo_sprite_add_tga("TEX", "SON8.TGA", JO_TGA_TRANSPARENT_INDEX(0)) (the color 0 of the palette transparent)
 *  @warning The index 255 is always transparent (255 + 1 is 0 in 8 bits) and its color is not loaded
 */
# define JO_TGA_TRANSPARENT_INDEX(INDEX)     ((INDEX) + 1)

/** @brief Set the callback to handle TGA palette for 8 bits image
 *  @param callback The callback
 *  @warning This function is mandatory if you use 8 bits TGA (but you can use jo_set_tga_default_palette() instead)
 */
void                    jo_set_tga_palette_handling(jo_tga_palette_handling_callback callback);

/** @brief Set the palette to use for 8 bits image
 *  @param palette The Palette
 *  @warning This function is mandatory if you use 8 bits TGA (but you can use jo_set_tga_palette_handling() instead)
 *  @warning The content of the palette will be filled when the image is loaded
 */
void                    jo_set_tga_default_palette(jo_palette *palette);

/** @brief Load a TGA image from stream
 *  @param img Image (set data to NULL for dynamic allocation)
 *  @param stream Raw TGA contents
 *  @param transparent_color Transparent color or palette index for 8 bits image. Use JO_COLOR_Transparent by default
 *  @warning 8 bits TGA: pass JO_TGA_TRANSPARENT_INDEX(index), the index in the palette of the TGA file + 1, not
 *  the index itself (the first color is 1 not 0); 0 (JO_COLOR_Transparent) adds no transparent color
 *  @warning 8 bits TGA: 255 colors max (index 0 to 254), the index 255 is always transparent
 *  @return t_tga_error_code
 */
t_tga_error_code		jo_tga_loader_from_stream(jo_img *img, char *stream, const jo_color transparent_color);

/** @brief Add a sprite from a TGA stream
 *  @param stream Raw TGA contents
 *  @param transparent_color Transparent color (see colors.h), or JO_TGA_TRANSPARENT_INDEX(index in the palette) for a 8
 *  bits image. Use JO_COLOR_Transparent by default
 *  @return Sprite Id or -1 if failed
 */
int     jo_sprite_add_tga_from_stream(char *stream, const jo_color transparent_color);

#ifdef JO_COMPILE_WITH_FS_SUPPORT

/** @brief Add a sprite from a TGA file
 *  @param sub_dir Sub directory name (use JO_ROOT_DIR if the file is on the root directory)
 *  @param filename Filename (upper case and shorter as possible like "A.TGA")
 *  @param transparent_color Transparent color or palette index for 8 bits image. Use JO_COLOR_Transparent by default
 *  @warning 8 bits TGA: pass JO_TGA_TRANSPARENT_INDEX(index), the index in the palette of the TGA file + 1, not
 *  the index itself (the first color is 1 not 0); 0 (JO_COLOR_Transparent) adds no transparent color
 *  @warning 8 bits TGA: 255 colors max (index 0 to 254), the index 255 is always transparent
 *  @return Sprite Id or -1 if failed
 */
int		jo_sprite_add_tga(const char * const sub_dir, const char * const filename, const jo_color transparent_color);

/** @brief Load a TGA image
 *  @param img Image (set data to NULL for dynamic allocation)
 *  @param sub_dir Sub directory name (use JO_ROOT_DIR if the file is on the root directory)
 *  @param filename Filename (upper case and shorter as possible like "A.TGA")
 *  @param transparent_color Transparent color or palette index for 8 bits image. Use JO_COLOR_Transparent by default
 *  @warning 8 bits TGA: pass JO_TGA_TRANSPARENT_INDEX(index), the index in the palette of the TGA file + 1, not
 *  the index itself (the first color is 1 not 0); 0 (JO_COLOR_Transparent) adds no transparent color
 *  @warning 8 bits TGA: 255 colors max (index 0 to 254), the index 255 is always transparent
 *  @return t_tga_error_code
 */
t_tga_error_code		jo_tga_loader(jo_img *img, const char * const sub_dir, const char *const filename, const jo_color transparent_color);

/** @brief Load a TGA image (15, 24 or 32 bits) and show it on the background (NBG1) at the top left of the screen
 *  @param sub_dir Sub directory name (use JO_ROOT_DIR if the file is on the root directory)
 *  @param filename Filename (upper case and shorter as possible like "BG.TGA")
 *  @param transparent_color Transparent color. Use JO_COLOR_Transparent by default
 *  @return true if the image is shown, false if it is not loaded (see jo_get_last_error())
 *  @remarks jo_tga_loader() + jo_set_background_sprite() + jo_free_img(): the image is copied to the VRAM of the VDP2,
 *  the memory of the work RAM is freed. For another position, load the image and call jo_set_background_sprite()
 */
bool                    jo_set_background_tga(const char * const sub_dir, const char * const filename, const jo_color transparent_color);

/** @brief Load a 8 bits 255 colors max TGA image
 *  @param img Image (set data to NULL for dynamic allocation)
 *  @param sub_dir Sub directory name (use JO_ROOT_DIR if the file is on the root directory)
 *  @param filename Filename (upper case and shorter as possible like "A.TGA")
 *  @param transparent_color_index_in_palette JO_TGA_TRANSPARENT_INDEX(index in the palette of the TGA file), or 0 for no
 *  transparent color
 *  @warning 8 bits TGA: pass JO_TGA_TRANSPARENT_INDEX(index), the index in the palette of the TGA file + 1, not
 *  the index itself (the first color is 1 not 0); 0 (JO_COLOR_Transparent) adds no transparent color
 *  @warning 8 bits TGA: 255 colors max (index 0 to 254), the index 255 is always transparent
 *  @return t_tga_error_code
 */
t_tga_error_code        jo_tga_8bits_loader(jo_img_8bits *img, const char * const sub_dir, const char * const filename, const int transparent_color_index_in_palette);

/** @brief Load a 8 bits 255 colors max TGA image
 *  @param img Image (set data to NULL for dynamic allocation)
 *  @param stream Raw TGA contents
 *  @param transparent_color_index_in_palette JO_TGA_TRANSPARENT_INDEX(index in the palette of the TGA file), or 0 for no
 *  transparent color
 *  @warning 8 bits TGA: pass JO_TGA_TRANSPARENT_INDEX(index), the index in the palette of the TGA file + 1, not
 *  the index itself (the first color is 1 not 0); 0 (JO_COLOR_Transparent) adds no transparent color
 *  @warning 8 bits TGA: 255 colors max (index 0 to 254), the index 255 is always transparent
 *  @return t_tga_error_code
 */
t_tga_error_code		jo_tga_8bits_loader_from_stream(jo_img_8bits *img, char *stream, const int transparent_color_index_in_palette);

/** @brief Load a tileset TGA image
 *  @param sub_dir Sub directory name (use JO_ROOT_DIR if the file is on the root directory)
 *  @param filename Filename (upper case and shorter as possible like "A.TGA")
 *  @param transparent_color Transparent color or palette index for 8 bits image. Use JO_COLOR_Transparent by default
 *  @param tileset Tileset definition
 *  @param tile_count Number of tile in the entire image
 *  @param output_tiles an array of tile_count * jo_raw_img.
 *  @warning 8 bits TGA: pass JO_TGA_TRANSPARENT_INDEX(index), the index in the palette of the TGA file + 1, not
 *  the index itself (the first color is 1 not 0); 0 (JO_COLOR_Transparent) adds no transparent color
 *  @warning 8 bits TGA: 255 colors max (index 0 to 254), the index 255 is always transparent
 *  @return t_tga_error_code
 */
t_tga_error_code            jo_tga_8bits_tileset_loader(const char * const sub_dir, const char * const filename, const jo_color transparent_color, const jo_tile * const tileset, const unsigned int tile_count, jo_raw_img *output_tiles);

/** @brief Add tileset sprites from a TGA file
 *  @param sub_dir Sub directory name (use JO_ROOT_DIR if the file is on the root directory)
 *  @param filename Filename (upper case and shorter as possible like "A.TGA")
 *  @param transparent_color Transparent color or palette index for 8 bits image. Use JO_COLOR_Transparent by default
 *  @param tileset Tileset definition
 *  @param tile_count Number of tile in the entire image
 *  @warning 8 bits TGA: pass JO_TGA_TRANSPARENT_INDEX(index), the index in the palette of the TGA file + 1, not
 *  the index itself (the first color is 1 not 0); 0 (JO_COLOR_Transparent) adds no transparent color
 *  @warning 8 bits TGA: 255 colors max (index 0 to 254), the index 255 is always transparent
 *  @return Sprite Id of the first image or -1 if failed
 */
int		jo_sprite_add_tga_tileset(const char * const sub_dir, const char * const filename, const jo_color transparent_color, const jo_tile * const tileset, const unsigned int tile_count);

#endif /* !JO_COMPILE_WITH_FS_SUPPORT */

#endif /* !JO_COMPILE_WITH_TGA_SUPPORT */

#ifdef __cplusplus
}
#endif

#endif /* !__JO_TGA_H__ */

/*
** END OF FILE
*/
