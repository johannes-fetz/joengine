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
/** @file internal/vdp2.h
 *  @author Johannes Fetz
 *
 *  @brief VDP2: internal functions of the engine (see jo/vdp2.h)
 *  @warning Not part of the API: only for the source files of the engine (included after jo/vdp2.h). The games
 *  include jo/jo.h, which doesn't include this file
 *  @bug No known bugs.
 */

#ifndef __JO_INTERNAL_VDP2_H__
# define __JO_INTERNAL_VDP2_H__

/** @brief Fill a rectangle in the NBG1 bitmap (Internal usage)
 *  @param x Horizontal position in the bitmap (wrapped around JO_VDP2_WIDTH)
 *  @param y Vertical position in the bitmap (wrapped around JO_VDP2_HEIGHT)
 *  @param width Rectangle width
 *  @param height Rectangle height
 *  @param color Fill color
 *  @remarks The rectangle wraps around the borders of the bitmap like the NBG1 scroll
 */
void    __jo_vdp2_nbg1_bitmap_fill(const int x, const int y, int width, int height, const jo_color color);

/** @brief Copy a part of an image in the NBG1 bitmap (Internal usage)
 *  @param img Image
 *  @param src_x Horizontal position of the part in the image
 *  @param src_y Vertical position of the part in the image
 *  @param width Part width (must be inside the image)
 *  @param height Part height (must be inside the image)
 *  @param x Horizontal position in the bitmap (wrapped around JO_VDP2_WIDTH)
 *  @param y Vertical position in the bitmap (wrapped around JO_VDP2_HEIGHT)
 *  @remarks The part wraps around the borders of the bitmap like the NBG1 scroll
 */
void    __jo_vdp2_nbg1_bitmap_blit(const jo_img * const img, const int src_x, const int src_y, int width, int height, const int x, const int y);

/** @brief End of a frame of the game (Internal usage, called by __jo_core_synch() before __jo_vdp1_end_frame()): the
 *  registers set by the frame (scroll, zoom, color offsets, screens displayed with their VRAM cycles, windows) and the
 *  rotation parameters are kept with its number (__jo_vdp1_frame_tag()) and applied at the VBLANK where the VDP1 displays
 *  its image (see __jo_vdp1_displayed_frame_changed())
 */
void            __jo_vdp2_end_frame(void);

/** @brief Lines of a frame of the television: 313 in PAL, 263 in NTSC (Internal usage) */
int             __jo_vdp2_frame_lines(void);

/** @brief The line of the VBLANK (Internal usage)
 *  @return 0 out of it. The read of EXTEN keeps it in VCNT, unless it is kept by a light gun: the first one then
 */
int             __jo_vdp2_vblank_line(void);

/** @brief Is this place of the VRAM quick to write in the VBLANK only? RBG0 reads a bank of the same half (A0 and A1, B0 and B1) at each dot: on a
 *  console, the SCU DMA copies about 28 KB in a whole display, and the CPUs wait (128 KB: 17.4 ms, 2.6 ms in the VBLANK) (Internal usage)
 *  @param address Address
 */
bool            __jo_vdp2_is_vblank_needed(const void * const address);

/** @brief Number of the last frame whose VDP2 state was applied (Internal usage, the test ROM)
 *  @return Frame number (see __jo_vdp1_frame_tag())
 */
unsigned int    __jo_vdp2_applied_frame_tag(void);

/** @brief Set the priority of a screen (Internal usage, see jo_core_set_screens_order())
 *  @param screen Screen (JO_SPRITE_SCREEN: the 8 priority registers of the sprites)
 *  @param priority 0 (hidden) to 7
 */
void            __jo_vdp2_set_priority(const jo_scroll_screen screen, const unsigned short priority);

/** @brief Highest priority of a screen (0: hidden) */
# define JO_VDP2_MAX_PRIORITY       (7)

/** @brief Priority of a screen (Internal usage)
 *  @param screen Screen (JO_SPRITE_SCREEN: the priority register 0 of the sprites)
 *  @return 0 (hidden) to JO_VDP2_MAX_PRIORITY
 */
unsigned short  __jo_vdp2_get_priority(const jo_scroll_screen screen);

/** @brief Number of priority registers of the sprites (PRISA to PRISD) */
# define JO_VDP2_SPRITE_PRIORITY_REGISTERS  (4)

/** @brief Copy the priority registers of the sprites (Internal usage)
 *  @param registers JO_VDP2_SPRITE_PRIORITY_REGISTERS values
 */
void            __jo_vdp2_get_sprite_priorities(unsigned short * const registers);

/** @brief Restore the priority registers of the sprites copied by __jo_vdp2_get_sprite_priorities() (Internal usage)
 *  @param registers JO_VDP2_SPRITE_PRIORITY_REGISTERS values
 */
void            __jo_vdp2_set_sprite_priorities(const unsigned short * const registers);

