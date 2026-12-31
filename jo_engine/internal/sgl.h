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

/** @file internal/sgl.h
 *  @author Johannes Fetz
 *
 *  @brief The VDP2 as the names of the SGL set it (see sgl.c): the internal functions of vdp2.c for them
 *  @warning Not part of the API: only for the source files of the engine (included after jo/vdp2.h)
 *  @bug No known bugs.
 */

#ifndef __JO_INTERNAL_SGL_H__
# define __JO_INTERNAL_SGL_H__

/** @brief Screens of the functions below (Internal usage: the names of the SGL, see sgl.c): 0 to 3: NBG0 to NBG3, 4: RBG0 */
# define JO_VDP2_LAYER_RBG0             (4)
# define JO_VDP2_LAYER_COUNT            (5)

/** @brief Change some bits of a register of the VDP2 (Internal usage): applied like the ones set by the engine
 *  @param address Address of the register
 *  @param mask Bits to change
 *  @param value New value of these bits
 */
void            __jo_vdp2_write_register_bits(const unsigned int address, const unsigned short mask, const unsigned short value);

/** @brief The value of a register of the VDP2 set last (Internal usage, the VDP2 can't be read) */
unsigned short  __jo_vdp2_read_register(const unsigned int address);

/** @brief A screen in cells (Internal usage)
 *  @param layer Screen
 *  @param color 0: 16 colors, 1: 256, 2: 2048, 3: 32768, 4: 16.7 million
 *  @param big true: characters of 2 x 2 cells
 */
void            __jo_vdp2_set_layer_characters(const int layer, const unsigned char color, const bool big);

/** @brief The characters of a screen (Internal usage)
 *  @param cells Their address in the VRAM
 *  @param palette Their palettes: from this one (x 256 colors)
 *  @param pattern Format of the maps: 0x8000 for 1 word, + 0x4000 for 12 bits of character number
 */
void            __jo_vdp2_set_layer_cells(const int layer, const void * const cells, const unsigned char palette, const unsigned short pattern);

/** @brief The size of the planes of a screen (Internal usage): 0: 1 page, 1: 2 x 1 pages, 3: 2 x 2 pages */
void            __jo_vdp2_set_layer_plane_size(const int layer, const unsigned char size);

/** @brief The 4 planes of a normal screen (Internal usage) */
void            __jo_vdp2_set_layer_maps(const int layer, const void * const maps[4]);

/** @brief A screen in bitmap (Internal usage): NBG0, NBG1 or RBG0
 *  @param size Size: 2, + 4 for 512 lines instead of 256, + 8 for 1024 pixels instead of 512
 */
void            __jo_vdp2_set_layer_bitmap(const int layer, const unsigned char color, const unsigned short size, const void * const bitmap);

/** @brief The table of the vertical scroll of the columns of NBG0 and NBG1 (Internal usage), JO_NULL: none */
void            __jo_vdp2_set_column_scroll_table(void * const table, const bool nbg0, const bool nbg1);

/** @brief The line scroll table of NBG0 (0) or NBG1 (1) (Internal usage) */
void            __jo_vdp2_set_layer_line_scroll_table(const int layer, const void * const table);

/** @brief What RBG0 reads in each bank of the VRAM (Internal usage)
 *  @param cells Its characters, or its bitmap
 *  @param bitmap_size Bytes of its bitmap, 0: in cells
 *  @param map Its map
 *  @param depths Its table of coefficients, JO_NULL: none
 */
void            __jo_vdp2_set_rotation_banks(const void * const cells, const unsigned int bitmap_size, const void * const map, const void * const depths);

/** @brief The planes of a rotation parameter (Internal usage)
 *  @param parameter 0: A, 1: B
 */
void            __jo_vdp2_set_rotation_maps(const int parameter, const unsigned short * const pages[16]);

/** @brief The place of the table of the rotation parameters (Internal usage): both without rotation */
void            __jo_vdp2_set_rotation_table(void * const table);

/** @brief A rotation parameter (Internal usage), to change before __jo_vdp2_rotation_changed(). JO_NULL without its table */
jo_vdp2_rotation_parameter  *__jo_vdp2_rotation(const int parameter);
void            __jo_vdp2_rotation_changed(void);

/** @brief Fill a table of coefficients of 128 KB for the perspective of RBG0 (Internal usage) */
void            __jo_vdp2_fill_depth_table(void * const table);

/** @brief The table of coefficients of a rotation parameter (Internal usage)
 *  @param mode Bits of KTCTL
 */
void            __jo_vdp2_set_depth_table(const int parameter, const void * const table, const unsigned char mode);

/** @brief Invert the axes of a matrix of the 3D (Internal usage)
 *  @return false if it has no inverse
 */
bool            __jo_vdp2_invert_axes(const jo_fixed * const matrix, jo_fixed inverse[3][3]);

#endif /* !__JO_INTERNAL_SGL_H__ */

/*
** END OF FILE
*/