/** @brief Set NBG0 or NBG1 as a bitmap of 32768 colors (512 x 256), transparent, displayed (Internal usage: the
 *  transparency layer, see jo/transparency.h)
 *  @param screen JO_NBG0_SCREEN or JO_NBG1_SCREEN
 *  @param rows Rows used (the next ones are not displayed: the memory after them can hold other blocks)
 *  @return The bitmap in the VRAM (the start of a bank: NBG1 its bitmap at the start of A0 if it is free, else the
 *  first bank free after the blocks allocated, A1 or B0), JO_NULL if the screen shows an image or if no bank is free
 *  @remarks NBG0 with the text of jo_printf(): the text is hidden until __jo_vdp2_free_rgb_bitmap()
 */
void            *__jo_vdp2_set_rgb_bitmap(const jo_scroll_screen screen, const unsigned int rows);

/** @brief Screens that take the color offset of the sprites (Internal usage): a screen that shows the image of the VDP1
 *  mixed with the sprites (the transparency layer, see jo/transparency.h). The VDP2 applies the color offset of the top
 *  screen to the mix: without it, a tint of the sprites (jo_effect_tint(), jo_set_screen_color_filter_b()) was lost
 *  under every pixel of the layer (the 3D under a halo 52 levels too bright at night: pink trails, light squares)
 *  @param screens The screens (0: none); the previous ones take the offset A again
 *  @remarks Copies the color offset of the sprites now, then each color filter set on the sprites is set on them too
 */
void            __jo_vdp2_set_sprite_followers(const jo_scroll_screen screens);

/** @brief Give back a bitmap of __jo_vdp2_set_rgb_bitmap() (Internal usage): NBG0 shows the text of jo_printf() again
 *  (empty); the bitmap of NBG1 in A0 stays (the drawing functions of NBG1 use it)
 *  @param screen JO_NBG0_SCREEN or JO_NBG1_SCREEN
 *  @param bitmap The bitmap (JO_NULL: nothing)
 */
void            __jo_vdp2_free_rgb_bitmap(const jo_scroll_screen screen, void * const bitmap);

/** @brief An address in the NBG1 bitmap kept by a module (mode 7, software renderer): the same place in the bitmap drawn
 *  (Internal usage, see jo_vdp2_enable_nbg1_double_buffer())
 *  @param p Address (in a bitmap of the double buffer, or elsewhere)
 *  @return The address in the hidden bitmap, p if it is not in a bitmap of the double buffer
 */
void            *__jo_vdp2_nbg1_draw_address(void * const p);

/** @brief Write colors in the color RAM (Internal usage, see jo_palette_set_colors()): in a frame of jo_core_run(), at the
 *  VBLANK where the VDP1 displays its image, else at once
 *  @param index First color in the color RAM (0 to 2047)
 *  @param colors Colors
 *  @param count Colors count
 */
void            __jo_vdp2_set_colors(const unsigned int index, const jo_color * const colors, const int count);

/** @brief The 8 lines of a character of the font of jo_printf() (8 x 8 pixels: a bit for each one)
 *  @param c Character (0 to 127)
 */
const unsigned char *__jo_vdp2_get_printf_glyph(const char c);

/** @brief A scroll screen in cells of 256 or 16 colors for a tile map (Internal usage, see jo_tilemap_show_layer()): its
 *  cells and its map (64 x 64 entries of 1 word, character numbers of 12 bits) in the VRAM, the screen displayed
 *  @param screen JO_NBG1_SCREEN, JO_NBG2_SCREEN or JO_NBG3_SCREEN (NBG1: its bitmap freed), JO_NBG0_SCREEN without the text
 *  of jo_printf() (JO_COMPILE_WITH_PRINTF_MODULE = 0)
 *  @param cell_size Size of the cells (bytes)
 *  @param palette_16_colors -1: cells of 256 colors, else cells of 16 colors whose 16 palettes are the palette of 256
 *  colors of this id (the 4 bits of palette of a pattern name: one of them)
 *  @param cell The cells (VRAM)
 *  @param map The map (VRAM)
 *  @return false if the screen is not one of them or if the VRAM is full
 */
bool            __jo_vdp2_set_tile_screen(const jo_scroll_screen screen, const unsigned int cell_size,
                                          const int palette_16_colors, unsigned char ** const cell,
                                          unsigned short ** const map);

/** @brief Hide a scroll screen in tiles and free its cells and its map in the VRAM (Internal usage, see
 *  jo_tilemap_hide_layer())
 *  @param screen JO_NBG0_SCREEN (without jo_printf()) to JO_NBG3_SCREEN
 */
void            __jo_vdp2_free_tile_screen(const jo_scroll_screen screen);

/** @brief Write the registers and the rotation parameters changed since the VBLANK started (Internal usage: at the end of
 *  a VBLANK callback, else they wait for the next VBLANK) */
void            __jo_vdp2_commit_in_vblank(void);

/** @brief RBG0 displayed without picture (only its rotation parameters are read, for the frame buffer of the VDP1): it reads
 *  no bank of the VRAM, the other screens keep all their accesses (Internal usage)
 *  @param released true: no bank, false: the banks before
 */
void            __jo_vdp2_release_rotation_banks(const bool released);

#endif /* !__JO_INTERNAL_VDP2_H__ */

/*
** END OF FILE
*/
