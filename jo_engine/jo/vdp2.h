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
/** @file vdp2.h
 *  @author Johannes Fetz
 *
 *  @brief Jo Engine VDP2 definition and tools
 *  @bug No known bugs.
 */

 /*
    ▲ IMPORTANT NOTE ABOUT VDP2 USAGE (extract from ST-058-R2-060194.pdf p61):
    Depending on the color count of NBG0 and NBG1, the scroll screen that cannot be displayed will appear.

    - When NBG0 is set as 2048 or 32768 colors, NBG2 can not longer be displayed.
    - When NBG0 is set at 16,770,000 colors, NBG1 to NBG3 can not longer be displayed.
    - When NBG1 is set at 2048 or 32768 colors, NBG3 can longer be displayed.
 */

#ifndef __JO_VDP2_H__
# define __JO_VDP2_H__

#ifdef __cplusplus
extern "C" {
#endif

/** @brief sprintf prototypes
 *  @param str String
 *  @param format Format string
 *  @param ... Arguments
 *  @return If successful, the total number of characters written is returned excluding the null-character appended at the end of the string, otherwise a negative number is returned in case of failure.
 */
int				sprintf(char* str, const char* format, ...);

/** @brief Internal sprintf buffer
 *  @warning MC Hammer: don't touch this
 */
extern char		        __jo_sprintf_buf[JO_PRINTF_BUF_SIZE];

/** @brief Set displayed screens
 *  @param scroll_screen_flags Scroll screens (You can pass multiple value using pipe(|). Example: JO_NBG1_SCREEN|JO_NBG2_SCREEN)
 *  @remarks Called by a callback of jo_core_run(): applied when the VDP1 displays the image of the frame, with the VRAM
 *  cycle patterns (a screen hidden or shown with the sprites of its frame); before jo_core_run() or in a VBLANK callback:
 *  at the next VBLANK. The functions that show their screen when they set it (jo_vdp2_set_nbg1_8bits_bitmap()...) too.
 *  What is written in the VRAM of a screen (its image, its map) is at once: load a screen hidden by an earlier frame
 */
void            jo_set_displayed_screens(const jo_scroll_screen scroll_screen_flags);

/** @brief The scroll screens displayed (see jo_set_displayed_screens()): one of them hidden,
 *  jo_set_displayed_screens(jo_get_displayed_screens() & ~JO_NBG2_SCREEN)
 *  @return Screens
 */
jo_scroll_screen    jo_get_displayed_screens(void);

/** @brief Set default background color
 *  @param background_color Color
 */
void            jo_set_default_background_color(const jo_color background_color);

/** @brief Set a color for each line of the back screen (visible where no scroll screen is displayed)
 *  @param colors JO_TV_HEIGHT colors (the first one is the top of the screen; the lines after them, on a screen of more
 *         lines (see jo_core_set_screen_resolution()), take the last one)
 *  @remarks Useful for a sky gradient. The colors are copied: the function can be called every frame.
 *  @remarks jo_set_default_background_color() goes back to a single color
 */
void            jo_set_background_line_colors(const jo_color * const colors);

/** @brief Set the color of the border (the area of the TV outside the display area)
 *  @param enabled true: the border takes the background color, false: black border (default)
 *  @remarks Can be called at any time, the change is applied at the next VBLANK
 */
void            jo_vdp2_set_border_uses_background_color(const bool enabled);

/*
███╗   ██╗██████╗  ██████╗ ██████╗     ██╗██████╗     ███████╗ ██████╗ ███╗   ██╗████████╗
████╗  ██║██╔══██╗██╔════╝ ╚════██╗   ██╔╝╚════██╗    ██╔════╝██╔═══██╗████╗  ██║╚══██╔══╝
██╔██╗ ██║██████╔╝██║  ███╗ █████╔╝  ██╔╝  █████╔╝    █████╗  ██║   ██║██╔██╗ ██║   ██║
██║╚██╗██║██╔══██╗██║   ██║██╔═══╝  ██╔╝   ╚═══██╗    ██╔══╝  ██║   ██║██║╚██╗██║   ██║
██║ ╚████║██████╔╝╚██████╔╝███████╗██╔╝   ██████╔╝    ██║     ╚██████╔╝██║ ╚████║   ██║
╚═╝  ╚═══╝╚═════╝  ╚═════╝ ╚══════╝╚═╝    ╚═════╝     ╚═╝      ╚═════╝ ╚═╝  ╚═══╝   ╚═╝
*/

#ifndef JO_COMPILE_WITH_PRINTF_SUPPORT

/** @brief NBG2 Print implementation
 *  @param x Horizontal position from top left screen corner
 *  @param y Vertical position from top left screen corner
 *  @param str String
 */
void    jo_nbg2_print(int x, int y, char * str);

/** @brief NBG2 printf implementation (jo_set_nbg2_8bits_font must be called before)
 *  @param X Horizontal position from top left screen corner
 *  @param Y Vertical position from top left screen corner
 *  @param ... Arguments
 */
# define jo_nbg2_printf(X, Y, ...)		do {jo_snprintf(__jo_sprintf_buf, JO_PRINTF_BUF_SIZE, __VA_ARGS__); jo_nbg2_print(X, Y, __jo_sprintf_buf); } while(0)

/** @brief Set 8 bits NBG2 font image
 *  @param img 8 bits 255 colors max image. (height must be a multiple of 8). Width must be 8.
 *  @param mapping Image pattern : " 0123456789ABCDEFGH...". The first character must be an empty space.
 *  @param palette_id palette id from TGA (see also jo_palette)
 *  @param vertical_flip Flip image vertically
 *  @param enabled Display NBG2 now
 *  @warning Image need to be clockwised rotated (right) because of an optimisation
 */
void    jo_vdp2_set_nbg2_8bits_font(jo_img_8bits *img, char *mapping, int palette_id, bool vertical_flip, bool enabled);

/** @brief Clear NBG2
 */
void    jo_nbg2_clear(void);

/** @brief NBG3 Print implementation
 *  @param x Horizontal position from top left screen corner
 *  @param y Vertical position from top left screen corner
 *  @param str String
 */
void    jo_nbg3_print(int x, int y, char * str);

/** @brief NBG3 printf implementation (jo_set_nbg3_8bits_font must be called before)
 *  @param X Horizontal position from top left screen corner
 *  @param Y Vertical position from top left screen corner
 *  @param ... Arguments
 */
# define jo_nbg3_printf(X, Y, ...)		do {jo_snprintf(__jo_sprintf_buf, JO_PRINTF_BUF_SIZE, __VA_ARGS__); jo_nbg3_print(X, Y, __jo_sprintf_buf); } while(0)

/** @brief Set 8 bits NBG3 font image
 *  @param img 8 bits 255 colors max image. (height must be a multiple of 8). Width must be 8
 *  @param mapping Image pattern : "0123456789ABCDEFGH...". The first character must be an empty space.
 *  @param palette_id palette id from TGA (see also jo_palette)
 *  @param vertical_flip Flip image vertically
 *  @param enabled Display NBG2 now
 *  @warning Image need to be clockwised rotated (right) because of an optimisation
 */
void    jo_vdp2_set_nbg3_8bits_font(jo_img_8bits *img, char *mapping, int palette_id, bool vertical_flip, bool enabled);

/** @brief Clear NBG3
 */
void    jo_nbg3_clear(void);

#endif

/*
██████╗ ██████╗  █████╗ ██╗    ██╗    ██╗███╗   ███╗ █████╗  ██████╗ ███████╗
██╔══██╗██╔══██╗██╔══██╗██║    ██║    ██║████╗ ████║██╔══██╗██╔════╝ ██╔════╝
██║  ██║██████╔╝███████║██║ █╗ ██║    ██║██╔████╔██║███████║██║  ███╗█████╗
██║  ██║██╔══██╗██╔══██║██║███╗██║    ██║██║╚██╔╝██║██╔══██║██║   ██║██╔══╝
██████╔╝██║  ██║██║  ██║╚███╔███╔╝    ██║██║ ╚═╝ ██║██║  ██║╚██████╔╝███████╗
╚═════╝ ╚═╝  ╚═╝╚═╝  ╚═╝ ╚══╝╚══╝     ╚═╝╚═╝     ╚═╝╚═╝  ╚═╝ ╚═════╝ ╚══════╝

*/

/** @brief Add 8 bits NBG1 image
 *  @param img 8 bits 255 colors max image. (Width AND height must be a multiple of 8)
 *  @param palette_id palette id from TGA (see also jo_palette)
 *  @param vertical_flip Flip image vertically
 *  @warning Image need to be clockwised rotated (right) because of an optimisation
 */
void    jo_vdp2_set_nbg1_8bits_image(jo_img_8bits *img, int palette_id, bool vertical_flip);

/** @brief Add 8 bits NBG1 image, repeated or not
 *  @param img 8 bits 255 colors max image. (Width AND height must be a multiple of 8, 512 x 512 at most)
 *  @param palette_id palette id from TGA (see also jo_palette)
 *  @param vertical_flip Flip image vertically
 *  @param repeat true: the image is repeated in the 512 x 512 pixels of the screen; false: transparent out of the image
 *  (shows an empty cell of the image there: repeated when the image has no 8 x 8 transparent cell)
 *  @warning Image need to be clockwised rotated (right) because of an optimisation
 */
void    jo_vdp2_set_nbg1_8bits_image_repeat(jo_img_8bits *img, int palette_id, bool vertical_flip, bool repeat);

#ifndef JO_COMPILE_WITH_PRINTF_SUPPORT
/** @brief Set 8 bits NBG0 image
 *  @param img 8 bits 255 colors max image. (Width AND height must be a multiple of 8)
 *  @param palette_id palette id from TGA (see also jo_palette)
 *  @param vertical_flip Flip image vertically
 *  @param enabled Display NBG0 now
 *  @warning Image need to be clockwised rotated (right) because of an optimisation
 */
void    jo_vdp2_set_nbg0_8bits_image(jo_img_8bits *img, int palette_id, bool vertical_flip, bool enabled);
#endif

/** @brief Set 8 bits NBG2 image
 *  @param img 8 bits 255 colors max image. (Width AND height must be a multiple of 8)
 *  @param palette_id palette id from TGA (see also jo_palette)
 *  @param vertical_flip Flip image vertically
 *  @param enabled Display NBG2 now
 *  @warning Image need to be clockwised rotated (right) because of an optimisation
 *  @remarks The image (its width x its height bytes) and its map (8 KB) go in the VRAM bank B1, with the text of
 *  jo_printf(); in B0 when B1 is full (NBG2 and NBG3 with images of 256 x 256: 64 KB each), the map with the image (a
 *  screen reads its map and its image in the access slots of their banks)
 */
void    jo_vdp2_set_nbg2_8bits_image(jo_img_8bits *img, int palette_id, bool vertical_flip, bool enabled);

/** @brief Set 8 bits NBG3 image
 *  @param img 8 bits 255 colors max image. (Width AND height must be a multiple of 8)
 *  @param palette_id palette id from TGA (see also jo_palette)
 *  @param vertical_flip Flip image vertically
 *  @param enabled Display NBG3 now
 *  @warning Image need to be clockwised rotated (right) because of an optimisation
 *  @remarks The image (its width x its height bytes) and its map (8 KB) go in the VRAM bank B1, with the text of
 *  jo_printf(); in B0 when B1 is full (NBG2 and NBG3 with images of 256 x 256: 64 KB each), the map with the image (a
 *  screen reads its map and its image in the access slots of their banks)
 */
void    jo_vdp2_set_nbg3_8bits_image(jo_img_8bits *img, int palette_id, bool vertical_flip, bool enabled);

/** @brief The NBG1 bitmap in 256 colors at the resolution of the screen (one pixel of the bitmap = one pixel of the screen,
 *  not zoomed): 1024 x 256 pixels, 512 x 512 pixels in the 448 to 512 lines modes (in 640 x 480 and 704 x 480: one pixel
 *  of the bitmap = 2 pixels of the screen horizontally)
 *  @param palette_id Palette (jo_create_palette(): from 0 to 7)
 *  @return false if the bitmap can't be allocated (the bank A0 is used)
 *  @remarks Its memory is the memory of the 32768 colors bitmap: jo_vdp2_set_nbg1_16bits_bitmap() (and the images drawn in
 *  32768 colors: jo_vdp2_set_nbg1_image()...) set the 32768 colors bitmap again. A change of the screen mode changes its
 *  size: draw it again
 *  @remarks NBG1 is displayed by the call: to fill it behind a loading screen, hide it again (jo_set_displayed_screens())
 *  @warning The last 2 pixels of the bitmap hold the color of the back screen
 */
bool    jo_vdp2_set_nbg1_8bits_bitmap(const int palette_id);

/** @brief The NBG1 bitmap in 32768 colors again (see jo_vdp2_set_nbg1_8bits_bitmap()): draw it again */
void    jo_vdp2_set_nbg1_16bits_bitmap(void);

/** @brief Width of the 256 colors NBG1 bitmap (see jo_vdp2_set_nbg1_8bits_bitmap())
 *  @return 1024 or 512 pixels
 */
int     jo_vdp2_get_nbg1_8bits_bitmap_width(void);

/** @brief Height of the 256 colors NBG1 bitmap (see jo_vdp2_set_nbg1_8bits_bitmap())
 *  @return 256 or 512 pixels
 */
int     jo_vdp2_get_nbg1_8bits_bitmap_height(void);

/** @brief Fill the 256 colors NBG1 bitmap (see jo_vdp2_set_nbg1_8bits_bitmap())
 *  @param index Color index (0 = transparent)
 */
void    jo_vdp2_clear_bitmap_nbg1_8bits(const unsigned char index);

/** @brief Put a pixel in the 256 colors NBG1 bitmap (see jo_vdp2_set_nbg1_8bits_bitmap())
 *  @param x Horizontal position
 *  @param y Vertical position
 *  @param index Color index (0 = transparent)
 */
void    jo_vdp2_put_pixel_bitmap_nbg1_8bits(const int x, const int y, const unsigned char index);

/** @brief Copy an image in the 256 colors NBG1 bitmap (see jo_vdp2_set_nbg1_8bits_bitmap())
 *  @param img 8 bits image (cut at the borders of the bitmap)
 *  @param x Horizontal position
 *  @param y Vertical position
 */
void    jo_vdp2_draw_bitmap_nbg1_8bits_image(const jo_img_8bits * const img, const int x, const int y);

/** @brief Draw a line in the 256 colors NBG1 bitmap (see jo_vdp2_set_nbg1_8bits_bitmap())
 *  @param x0 Horizontal position of its beginning
 *  @param y0 Vertical position of its beginning
 *  @param x1 Horizontal position of its end (drawn too)
 *  @param y1 Vertical position of its end
 *  @param index Color index (0 = transparent)
 *  @remarks The pixels outside the bitmap are not drawn
 */
void    jo_vdp2_draw_bitmap_nbg1_8bits_line(const int x0, const int y0, const int x1, const int y1, const unsigned char index);

/** @brief Fill a rectangle of the 256 colors NBG1 bitmap (a gauge, a panel; see jo_vdp2_set_nbg1_8bits_bitmap())
 *  @param x Left
 *  @param y Top
 *  @param width Width (pixels)
 *  @param height Height (pixels)
 *  @param index Color index (0 = transparent)
 *  @remarks The pixels outside the bitmap are not drawn. 4 pixels in each write: far faster than pixel by pixel
 */
void    jo_vdp2_fill_bitmap_nbg1_8bits_rect(const int x, const int y, const int width, const int height, const unsigned char index);

/** @brief Draw the outline of a rectangle in the 256 colors NBG1 bitmap (see jo_vdp2_fill_bitmap_nbg1_8bits_rect())
 *  @param x Left
 *  @param y Top
 *  @param width Width (pixels, its 2 sides in it)
 *  @param height Height (pixels, its 2 sides in it)
 *  @param index Color index (0 = transparent)
 */
void    jo_vdp2_draw_bitmap_nbg1_8bits_rect(const int x, const int y, const int width, const int height, const unsigned char index);

/** @brief Draw a circle in the 256 colors NBG1 bitmap (a radar, a sight; see jo_vdp2_set_nbg1_8bits_bitmap())
 *  @param x Horizontal position of its center
 *  @param y Vertical position of its center
 *  @param radius Radius (pixels, 0: a dot)
 *  @param index Color index (0 = transparent)
 *  @remarks The pixels outside the bitmap are not drawn
 */
void    jo_vdp2_draw_bitmap_nbg1_8bits_circle(const int x, const int y, const int radius, const unsigned char index);

/** @brief Fill a disc of the 256 colors NBG1 bitmap (see jo_vdp2_draw_bitmap_nbg1_8bits_circle(): the circle is its edge)
 *  @param x Horizontal position of its center
 *  @param y Vertical position of its center
 *  @param radius Radius (pixels, 0: a dot)
 *  @param index Color index (0 = transparent)
 */
void    jo_vdp2_fill_bitmap_nbg1_8bits_circle(const int x, const int y, const int radius, const unsigned char index);

/** @brief Set NBG1 bitmap image
 *  @param img Pointer to an image struct
 *  @param left Left location
 *  @param top Top location
 */
void	jo_vdp2_set_nbg1_image(const jo_img * const img, short left, short top);

/** @brief The NBG1 bitmap is in the VRAM (Internal usage, see __jo_vdp2_reserve_nbg1_bitmap()) */
extern bool __jo_vdp2_nbg1_bitmap_reserved;

/** @brief The NBG1 bitmap drawn (Internal usage: the hidden one with jo_vdp2_enable_nbg1_double_buffer()) */
extern jo_color *__jo_vdp2_nbg1_bitmap;

/** @brief The bitmap of jo_vdp2_swap_nbg1_bitmap() is not displayed yet (Internal usage) */
extern volatile bool __jo_vdp2_nbg1_swapping;

/** @brief Wait until the bitmap of jo_vdp2_swap_nbg1_bitmap() is displayed, before a drawing in NBG1 (Internal usage)
 *  @return false if it can't be waited: in the frame of the swap, or in an interrupt handler
 */
bool    __jo_vdp2_wait_nbg1_swap(void);

/** @brief Allocate and display the NBG1 bitmap at its first use (Internal usage)
 *  @return false if it can't be at the start of the bank A0 (the bank is used by other screens: line scroll tables, cells
 *  of NBG1 or RBG0). The drawing functions of the bitmap call it
 *  @remarks The bitmap takes 256 KB of the VDP2 VRAM (the banks A0 and A1): a program that never draws in it doesn't
 *  allocate it. JO_COMPATIBILITY_NBG1_BITMAP_AT_INIT = 1 in the makefile: allocated and displayed by jo_core_init() (the
 *  old behavior)
 */
bool    __jo_vdp2_reserve_nbg1_bitmap(void);

/** @brief Clear NBG1 bitmap
 *  @param color Clear color
 */
void    jo_vdp2_clear_bitmap_nbg1(const jo_color color);

/** @brief Double buffer of the NBG1 bitmap: the drawing functions of NBG1 draw in a hidden bitmap, displayed by
 *  jo_vdp2_swap_nbg1_bitmap() with the sprites of the same frame (a new background without tearing, in the same field
 *  as the sprites)
 *  @return false if the second bitmap can't be allocated: the banks B0 and B1 (256 KB) must be free
 *  @remarks The 2 bitmaps take the whole VRAM of the VDP2: no jo_printf() (JO_COMPILE_WITH_PRINTF_MODULE = 0 in the
 *  makefile), no other scroll screen, no table of line scroll or of line colors
 *  @remarks All the drawing functions of NBG1 (16 and 8 bits, images, maps, mode 7, software renderer) draw in the hidden
 *  bitmap. It is transparent at the start, then it holds the image displayed before the last swap: draw it again whole,
 *  or what changed in the 2 last images
 */
bool    jo_vdp2_enable_nbg1_double_buffer(void);

/** @brief Display the hidden NBG1 bitmap (see jo_vdp2_enable_nbg1_double_buffer()), the next drawings are in the other one
 *  @remarks In a callback of jo_core_run(): displayed with the sprites of this frame (1 or 2 frames later, the VDP1 draws
 *  them). A drawing in NBG1 in a next frame waits until then (see jo_vdp2_nbg1_swap_pending()). Out of jo_core_run(): at
 *  the next VBLANK
 *  @warning No drawing in NBG1 after the swap in the same frame: it would be in the bitmap still displayed
 */
void    jo_vdp2_swap_nbg1_bitmap(void);

/** @brief The bitmap of the last jo_vdp2_swap_nbg1_bitmap() is not displayed yet
 *  @return true: a drawing in NBG1 would wait for it
 */
bool    jo_vdp2_nbg1_swap_pending(void);

/** @brief The VBLANK when the bitmap of the last jo_vdp2_swap_nbg1_bitmap() was displayed
 *  @return Value of jo_core_get_vblank_count() at that VBLANK (check jo_vdp2_nbg1_swap_pending() first)
 *  @remarks Useful to count the time a new screen of the game was really shown
 */
unsigned int    jo_vdp2_get_nbg1_swap_vblank(void);

/** @brief One NBG1 bitmap again (see jo_vdp2_enable_nbg1_double_buffer()): the banks B0 and B1 are free
 *  @remarks The image displayed stays
 */
void    jo_vdp2_disable_nbg1_double_buffer(void);

/*
███╗   ███╗ ██████╗ ██╗   ██╗███████╗       ██╗       ███████╗ ██████╗  ██████╗ ███╗   ███╗
████╗ ████║██╔═══██╗██║   ██║██╔════╝       ██║       ╚══███╔╝██╔═══██╗██╔═══██╗████╗ ████║
██╔████╔██║██║   ██║██║   ██║█████╗      ████████╗      ███╔╝ ██║   ██║██║   ██║██╔████╔██║
██║╚██╔╝██║██║   ██║╚██╗ ██╔╝██╔══╝      ██╔═██╔═╝     ███╔╝  ██║   ██║██║   ██║██║╚██╔╝██║
██║ ╚═╝ ██║╚██████╔╝ ╚████╔╝ ███████╗    ██████║      ███████╗╚██████╔╝╚██████╔╝██║ ╚═╝ ██║
╚═╝     ╚═╝ ╚═════╝   ╚═══╝  ╚══════╝    ╚═════╝      ╚══════╝ ╚═════╝  ╚═════╝ ╚═╝     ╚═╝

*/

/** @brief Move NBG1 (scrolling)
 *  @param x horizontal location
 *  @param y vertical location
 *  @remarks Called by a callback of jo_core_run(): applied when the VDP1 displays the image of the frame (in step with
 *  the sprites and the 3D of the frame); before jo_core_run() or in a VBLANK callback: at the next VBLANK
 */
void	jo_vdp2_move_nbg1(const int x, const int y);

/** @brief Move NBG2 (scrolling by whole pixels: NBG2 and NBG3 have no fraction and no zoom)
 *  @param x Horizontal scroll (pixels)
 *  @param y Vertical scroll (lines)
 *  @remarks The image of jo_vdp2_set_nbg2_8bits_image() is repeated on the 512 x 512 pixels of the screen, and the screen
 *  wraps: a tileable image of 256 x 256 scrolls without end (snow, rain, clouds)
 */
void    jo_vdp2_move_nbg2(const int x, const int y);

/** @brief Move NBG3 (see jo_vdp2_move_nbg2())
 *  @param x Horizontal scroll (pixels)
 *  @param y Vertical scroll (lines)
 */
void    jo_vdp2_move_nbg3(const int x, const int y);

/** @brief Scroll NBG1 with a fraction of pixel (fixed point: 8 bits of fraction are used)
 *  @param x Horizontal scroll (pixels of NBG1)
 *  @param y Vertical scroll
 */
void    jo_vdp2_move_nbg1_fixed(const jo_fixed x, const jo_fixed y);

/** @brief Zoom NBG1 width and height independently
 *  @param width_factor Width zoom factor
 *  @param height_factor Height zoom factor
 *  @remarks Called by a callback of jo_core_run(): applied when the VDP1 displays the image of the frame (in step with
 *  the sprites and the 3D of the frame); before jo_core_run() or in a VBLANK callback: at the next VBLANK
 */
void	jo_vdp2_zoom_nbg1f(const float width_factor, const float height_factor);

/** @brief Zoom NBG1 (fixed point: without the float functions of libgcc)
 *  @param width_factor Coordinate increment (horizontal): JO_FIXED_1 normal, JO_FIXED_1 / 2 twice bigger (8 bits of
 *  fraction are used)
 *  @param height_factor Coordinate increment (vertical)
 *  @remarks Called by a callback of jo_core_run(): applied when the VDP1 displays the image of the frame (in step with
 *  the sprites and the 3D of the frame); before jo_core_run() or in a VBLANK callback: at the next VBLANK
 */
void    jo_vdp2_zoom_nbg1_fixed(const jo_fixed width_factor, const jo_fixed height_factor);

/** @brief Zoom NBG1
 *  @param factor Zoom factor
 */
static  __jo_force_inline void	jo_vdp2_zoom_nbg1(const float factor)
{
    jo_vdp2_zoom_nbg1f(factor, factor);
}

/** @brief Move NBG0 (scrolling)
 *  @param x horizontal location
 *  @param y vertical location
 *  @remarks Called by a callback of jo_core_run(): applied when the VDP1 displays the image of the frame (in step with
 *  the sprites and the 3D of the frame); before jo_core_run() or in a VBLANK callback: at the next VBLANK
 */
void	jo_vdp2_move_nbg0(const int x, const int y);

/** @brief Zoom NBG0 width and height independently
 *  @param width_factor Width zoom factor
 *  @param height_factor Height zoom factor
 *  @remarks Called by a callback of jo_core_run(): applied when the VDP1 displays the image of the frame (in step with
 *  the sprites and the 3D of the frame); before jo_core_run() or in a VBLANK callback: at the next VBLANK
 */
void	jo_vdp2_zoom_nbg0f(const float width_factor, const float height_factor);

/** @brief Zoom NBG0 (fixed point: without the float functions of libgcc)
 *  @param width_factor Coordinate increment (horizontal): JO_FIXED_1 normal, JO_FIXED_1 / 2 twice bigger (8 bits of
 *  fraction are used)
 *  @param height_factor Coordinate increment (vertical)
 *  @remarks Called by a callback of jo_core_run(): applied when the VDP1 displays the image of the frame (in step with
 *  the sprites and the 3D of the frame); before jo_core_run() or in a VBLANK callback: at the next VBLANK
 */
void    jo_vdp2_zoom_nbg0_fixed(const jo_fixed width_factor, const jo_fixed height_factor);

/** @brief Scroll NBG0 with a fraction of pixel (fixed point: 8 bits of fraction are used)
 *  @param x Horizontal scroll (pixels of NBG0)
 *  @param y Vertical scroll
 */
void    jo_vdp2_move_nbg0_fixed(const jo_fixed x, const jo_fixed y);

/** @brief Zoom NBG0
 *  @param factor Zoom factor
 */
static  __jo_force_inline void	jo_vdp2_zoom_nbg0(const float factor)
{
    jo_vdp2_zoom_nbg0f(factor, factor);
}

/*
██████╗  █████╗ ███████╗██╗ ██████╗    ██████╗ ██████╗  █████╗ ██╗    ██╗██╗███╗   ██╗ ██████╗
██╔══██╗██╔══██╗██╔════╝██║██╔════╝    ██╔══██╗██╔══██╗██╔══██╗██║    ██║██║████╗  ██║██╔════╝
██████╔╝███████║███████╗██║██║         ██║  ██║██████╔╝███████║██║ █╗ ██║██║██╔██╗ ██║██║  ███╗
██╔══██╗██╔══██║╚════██║██║██║         ██║  ██║██╔══██╗██╔══██║██║███╗██║██║██║╚██╗██║██║   ██║
██████╔╝██║  ██║███████║██║╚██████╗    ██████╔╝██║  ██║██║  ██║╚███╔███╔╝██║██║ ╚████║╚██████╔╝
╚═════╝ ╚═╝  ╚═╝╚══════╝╚═╝ ╚═════╝    ╚═════╝ ╚═╝  ╚═╝╚═╝  ╚═╝ ╚══╝╚══╝ ╚═╝╚═╝  ╚═══╝ ╚═════╝
*
** ▲ ONLY WORKS IN BITMAP MODE
*/

/** @brief Draw a NBG1 line using Bresenham's line algorithm
 *  @param x0 horizontal location of the beginning of the line
 *  @param y0 vertical location of the beginning of the line
 *  @param x1 horizontal location of the end of the line
 *  @param y1 vertical location of the end of the line
 *  @param color Color (ex: JO_COLOR_Red)
 *  @remarks The pixels outside the bitmap (JO_VDP2_WIDTH x JO_VDP2_HEIGHT) are not drawn
 */
void        jo_vdp2_draw_bitmap_nbg1_line(int x0, int y0, int x1, int y1, const jo_color color);

/** @brief Fill a rectangle of NBG1 (a panel, the area of a curve drawn again)
 *  @param x Left
 *  @param y Top
 *  @param width Width (pixels)
 *  @param height Height (pixels)
 *  @param color Color (ex: JO_COLOR_Red)
 *  @remarks The pixels outside the bitmap (JO_VDP2_WIDTH x JO_VDP2_HEIGHT) are not drawn
 */
void        jo_vdp2_fill_bitmap_nbg1_rect(const int x, const int y, const int width, const int height, const jo_color color);

/** @brief Draw a circle on NBG1
 *  @param x Horizontal position of its center
 *  @param y Vertical position of its center
 *  @param radius Radius (pixels, 0: a dot)
 *  @param color Color (ex: JO_COLOR_Red)
 *  @remarks The pixels outside the bitmap (JO_VDP2_WIDTH x JO_VDP2_HEIGHT) are not drawn
 */
void        jo_vdp2_draw_bitmap_nbg1_circle(const int x, const int y, const int radius, const jo_color color);

/** @brief Fill a disc on NBG1 (see jo_vdp2_draw_bitmap_nbg1_circle(): the circle is its edge)
 *  @param x Horizontal position of its center
 *  @param y Vertical position of its center
 *  @param radius Radius (pixels, 0: a dot)
 *  @param color Color (ex: JO_COLOR_Red)
 */
void        jo_vdp2_fill_bitmap_nbg1_circle(const int x, const int y, const int radius, const jo_color color);

/** @brief Draw a square on NBG1 (its outline, see jo_vdp2_fill_bitmap_nbg1_rect())
 *  @param x Square horizontal location
 *  @param y Square vertical location
 *  @param width Square width
 *  @param height Square height
 *  @param color Color (ex: JO_COLOR_Red)
 */
static  __jo_force_inline void	jo_vdp2_draw_bitmap_nbg1_square(const int x, const int y, const short width, const short height, const jo_color color)
{
    jo_vdp2_draw_bitmap_nbg1_line(x, y, x + width, y, color);
    jo_vdp2_draw_bitmap_nbg1_line(x + width, y + height, x + width, y, color);
    jo_vdp2_draw_bitmap_nbg1_line(x, y + height, x + width, y + height, color);
    jo_vdp2_draw_bitmap_nbg1_line(x, y + height, x, y, color);
}

/** @brief Put pixel in NBG1 using color
 *  @param x horizontal location
 *  @param y vertical location
 *  @param color Color (ex: JO_COLOR_Red)
 *  @remarks Nothing is drawn outside the bitmap (JO_VDP2_WIDTH x JO_VDP2_HEIGHT)
 */
static  __jo_force_inline void	jo_vdp2_put_pixel_bitmap_nbg1(const int x, const int y, const jo_color color)
{
    // (a pixel outside the bitmap was written in the other banks of the VRAM (the text of jo_printf()), or before the VRAM)
    if ((unsigned int)x >= JO_VDP2_WIDTH || (unsigned int)y >= JO_VDP2_HEIGHT)
        return;
    // (the bitmap at its first use, see __jo_vdp2_reserve_nbg1_bitmap())
    if (!__jo_vdp2_nbg1_bitmap_reserved && !__jo_vdp2_reserve_nbg1_bitmap())
        return;
    if (__jo_vdp2_nbg1_swapping)
        __jo_vdp2_wait_nbg1_swap();
    __jo_vdp2_nbg1_bitmap[x + y * JO_VDP2_WIDTH] = color;
}

/** @brief Put pixel in NBG1 using composite color
 *  @param x horizontal location
 *  @param y vertical location
 *  @param r Red color component
 *  @param g Green color component
 *  @param b Blue color component
 */
static  __jo_force_inline void	jo_vdp2_put_pixel_bitmap_nbg1_rgb(const int x, const int y, unsigned char r, unsigned char g, unsigned char b)
{
    jo_vdp2_put_pixel_bitmap_nbg1(x, y, JO_COLOR_SATURN_RGB(r, g, b));
}

/*
██████╗ ██████╗     ██████╗ ██╗      █████╗ ███╗   ██╗███████╗███████╗
╚════██╗██╔══██╗    ██╔══██╗██║     ██╔══██╗████╗  ██║██╔════╝██╔════╝
 █████╔╝██║  ██║    ██████╔╝██║     ███████║██╔██╗ ██║█████╗  ███████╗
 ╚═══██╗██║  ██║    ██╔═══╝ ██║     ██╔══██║██║╚██╗██║██╔══╝  ╚════██║
██████╔╝██████╔╝    ██║     ███████╗██║  ██║██║ ╚████║███████╗███████║
╚═════╝ ╚═════╝     ╚═╝     ╚══════╝╚═╝  ╚═╝╚═╝  ╚═══╝╚══════╝╚══════╝
** - Two planes are available: A and B
** - Each plane is 512 x 512 size
*/

/** @brief Enable 3D planes
 */
void                            jo_vdp2_enable_rbg0(void);

/** @brief Hide the farthest part of the 3D planes (the back screen is visible instead)
 *  @param max_zoom_out Biggest reduction of the texture (0: no limit, 16: the plane stops where 16 texels are in 1 pixel)
 *  @remarks Far away, a plane is very reduced and looks noisy: with a back screen color like the horizon, it fades in the distance
 */
void                            jo_vdp2_set_rbg0_far_limit(const int max_zoom_out);

/** @brief Disable 3D planes
 */
void                            jo_vdp2_disable_rbg0(void);

/** @brief Setup plane A
 *  @param img 8 bits 255 colors max image. (Width AND height must be a multiple of 8)
 *  @param palette_id palette id from TGA (see also jo_palette)
 *  @param repeat Repeat the plane infinitely.
 *  @param vertical_flip Flip image vertically
 *  @warning Image need to be clockwised rotated (right) because of an optimisation
 */
void                            jo_vdp2_set_rbg0_plane_a_8bits_image(jo_img_8bits *img, int palette_id, bool repeat, bool vertical_flip);

/** @brief Setup plane A as an island: the image once, its top left cell (8 x 8 pixels) repeated around it to the infinite
 *  (a ring in the sea, a field in a desert)
 *  @param img 8 bits 255 colors max image. (Width AND height must be a multiple of 8)
 *  @param palette_id palette id from TGA (see also jo_palette)
 *  @param vertical_flip Flip image vertically
 *  @remarks The image is at the origin of the plane (its top left corner): translate the plane to center it
 *  @warning Image need to be clockwised rotated (right) because of an optimisation
 */
void                            jo_vdp2_set_rbg0_plane_a_8bits_island(jo_img_8bits *img, int palette_id, bool vertical_flip);

/** @brief Setup plane B
 *  @param img 8 bits 255 colors max image. (Width AND height must be a multiple of 8)
 *  @param palette_id palette id from TGA (see also jo_palette)
 *  @param repeat Repeat the plane infinitely.
 *  @param vertical_flip Flip image vertically
 *  @warning Image need to be clockwised rotated (right) because of an optimisation
 */
void                            jo_vdp2_set_rbg0_plane_b_8bits_image(jo_img_8bits *img, int palette_id, bool repeat, bool vertical_flip);

/** @brief Replace plane A image
 *  @param img 8 bits 255 colors max image. (Width AND height must be a multiple of 8)
 *  @param vertical_flip Flip image vertically
 *  @warning jo_vdp2_set_rbg0_plane_a_8bits_image() MUST be called before
 *  @warning Image need to be clockwised rotated (right) because of an optimisation and the previous palette is preserved
 */
void                            jo_vdp2_replace_rbg0_plane_a_8bits_image(jo_img_8bits *img, bool vertical_flip);

/** @brief Replace plane B image
 *  @param img 8 bits 255 colors max image. (Width AND height must be a multiple of 8)
 *  @param vertical_flip Flip image vertically
 *  @warning jo_vdp2_set_rbg0_plane_b_8bits_image() MUST be called before
 *  @warning Image need to be clockwised rotated (right) because of an optimisation and the previous palette is preserved
 */
void                            jo_vdp2_replace_rbg0_plane_b_8bits_image(jo_img_8bits *img, bool vertical_flip);

/** @brief Setup plane A with an image of 32768 colors (a ground or a sky without palette: photos, gradients)
 *  @param img Image of 32768 colors (width and height multiples of 8; the pixels of the color 0 are transparent)
 *  @param repeat Repeat the plane infinitely
 *  @param vertical_flip Flip image vertically
 *  @remarks Twice the VRAM of an image of 256 colors: the images of the 2 planes share the bank A0 (128 KB), an image
 *  of 256 x 256 pixels takes it all. The planes A and B are both of 256 colors or both of 32768 colors
 *  @remarks Draw it with jo_vdp2_draw_rbg0_plane_a(), like the images of 256 colors
 *  @warning Image need to be clockwised rotated (right) because of an optimisation
 */
void                            jo_vdp2_set_rbg0_plane_a_16bits_image(const jo_img * const img, const bool repeat, const bool vertical_flip);

/** @brief Setup plane B with an image of 32768 colors (see jo_vdp2_set_rbg0_plane_a_16bits_image())
 *  @param img Image of 32768 colors (width and height multiples of 8; the pixels of the color 0 are transparent)
 *  @param repeat Repeat the plane infinitely
 *  @param vertical_flip Flip image vertically
 *  @warning Image need to be clockwised rotated (right) because of an optimisation
 */
void                            jo_vdp2_set_rbg0_plane_b_16bits_image(const jo_img * const img, const bool repeat, const bool vertical_flip);

/** @brief Replace the image of 32768 colors of plane A (the same size: an animated texture)
 *  @param img Image of 32768 colors
 *  @param vertical_flip Flip image vertically
 *  @warning jo_vdp2_set_rbg0_plane_a_16bits_image() MUST be called before, with an image of the same size
 */
void                            jo_vdp2_replace_rbg0_plane_a_16bits_image(const jo_img * const img, const bool vertical_flip);

/** @brief Replace the image of 32768 colors of plane B (see jo_vdp2_replace_rbg0_plane_a_16bits_image())
 *  @param img Image of 32768 colors
 *  @param vertical_flip Flip image vertically
 *  @warning jo_vdp2_set_rbg0_plane_b_16bits_image() MUST be called before, with an image of the same size
 */
void                            jo_vdp2_replace_rbg0_plane_b_16bits_image(const jo_img * const img, const bool vertical_flip);


/** @brief Draw plane A
  * @param use_scroll_format_matrix Convert current matrix to scroll format matrix
 *  @remarks Called by a callback of jo_core_run(): applied when the VDP1 displays the image of the frame (in step with
 *  the sprites and the 3D of the frame); before jo_core_run() or in a VBLANK callback: at the next VBLANK
 */
void    jo_vdp2_draw_rbg0_plane_a(const bool use_scroll_format_matrix);

/** @brief Draw plane B
  * @param use_scroll_format_matrix Convert current matrix to scroll format matrix
 *  @remarks Called by a callback of jo_core_run(): applied when the VDP1 displays the image of the frame (in step with
 *  the sprites and the 3D of the frame); before jo_core_run() or in a VBLANK callback: at the next VBLANK
 */
void    jo_vdp2_draw_rbg0_plane_b(const bool use_scroll_format_matrix);

/** @brief Draw plane B as a flat image, without perspective: a sky behind the plane A (sea, ground)
 *  @param x Horizontal position in the image of the left of the screen (pixels, the image is repeated horizontally)
 *  @param y Vertical position in the image of the top of the screen (pixels)
 *  @remarks The plane B is displayed where the plane A is transparent: above its horizon and after its far limit
 *  (see jo_vdp2_set_rbg0_far_limit()). Above the image (y < 0), the top left cell (8 x 8 pixels) of the image is repeated:
 *  the top of the image must be one color (the top of the sky). Below the image, the image is repeated (hidden by the plane A)
 *  @remarks The image (jo_vdp2_set_rbg0_plane_b_8bits_image()) must be as wide as the plane (512 pixels) or a divisor of it
 *  @warning Image need to be clockwised rotated (right) because of an optimisation
 *  @remarks Called by a callback of jo_core_run(): applied when the VDP1 displays the image of the frame (in step with
 *  the sprites and the 3D of the frame); before jo_core_run() or in a VBLANK callback: at the next VBLANK
 */
void    jo_vdp2_draw_rbg0_plane_b_flat(const int x, const int y);


/*
███╗   ███╗ ██████╗ ███████╗ █████╗ ██╗ ██████╗
████╗ ████║██╔═══██╗╚══███╔╝██╔══██╗██║██╔════╝
██╔████╔██║██║   ██║  ███╔╝ ███████║██║██║
██║╚██╔╝██║██║   ██║ ███╔╝  ██╔══██║██║██║
██║ ╚═╝ ██║╚██████╔╝███████╗██║  ██║██║╚██████╗
╚═╝     ╚═╝ ╚═════╝ ╚══════╝╚═╝  ╚═╝╚═╝ ╚═════╝
*/


/** @brief Enable mozaic effect for scroll screen
 *  @param screens Scroll screens (You can pass multiple value using pipe(|). Example: JO_NBG1_SCREEN|JO_NBG2_SCREEN)
 *  @param x Horizontal mozaic size [1-16]
 *  @param y Vertical mozaic size [1-16]
 *  @warning Only JO_NBG0_SCREEN, JO_NBG1_SCREEN, JO_NBG2_SCREEN, JO_NBG3_SCREEN and JO_RBG0_SCREEN supports this feature
 */
void    jo_enable_screen_mozaic(const jo_scroll_screen screens, short x, short y);

/** @brief Disable mozaic effect for all scroll screen
 */
void    jo_disable_all_screen_mozaic(void);


/*
██╗  ██╗ ██████╗ ██████╗ ██╗███████╗ ██████╗ ███╗   ██╗████████╗ █████╗ ██╗
██║  ██║██╔═══██╗██╔══██╗██║╚══███╔╝██╔═══██╗████╗  ██║╚══██╔══╝██╔══██╗██║
███████║██║   ██║██████╔╝██║  ███╔╝ ██║   ██║██╔██╗ ██║   ██║   ███████║██║
██╔══██║██║   ██║██╔══██╗██║ ███╔╝  ██║   ██║██║╚██╗██║   ██║   ██╔══██║██║
██║  ██║╚██████╔╝██║  ██║██║███████╗╚██████╔╝██║ ╚████║   ██║   ██║  ██║███████╗
╚═╝  ╚═╝ ╚═════╝ ╚═╝  ╚═╝╚═╝╚══════╝ ╚═════╝ ╚═╝  ╚═══╝   ╚═╝   ╚═╝  ╚═╝╚══════╝

██╗     ██╗███╗   ██╗███████╗    ███████╗ ██████╗██████╗  ██████╗ ██╗     ██╗
██║     ██║████╗  ██║██╔════╝    ██╔════╝██╔════╝██╔══██╗██╔═══██╗██║     ██║
██║     ██║██╔██╗ ██║█████╗      ███████╗██║     ██████╔╝██║   ██║██║     ██║
██║     ██║██║╚██╗██║██╔══╝      ╚════██║██║     ██╔══██╗██║   ██║██║     ██║
███████╗██║██║ ╚████║███████╗    ███████║╚██████╗██║  ██║╚██████╔╝███████╗███████╗
╚══════╝╚═╝╚═╝  ╚═══╝╚══════╝    ╚══════╝ ╚═════╝╚═╝  ╚═╝ ╚═════╝ ╚══════╝╚══════╝

▲ ONLY WORKS IF BACKGROUND IMAGE IS LOADED THROUGH jo_vdp2_set_nbg1_8bits_image() ▲
  OTHERWISE IT MAY GLITCH
*/

/** @brief 512 entries. One offset for each line because the background size is a 512x512 pixels by default.
 */
# define JO_NBG1_SCROLL_TABLE_SIZE       (512)

/** @brief Enable NBG1 horizontal line scroll effect
 *  @return An array of 512 entries. One offset for each line because the background size is a 512x512 pixels by default.
 *  @warning Only works with 8 bits background image
 */
int                                 *jo_vdp2_enable_nbg1_line_scroll(void);

/** @brief Disable NBG1 horizontal line scroll effect
 */
void                                jo_vdp2_disable_nbg1_line_scroll(void);

/** @brief Lines of the table of jo_vdp2_enable_nbg1_line_scroll_xy() */
# define JO_NBG1_SCROLL_XY_TABLE_LINES   (256)

/** @brief Enable the NBG1 horizontal and vertical line scroll: each line of the screen shows its own part of the image
 *  (a split screen: each view its own sky)
 *  @return A table of JO_NBG1_SCROLL_XY_TABLE_LINES x 2 entries in VRAM (16.16, the fraction on 8 bits): for each line of the
 *  screen from the top, the horizontal scroll, then the vertical one: the line of the image shown on this line of the screen
 *  (not an offset: 0 on every line shows the first line of the image everywhere; measured in Mednafen); JO_NULL when there
 *  is no memory
 *  @remarks Replaces the table of jo_vdp2_enable_nbg1_line_scroll(); jo_vdp2_disable_nbg1_line_scroll() stops it. Not with
 *  the vertical cell scroll of NBG1
 */
int                                 *jo_vdp2_enable_nbg1_line_scroll_xy(void);

/** @brief Tables of jo_vdp2_next_nbg1_line_scroll_xy(): the one displayed, the ones of the frames waiting for their image
 *  (the CPUs are up to 3 frames ahead of it), the one being written */
# define JO_NBG1_SCROLL_XY_FRAME_TABLES  (5)

/** @brief The table of jo_vdp2_enable_nbg1_line_scroll_xy() for the current frame, displayed with its image, like the scroll
 *  registers set by the frame: a ground scrolled by the table goes with the sprites and the other planes
 *  @return A table like the one of jo_vdp2_enable_nbg1_line_scroll_xy(), to fill for every line shown; JO_NULL when there is
 *  no memory
 *  @remarks Call it once per frame, in a frame callback of jo_core_run(): each call gives the next of
 *  JO_NBG1_SCROLL_XY_FRAME_TABLES tables (the first call allocates them, 2 KB each), the tables of the frames still waiting
 *  are not touched. The table of jo_vdp2_enable_nbg1_line_scroll_xy(), written directly, is displayed at once: 1 to 2
 *  frames before the sprites of the same frame (a ground scrolled through it slid under the sprites and the clouds of NBG2)
 */
int                                 *jo_vdp2_next_nbg1_line_scroll_xy(void);

/** @brief A band of lines of jo_vdp2_set_nbg1_line_scroll_bands() */
typedef struct
{
    /** @brief Lines of the band */
    int                             lines;
    /** @brief The speed of its first line: a part of the camera (JO_FIXED_1: the camera, JO_FIXED_1 / 4: a quarter) */
    jo_fixed                        top_speed;
    /** @brief The speed at its end: the speeds of its lines go from top_speed to it (the same: a band at one speed) */
    jo_fixed                        bottom_speed;
}                                   jo_line_scroll_band;

/** @brief Scroll NBG1 by bands of lines, each one at its own speed (a parallax in one screen: clouds, mountains, a sea)
 *  @param bands The bands from the top of the screen; the lines after them take the speed of the end of the last one
 *  @param count Bands
 *  @param x Horizontal position of the camera (pixels)
 *  @param y Vertical position of the camera (pixels)
 *  @return false when there is no table (see jo_vdp2_next_nbg1_line_scroll_xy())
 *  @remarks Once per frame, in a frame callback of jo_core_run(), after jo_vdp2_enable_nbg1_line_scroll_xy(): fills the table
 *  of jo_vdp2_next_nbg1_line_scroll_xy(). The image of NBG1 must hold every line shown (a map repeated, see
 *  jo_tilemap_show_layer()). One division per band, one multiplication per line (the camera at less than 32768 pixels)
 */
bool                                jo_vdp2_set_nbg1_line_scroll_bands(const jo_line_scroll_band * const bands, const int count, const int x, const int y);

/** @brief Compute NBG1 horizontal line scroll effect using specific offset
 *  @param offset Offset in scroll table returned by jo_vdp2_enable_nbg1_line_scroll()
 */
void                                jo_vdp2_compute_nbg1_line_scroll(unsigned short offset);

/** @brief Entries of the NBG1 vertical cell scroll table: one for each column of 8 pixels on the screen (and one more
 *  when the screen is scrolled by a fraction of a column)
 */
# define JO_NBG1_VERTICAL_CELL_SCROLL_TABLE_SIZE (64)

/** @brief Enable the NBG1 vertical cell scroll: each column of 8 pixels of the screen is moved vertically by its own offset
 *  (added to the vertical scroll of the screen)
 *  @return An array of JO_NBG1_VERTICAL_CELL_SCROLL_TABLE_SIZE jo_fixed offsets in VRAM (from the left of the screen,
 *  all 0 at first), JO_NULL when there is no memory
 *  @remarks Needs a free VRAM access slot (T0 to T2) in the bank of the table: without it, the offsets are ignored
 *  @remarks Works with a bitmap or a cell screen, without the line scroll of NBG1
 */
int                                 *jo_vdp2_enable_nbg1_vertical_cell_scroll(void);

/** @brief Disable the NBG1 vertical cell scroll and free its table
 */
void                                jo_vdp2_disable_nbg1_vertical_cell_scroll(void);

/** @brief 512 entries. One offset for each line because the background size is a 512x512 pixels by default.
 */
# define JO_NBG0_SCROLL_TABLE_SIZE       (512)

/** @brief Enable NBG0 horizontal line scroll effect
 *  @return An array of 512 entries. One offset for each line because the background size is a 512x512 pixels by default.
 *  @warning Only works with 8 bits background image
 */
int                                 *jo_vdp2_enable_nbg0_line_scroll(void);

/** @brief Disable NBG0 horizontal line scroll effect
 */
void                                jo_vdp2_disable_nbg0_line_scroll(void);

/** @brief Compute NBG0 horizontal line scroll effect using specific offset
 *  @param offset Offset in scroll table returned by jo_vdp2_enable_nbg1_line_scroll()
 */
void                                jo_vdp2_compute_nbg0_line_scroll(unsigned short offset);

/*
████████╗██████╗  █████╗ ███╗   ██╗███████╗██████╗  █████╗ ██████╗ ███████╗███╗   ██╗ ██████╗██╗   ██╗
╚══██╔══╝██╔══██╗██╔══██╗████╗  ██║██╔════╝██╔══██╗██╔══██╗██╔══██╗██╔════╝████╗  ██║██╔════╝╚██╗ ██╔╝
   ██║   ██████╔╝███████║██╔██╗ ██║███████╗██████╔╝███████║██████╔╝█████╗  ██╔██╗ ██║██║      ╚████╔╝
   ██║   ██╔══██╗██╔══██║██║╚██╗██║╚════██║██╔═══╝ ██╔══██║██╔══██╗██╔══╝  ██║╚██╗██║██║       ╚██╔╝
   ██║   ██║  ██║██║  ██║██║ ╚████║███████║██║     ██║  ██║██║  ██║███████╗██║ ╚████║╚██████╗   ██║
   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═══╝╚══════╝╚═╝     ╚═╝  ╚═╝╚═╝  ╚═╝╚══════╝╚═╝  ╚═══╝ ╚═════╝   ╚═╝

*/

/** @brief Disable all screens transparency
 */
void      jo_disable_all_screens_transparency(void);

/** @brief Enable screen transparency
 *  @param screen Scroll screen
 *  @param transparency_level Transparency Level 0 (fully visible) to 31 (almost invisible)
 */
void      jo_enable_screen_transparency(const jo_scroll_screen screen, const unsigned short transparency_level);

/** @brief Color bank bits of an additive sprite (see jo_enable_additive_sprites(), jo_sprite_set_additive_palette()): the
 *  priority register 3 of the sprites (sprite type 3: bits 14 and 13 of a palette pixel)
 */
# define JO_VDP2_ADDITIVE_SPRITE_BANK       (0x6000)

/** @brief The light of the additive sprites is added to the image under them (the VDP2 color calculation "add", like the
 *  glows, see jo/glow.h): a halo without edge (the sun, a flare) drawn by the VDP1. An additive sprite is a palette
 *  sprite (8 bits) drawn with jo_sprite_set_additive_palette(): its pixels have the priority register 3 of the sprites,
 *  the only one with the color calculation. Black adds nothing, the colors saturate to white
 *  @remarks The color calculation mode is the same for all the screens: no transparency of a screen (see
 *           jo_enable_screen_transparency()) at the same time
 */
void      jo_enable_additive_sprites(void);

/** @brief The additive sprites are opaque again (see jo_enable_additive_sprites()) */
void      jo_disable_additive_sprites(void);

/*
** Windows: the screens shown only in a part of the screen (or hidden there)
*/

/** @brief Window 0 (see jo_vdp2_set_window()) */
# define JO_VDP2_WINDOW_0                   (0)
/** @brief Window 1 (see jo_vdp2_set_window()) */
# define JO_VDP2_WINDOW_1                   (1)

/** @brief Where the screens of a window are shown (see jo_vdp2_enable_window()) */
typedef enum
{
    /** @brief The screens are shown only inside the window */
    JO_VDP2_WINDOW_SHOW_INSIDE,
    /** @brief The screens are hidden inside the window */
    JO_VDP2_WINDOW_SHOW_OUTSIDE
}                                   jo_vdp2_window_area;

/** @brief Set a rectangle window
 *  @param window JO_VDP2_WINDOW_0 or JO_VDP2_WINDOW_1
 *  @param x Left (pixels, 0 is the left of the screen)
 *  @param y Top (lines, 0 is the top of the screen)
 *  @param width Width (pixels)
 *  @param height Height (lines)
 *  @remarks Then choose its screens with jo_vdp2_enable_window(). The glows (jo/glow.h) use the 2 windows
 *  @remarks Called by a callback of jo_core_run(): applied when the VDP1 displays the image of the frame (in step with
 *  the sprites and the 3D of the frame); before jo_core_run() or in a VBLANK callback: at the next VBLANK
 */
void    jo_vdp2_set_window(const int window, int x, int y, int width, int height);

/** @brief Line window tables of a window (see jo_vdp2_set_window_lines()): the one displayed, the ones of the frames
 *  waiting for their image (the CPUs are up to 3 frames ahead of it), the one being written */
# define JO_VDP2_LINE_WINDOW_TABLES         (5)

/** @brief Set a window of any shape: its left and right pixels on each line
 *  @param window JO_VDP2_WINDOW_0 or JO_VDP2_WINDOW_1
 *  @param top First line of the window
 *  @param count Line count (up to 512)
 *  @param left Left pixel of each line (count values)
 *  @param right Right pixel of each line, included (count values; smaller than left: nothing on the line)
 *  @return true if succeed, false if the VDP2 memory is full (JO_VDP2_LINE_WINDOW_TABLES tables of 2 KB per window: one
 *  per frame, the ones of the frames waiting for their image are kept; one table when the memory is short)
 *  @remarks Called by a callback of jo_core_run(): applied when the VDP1 displays the image of the frame (in step with
 *  the sprites and the 3D of the frame); before jo_core_run() or in a VBLANK callback: at the next VBLANK
 */
bool    jo_vdp2_set_window_lines(const int window, const int top, const int count, const short * const left, const short * const right);

/** @brief Set a round window (a spotlight, a transition)
 *  @param window JO_VDP2_WINDOW_0 or JO_VDP2_WINDOW_1
 *  @param x Horizontal position of the center (pixels)
 *  @param y Vertical position of the center (lines)
 *  @param radius Radius (pixels)
 *  @return true if succeed, false if the VDP2 memory is full
 *  @remarks Called by a callback of jo_core_run(): applied when the VDP1 displays the image of the frame (in step with
 *  the sprites and the 3D of the frame); before jo_core_run() or in a VBLANK callback: at the next VBLANK
 */
bool    jo_vdp2_set_window_circle(const int window, const int x, const int y, const int radius);

/** @brief Show screens only inside a window, or hide them there
 *  @param screens Screens (example: JO_NBG1_SCREEN | JO_SPRITE_SCREEN): NBG0 to NBG3, RBG0 and the sprites
 *  @param window JO_VDP2_WINDOW_0 or JO_VDP2_WINDOW_1
 *  @param area JO_VDP2_WINDOW_SHOW_INSIDE or JO_VDP2_WINDOW_SHOW_OUTSIDE
 *  @remarks A screen with the 2 windows is hidden where one of the 2 windows hides it
 *  @remarks Called by a callback of jo_core_run(): applied when the VDP1 displays the image of the frame (in step with
 *  the sprites and the 3D of the frame); before jo_core_run() or in a VBLANK callback: at the next VBLANK
 */
void    jo_vdp2_enable_window(const jo_scroll_screen screens, const int window, const jo_vdp2_window_area area);

/** @brief The screens are shown on all the screen again (see jo_vdp2_enable_window())
 *  @param screens Screens
 *  @remarks Called by a callback of jo_core_run(): applied when the VDP1 displays the image of the frame (in step with
 *  the sprites and the 3D of the frame); before jo_core_run() or in a VBLANK callback: at the next VBLANK
 */
void    jo_vdp2_disable_window(const jo_scroll_screen screens);

/*
** Color calculation: the screens mixed with the image under them
*/

/** @brief How the screens are mixed with the image under them (see jo_vdp2_set_blend_mode()) */
typedef enum
{
    /** @brief A part of the color of the screen and a part of the image under it (transparency) */
    JO_VDP2_BLEND_RATIO,
    /** @brief The color of the screen is added to the image under it (light, fire, glow) */
    JO_VDP2_BLEND_ADD = 1,
    /** @brief Option of JO_VDP2_BLEND_RATIO and JO_VDP2_BLEND_ADD (example: JO_VDP2_BLEND_RATIO | JO_VDP2_BLEND_EXTENDED):
     *  when the screen under is also mixed, the 2 screens under the top screen are mixed together (3 screens are seen
     *  through each other). Not in the 640 and 704 pixels modes. In the color RAM modes 1 and 2, a third image in palette
     *  colors is not mixed (the ratios 4:0:0 of the VDP2 manual): the 2 screens above it are mixed without it, an effect
     *  between them looks flat and opaque (don't draw it where it covers the other mixed screen) */
    JO_VDP2_BLEND_EXTENDED = 2
}                                   jo_vdp2_blend_mode;

/** @brief Maximum ratio of jo_vdp2_enable_blend() */
# define JO_VDP2_BLEND_RATIO_MAX            (31)

/** @brief Set how the screens are mixed (jo_vdp2_enable_blend()): the same for all the screens
 *  @param mode JO_VDP2_BLEND_RATIO (default) or JO_VDP2_BLEND_ADD, with or without JO_VDP2_BLEND_EXTENDED
 */
void    jo_vdp2_set_blend_mode(const jo_vdp2_blend_mode mode);

/** @brief Mix screens with the image under them
 *  @param screens Screens (example: JO_NBG1_SCREEN | JO_SPRITE_SCREEN)
 *  @param ratio JO_VDP2_BLEND_RATIO mode: 0 (the screen is opaque) to 31 (almost invisible), 16 = half and half.
 *  Not used by the JO_VDP2_BLEND_ADD mode
 */
void    jo_vdp2_enable_blend(const jo_scroll_screen screens, unsigned char ratio);

/** @brief Mix only the RGB pixels of the sprites (jo_vdp2_enable_blend(JO_SPRITE_SCREEN, ratio)): the palette pixels stay
 *  opaque (example: see-through RGB water with opaque objects in palette colors over it)
 *  @param rgb_only true: the RGB pixels only (RGB textures and colors, gouraud), false: all the pixels (default)
 *  @remarks The condition of the color calculation of the sprites is the MSB of their color: 1 for the RGB pixels; for a
 *  palette pixel, the MSB of its color in the color RAM (the jo colors have it: clear it in the palette, color & 0x7FFF)
 */
void    jo_vdp2_blend_rgb_sprites_only(const bool rgb_only);

/** @brief Mix only the sprites of one priority (jo_vdp2_enable_blend(JO_SPRITE_SCREEN, ratio)), in the blend mode of the
 *  other screens: lights or smoke drawn as palette sprites with a priority register of their own (jo_vdp2_set_sprite_priorities()),
 *  their pixels choosing their ratio (jo_vdp2_set_sprite_blend_ratios()), over a background that keeps its ratio
 *  transparencies (the additive sprites set the mode "add" for all the screens, see jo_enable_additive_sprites())
 *  @param priority The priority of the mixed sprites (1 to 7), 0: all the sprites again
 *  @remarks Give this priority to no other sprite: the RGB pixels have the priority register 0
 */
void    jo_vdp2_blend_sprites_of_priority(const unsigned char priority);

/** @brief The screens are opaque again (see jo_vdp2_enable_blend())
 *  @param screens Screens
 */
void    jo_vdp2_disable_blend(const jo_scroll_screen screens);

/*
** Line color screen: a color for each line, mixed with a screen instead of the image under it (fog that thickens toward
** the horizon, a gradient over a floor or a sea)
*/

/** @brief Lines of a line color table (the most lines of a screen, see jo_vdp2_set_line_colors()) */
# define JO_VDP2_LINE_COLOR_LINES           (512)

/** @brief Color code of a line color: the color INDEX of the palette PALETTE_ID (jo_create_palette(): its color
 *  palette.data[k] is the index k + 1)
 *  @remarks The line colors are colors of the color RAM, not RGB colors: write them in a palette first
 */
# define JO_VDP2_LINE_COLOR(PALETTE_ID, INDEX)  ((unsigned short)((PALETTE_ID) * 256 + (INDEX)))

/** @brief Set one color for each line of the line color screen
 *  @param colors Color codes (JO_VDP2_LINE_COLOR()) of the lines, from the top of the screen
 *  @param count Colors count (up to JO_VDP2_LINE_COLOR_LINES; the lines after them take the last color). In the
 *  interlaced modes: 2 colors per line of a field (the lines of the frame)
 *  @return true if succeed, false if the VDP2 memory is full (1 KB per table, 2 tables)
 *  @remarks The colors are copied: the function can be called every frame (as slLineColTable() of the SGL)
 */
bool    jo_vdp2_set_line_colors(const unsigned short * const colors, const int count);

/** @brief Set one color for the whole line color screen
 *  @param color Color code (JO_VDP2_LINE_COLOR())
 *  @return true if succeed, false if the VDP2 memory is full
 */
bool    jo_vdp2_set_line_color(const unsigned short color);

/** @brief Mix screens with the line color screen instead of the image under them (as slLineColDisp() of the SGL)
 *  @param screens Screens (example: JO_RBG0_SCREEN): NBG0 to NBG3, RBG0 and the sprites
 *  @remarks Where one of these screens is on top and mixed (jo_vdp2_enable_blend(), with its ratio: 0 = the screen
 *  only, 31 = almost only the line color), its pixels are mixed with the color of their line. Example, a fog on RBG0:
 *  jo_vdp2_set_line_colors(fog, JO_TV_HEIGHT); jo_vdp2_enable_line_color(JO_RBG0_SCREEN); jo_vdp2_enable_blend(JO_RBG0_SCREEN, 12)
 *  @remarks The ratio is the same on all the lines. A fog that thickens toward the horizon: the JO_VDP2_BLEND_ADD mode
 *  (jo_vdp2_set_blend_mode(), for all the screens) with line colors from black (near, no fog) to the fog color (far)
 */
void    jo_vdp2_enable_line_color(const jo_scroll_screen screens);

/** @brief The screens are no longer mixed with the line color screen (see jo_vdp2_enable_line_color())
 *  @param screens Screens
 */
void    jo_vdp2_disable_line_color(const jo_scroll_screen screens);

/** @brief Blur a screen horizontally where it is mixed: under a transparent screen (jo_vdp2_enable_blend()), or where it is
 *  transparent itself (water, glass, heat)
 *  @param screen One screen: JO_NBG0_SCREEN to JO_NBG3_SCREEN, JO_RBG0_SCREEN or JO_SPRITE_SCREEN
 *  @return false if the screen is not supported, or in the 640 and 704 pixels modes (no blur in these modes)
 *  @remarks Ratio mode only (JO_VDP2_BLEND_RATIO without JO_VDP2_BLEND_EXTENDED)
 *  @warning The color RAM has 1024 colors while the blur is enabled: the palettes 0 to 3 are displayed, the palettes after
 *  them (the 4th jo_create_palette() and the next ones) are not, and their colors must not be changed (they overwrite
 *  the first ones)
 */
bool    jo_vdp2_enable_blur(const jo_scroll_screen screen);

/** @brief No blur (see jo_vdp2_enable_blur()): the color RAM has its mode again (2048 colors by default, see
 *  jo_vdp2_set_color_ram_mode()) */
void    jo_vdp2_disable_blur(void);

/*
** Color RAM: the colors of the palettes (the sprites and the scroll screens of 16 and 256 colors)
*/

/** @brief Mode of the color RAM (jo_vdp2_set_color_ram_mode()) */
typedef enum
{
    /** @brief 1024 colors of 15 bits: 4 palettes of 256 colors. With JO_VDP2_BLEND_EXTENDED, 3 screens of palette
     *  colors mixed together (in the other modes, the third one is not mixed) */
    JO_VDP2_COLOR_RAM_1024 = 0,
    /** @brief 2048 colors of 15 bits: 8 palettes of 256 colors (the mode by default) */
    JO_VDP2_COLOR_RAM_2048 = 1,
    /** @brief 1024 colors of 24 bits: 4 palettes of 256 colors of 16.7 million colors (smooth gradients: a sky, a fog, a
     *  fade); their colors written by jo_palette_set_color_24_bits() */
    JO_VDP2_COLOR_RAM_1024_24_BITS = 2
}                       jo_vdp2_color_ram_mode;

/** @brief Colors of the color RAM (JO_VDP2_COLOR_RAM_2048): the 8 palettes of 256 colors, one after the other */
# define JO_VDP2_ALL_COLORS         (2048)

/** @brief Change all the colors of the VDP2 with the image of the frame
 *  @param colors JO_VDP2_ALL_COLORS colors. Read when the image of the frame is displayed: don't change them before (2 tables, and
 *  jo_vdp2_is_frame_displayed(), or 4 tables in turn)
 *  @remarks The colors of jo_palette_set_colors() in the same frame are written over them
 */
void    jo_vdp2_set_all_colors(const jo_color * const colors);

/** @brief Change the mode of the color RAM
 *  @param mode Mode
 *  @return false if a palette after the 4th one exists (the modes of 1024 colors: free it first, jo_palette_free_from()),
 *  or while the blur is enabled (jo_vdp2_enable_blur(): it takes the mode JO_VDP2_COLOR_RAM_1024)
 *  @remarks The colors already in the color RAM are kept: to JO_VDP2_COLOR_RAM_1024_24_BITS, each color of 15 bits
 *  becomes a color of 24 bits (the same color), and back each one loses its 3 low bits. Call it during a loading: the
 *  colors are written again (a frame with wrong colors)
 *  @remarks Modes of 1024 colors: jo_create_palette() gives 4 palettes at most (3 with jo_printf(), that keeps the first
 *  one)
 *  @warning JO_VDP2_COLOR_RAM_1024_24_BITS: a color takes 4 bytes. palette->data, jo_palette_set_colors() and the
 *  functions that write colors of 15 bits (jo_set_printf_palette_color(), jo_set_palette_register(), the light shades, the palettes loaded from a file
 *  or an image) write the wrong places: load the palettes before, change their colors with jo_palette_set_color_24_bits()
 *  (or go back to JO_VDP2_COLOR_RAM_2048 to load more). The blur is not available in this mode
 */
bool    jo_vdp2_set_color_ram_mode(const jo_vdp2_color_ram_mode mode);

/** @brief The mode of the color RAM (see jo_vdp2_set_color_ram_mode())
 *  @return Mode
 */
jo_vdp2_color_ram_mode    jo_vdp2_get_color_ram_mode(void);

/*
** Sprites of the 640 and 704 pixels modes (8 bits per pixel: the color index of a sprite is also its priority or its
** transparency)
*/

/** @brief What the 2 highest bits of the color index of a sprite choose in the 640 and 704 pixels modes */
typedef enum
{
    /** @brief The blend ratio (jo_vdp2_set_sprite_blend_ratios()): 256 colors, one priority (default) */
    JO_VDP2_HIRES_SPRITES_BLEND,
    /** @brief The priority (jo_vdp2_set_sprite_priorities()): the colors 0 to 63 at the priority 0, 64 to 127 at the
     *  priority 1... (the 256 colors displayed) */
    JO_VDP2_HIRES_SPRITES_PRIORITY,
    /** @brief The bit 7 the priority (0 or 1), the bit 6 the blend ratio (0 or 1) */
    JO_VDP2_HIRES_SPRITES_PRIORITY_BLEND
}                                   jo_vdp2_hires_sprite_mode;

/** @brief Choose what the color index of the sprites gives in the 640 and 704 pixels modes (sprite types F, E and D)
 *  @param mode JO_VDP2_HIRES_SPRITES_BLEND (default), JO_VDP2_HIRES_SPRITES_PRIORITY or
 *  JO_VDP2_HIRES_SPRITES_PRIORITY_BLEND
 */
void    jo_vdp2_set_hires_sprite_mode(const jo_vdp2_hires_sprite_mode mode);

/** @brief The priorities of the sprites (by default all the sprites have the priority of jo_core_set_screens_order()):
 *  chosen by the color of a sprite (its bits 14-13 in palette mode, its 2 highest bits in the 640 and 704 pixels modes)
 *  @param p0 Priority 0 (1 to 7; 0 = hidden)
 *  @param p1 Priority 1
 *  @param p2 Priority 2
 *  @param p3 Priority 3
 *  @remarks jo_core_set_screens_order() gives the same priority to all of them again
 */
void    jo_vdp2_set_sprite_priorities(const unsigned char p0, const unsigned char p1, const unsigned char p2, const unsigned char p3);

/** @brief The 4 blend ratios of the sprites (jo_vdp2_enable_blend() gives the same ratio to all of them), chosen by the color
 *  of a sprite (its bits 12-11 in palette mode, its 2 highest bits in the 640 and 704 pixels modes)
 *  @param r0 Ratio 0 (0 to JO_VDP2_BLEND_RATIO_MAX)
 *  @param r1 Ratio 1
 *  @param r2 Ratio 2
 *  @param r3 Ratio 3
 *  @remarks Call it after jo_vdp2_enable_blend(JO_SPRITE_SCREEN, ...)
 */
void    jo_vdp2_set_sprite_blend_ratios(const unsigned char r0, const unsigned char r1, const unsigned char r2, const unsigned char r3);

/** @brief The blend ratios of the sprites in the fine mode (see jo_vdp2_set_sprite_fine_blend()) */
# define JO_VDP2_SPRITE_FINE_RATIOS     (8)

/** @brief 8 blend ratios of the sprites instead of 4 (the sprite type 2 of the VDP2: the bits 13-11 of a palette color choose
 *  its ratio, the bit 14 its priority register: 2 registers instead of 4): a smoother fade of the far scenery (see
 *  jo_3d_set_fade_levels())
 *  @param fine true: 8 ratios (jo_vdp2_set_sprite_blend_ratio()), false: 4 (the default)
 *  @remarks Not with jo_vdp2_blend_sprites_of_priority() on the priorities 2 and 3. The 320 and 352 pixels modes only
 */
void    jo_vdp2_set_sprite_fine_blend(const bool fine);

/** @brief One blend ratio of the sprites (see jo_vdp2_set_sprite_blend_ratios(), jo_vdp2_set_sprite_fine_blend())
 *  @param index 0 to 3, 0 to JO_VDP2_SPRITE_FINE_RATIOS - 1 in the fine mode
 *  @param ratio 0 (opaque) to JO_VDP2_BLEND_RATIO_MAX
 */
void    jo_vdp2_set_sprite_blend_ratio(const int index, const unsigned char ratio);

/*
** Special colors: some colors of a palette screen have their own priority or their own transparency
*/

/** @brief The special color code of the palette colors whose index ends with c (index & 15 = c): c and c ^ 1 share a code
 *  (see jo_vdp2_set_special_colors())
 */
# define JO_VDP2_SPECIAL_COLOR(INDEX)       ((unsigned char)(1 << (((INDEX) & 15) >> 1)))

/** @brief Choose the special colors of the screens (see jo_vdp2_enable_special_priority() and jo_vdp2_enable_special_blend())
 *  @param codes Special color codes (example: JO_VDP2_SPECIAL_COLOR(4) | JO_VDP2_SPECIAL_COLOR(10): the colors 4, 5, 10,
 *  11, 20, 21, 26, 27... of the palette)
 */
void    jo_vdp2_set_special_colors(const unsigned char codes);

/** @brief The special colors of the screens are drawn one priority above the others pixels of the screen (a window or
 *  lights of a background over the screen just above it, the sprites behind a part of the background)
 *  @param screens Palette screens (16 or 256 colors): NBG0 to NBG3 and RBG0
 *  @remarks The priority of the screen (jo_core_set_screens_order()) loses its lowest bit: the other pixels have the even
 *  priority below it (a screen at the priority 5: 4 and 5 for the special colors)
 */
void    jo_vdp2_enable_special_priority(const jo_scroll_screen screens);

/** @brief The screens have one priority again (see jo_vdp2_enable_special_priority())
 *  @param screens Screens
 */
void    jo_vdp2_disable_special_priority(const jo_scroll_screen screens);

/** @brief Only the special colors of the screens are mixed (jo_vdp2_enable_blend()): the other pixels are opaque (the
 *  windows of a building, the water of a map)
 *  @param screens Palette screens (16 or 256 colors): NBG0 to NBG3 and RBG0
 */
void    jo_vdp2_enable_special_blend(const jo_scroll_screen screens);

/** @brief All the pixels of the screens are mixed again (see jo_vdp2_enable_special_blend())
 *  @param screens Screens
 */
void    jo_vdp2_disable_special_blend(const jo_scroll_screen screens);

/*
** Shadows: the sprites drawn with JO_VDP2_SHADOW_COLOR darken the screens under them
*/

/** @brief The color of a shadow: a polygon or the pixels of a palette sprite drawn with it darken the screens under
 *  them by half (see jo_vdp2_enable_shadow()). The sprite itself is not shown
 */
# define JO_VDP2_SHADOW_COLOR               (0x07FE)

/** @brief The shadows darken these screens
 *  @param screens Screens (example: JO_NBG1_SCREEN | JO_BACK_SCREEN): NBG0 to NBG3, RBG0 and the back screen
 */
void    jo_vdp2_enable_shadow(const jo_scroll_screen screens);

/** @brief No screen is darkened by the shadows (see jo_vdp2_enable_shadow()) */
void    jo_vdp2_disable_shadow(void);

/*
** Mosaic
*/

/** @brief Enable the mosaic effect (big pixels)
 *  @param screens Screens: NBG0 to NBG3 and RBG0
 *  @param width Width of the big pixels (1 to 16)
 *  @param height Height of the big pixels (1 to 16)
 */
void    jo_vdp2_enable_mosaic(const jo_scroll_screen screens, const int width, const int height);

/** @brief Disable the mosaic effect (see jo_vdp2_enable_mosaic()) */
void    jo_vdp2_disable_mosaic(void);

/*
** Registers
*/

/** @brief The values the engine gave to the VDP2 registers (most of them can't be read from the VDP2): the next VBLANK
 *  copies the new values to the VDP2
 *  @return The registers from 0x25F80000 (TVMD) to 0x25F8011E: index = (address - 0x25F80000) / 2
 *  @remarks jo_vdp2_get_registers()[(0x25F800E2 - 0x25F80000) / 2]: SDCTL (shadow control)
 */
const unsigned short    *jo_vdp2_get_registers(void);

/** @brief Give the VDP2 back to the engine after the game wrote its registers and its VRAM by itself (a video in full
 *  screen): the registers again as the engine set them (at the next VBLANK), the VRAM cleared,
 *  the font of jo_printf() and the back screen color drawn again
 *  @remarks The backgrounds of the game are lost (their places in the VRAM stay reserved): the game sets them again. The
 *  color RAM is not changed
 */
void                    jo_vdp2_restore(void);

/*
** Frame buffer
*/

/** @brief Show a frame buffer: a bitmap of NBG0 in the whole VRAM of the VDP2, that the CPUs draw (a video, a software
 *  renderer, an effect drawn pixel by pixel). The other backgrounds are hidden (their VRAM is overwritten)
 *  @param bits16 true: 32768 colors (jo_color, the screens of 320 and 352 pixels: 512 pixels per line, 256 or 512 lines),
 *  false: 256 colors of a palette (8 bits, all the screens: 512 or 1024 pixels per line; the 640 and 704 pixels screens
 *  read 8 bits per pixel at most)
 *  @param palette_id The palette of the 256 colors (jo_create_palette(), 0 to 7), ignored in 32768 colors
 *  @param pitch Bytes per line (JO_NULL: not wanted): 1024 in 32768 colors, 512 or 1024 in 256 colors
 *  @return The pixel (0, 0) (VRAM), JO_NULL if the screen can't have it (32768 colors in 640 or 704 pixels)
 *  @remarks The bitmap is cleared (black). It is shown from the next VBLANK, the size of the screen at the call:
 *  change the resolution first (jo_core_set_screen_resolution())
 *  @remarks The VDP2 reads NBG0 in 4 (16 bits) or 2 (8 bits) of the 8 accesses of each bank: the others are free for the
 *  CPUs. Write 32 bits at once (2 pixels of 16 bits, 4 of 8 bits): the VRAM is on the B bus (slow)
 *  @remarks jo_printf() writes nothing meanwhile (its text is in the VRAM). The sprites and the 3D of the VDP1 are shown
 *  over the frame buffer (a HUD); jo_vdp2_set_sprite_priorities(0, 0, 0, 0) hides them
 *  @remarks No double buffer (the VRAM is full in 512 lines): draw the lines after the beam, or accept a tear
 */
void                    *jo_vdp2_start_framebuffer(const bool bits16, const int palette_id, int * const pitch);

/** @brief Hide the frame buffer (jo_vdp2_start_framebuffer()): the registers of the engine again, the VRAM cleared, the
 *  font of jo_printf() and the back screen color drawn again (see jo_vdp2_restore()): the game sets its backgrounds again
 */
void                    jo_vdp2_stop_framebuffer(void);

/*
██████╗  ██████╗ ████████╗ █████╗ ████████╗██╗ ██████╗ ███╗   ██╗
██╔══██╗██╔═══██╗╚══██╔══╝██╔══██╗╚══██╔══╝██║██╔═══██╗████╗  ██║
██████╔╝██║   ██║   ██║   ███████║   ██║   ██║██║   ██║██╔██╗ ██║
██╔══██╗██║   ██║   ██║   ██╔══██║   ██║   ██║██║   ██║██║╚██╗██║
██║  ██║╚██████╔╝   ██║   ██║  ██║   ██║   ██║╚██████╔╝██║ ╚████║
╚═╝  ╚═╝ ╚═════╝    ╚═╝   ╚═╝  ╚═╝   ╚═╝   ╚═╝ ╚═════╝ ╚═╝  ╚═══╝

RBG0 driven by the game: 3D shapes drawn by the VDP2, without the VDP1 and without any work per pixel for the CPUs.

The VDP2 computes the texel of each pixel of RBG0 as: move + depth x direction of the pixel (turned by a matrix). The depth
is read in a table. A shape whose depths never change on the screen (a ball that turns, a round tunnel seen from its axis, a
floor with 1 depth per line) has a table made once, by a tool: its motion is a matrix and a move, a few numbers per frame.
Without table, RBG0 draws flat faces seen without perspective.
*/

/** @brief Rotation parameters, as the VDP2 reads them (16.16 numbers, their 6 low bits are not used). The texel of the pixel
 *  (h, v) is: mx + cx + depth x (matrix[0] x (h - px) + matrix[1] x (v - py) - matrix[2] x pz) for a texture column, my, cy and
 *  matrix[3] to matrix[5] for its line (with cx = px, cy = py, dx = dyst = 1)
 *  @remarks jo_vdp2_rotation_init(), then jo_vdp2_rotation_set_axes() fill them: the fields are for the special cases
 */
typedef struct
{
    /** @brief First pixel of the screen */
    int                             xst;
    int                             yst;
    int                             zst;
    /** @brief Its change per line, and per pixel */
    int                             dxst;
    int                             dyst;
    int                             dx;
    int                             dy;
    /** @brief The matrix: between -8 and 8 */
    int                             matrix[6];
    /** @brief The eye (pixels), then the center of the rotation */
    short                           px;
    short                           py;
    short                           pz;
    short                           pad0;
    short                           cx;
    short                           cy;
    short                           cz;
    short                           pad1;
    int                             mx;
    int                             my;
    /** @brief The depth without table */
    int                             kx;
    int                             ky;
    /** @brief First depth in the table (its index), then the change of this index per line and per pixel */
    unsigned int                    kast;
    unsigned int                    dkast;
    unsigned int                    dkax;
    unsigned int                    pad2[8];
}                                   jo_vdp2_rotation_parameter;

/** @brief Which of the 2 rotation parameters draws a pixel of RBG0 */
typedef enum
{
    /** @brief Always A */
    JO_VDP2_ROTATION_ONLY_A,
    /** @brief B where the depth of A is JO_VDP2_NO_DEPTH. The depths of B are read once per line (a floor) */
    JO_VDP2_ROTATION_B_WITHOUT_DEPTH,
    /** @brief B inside the window 0 or 1, A around it (jo_vdp2_set_window_lines()). A and B can have a depth per pixel */
    JO_VDP2_ROTATION_B_IN_WINDOW_0,
    JO_VDP2_ROTATION_B_IN_WINDOW_1
}                                   jo_vdp2_rotation_split;

/** @brief A depth: a number with JO_VDP2_DEPTH_SHIFT bits after the point (- 16 to 15.99, on 15 bits), or no pixel */
# define JO_VDP2_DEPTH_SHIFT        (10)
# define JO_VDP2_NO_DEPTH           (0x8000)

/** @brief A depth of 32 bits with its line color (see jo_vdp2_rotation_screen.long_depths)
 *  @param DEPTH Depth (16.16, - 128 to 127.99)
 *  @param COLOR 0 to 127: added to the color given to jo_vdp2_set_line_color() (a multiple of 128 in the color RAM)
 *  @remarks The color is the one of the line color screen under this pixel of RBG0: jo_vdp2_enable_line_color(JO_RBG0_SCREEN),
 *  then a blend of RBG0 (JO_VDP2_BLEND_ADD: a mist or a light added, JO_VDP2_BLEND_RATIO: the same ratio everywhere)
 */
# define JO_VDP2_LONG_DEPTH(DEPTH, COLOR)   (((unsigned int)(COLOR) << 24) | ((unsigned int)(DEPTH) & 0x00FFFFFF))
# define JO_VDP2_NO_LONG_DEPTH              (0x80000000)
/** @brief The depth in a long depth, without its color */
# define JO_VDP2_LONG_DEPTH_MASK            (0x00FFFFFF)

/** @brief What RBG0 shows. Each data has its own bank of the VRAM (A0, A1 or B0, whole: see jo_vdp2_malloc_bank()) */
typedef struct
{
    /** @brief Without map: bitmaps of 512 x 256 pixels in 256 colors at the start of a bank, for the parameters A and B (the
     *  same one, or 2 banks). With a map: the cells (256 colors), the same ones for A and B */
    const void                      *texture_a;
    const void                      *texture_b;
    /** @brief true: the cells go on in the bank after the one of texture_a (A0 then A1, or B0 then B1: 512 x 512 pixels). The same without
     *  map: a bitmap of 512 x 512 pixels */
    bool                            texture_in_2_banks;
    /** @brief JO_NULL, or pages of 64 x 64 cells (jo_vdp2_map_entry()), one under the other. In B0 or A0 with the text of
     *  jo_printf(): the VDP2 reads maps in 2 banks at most, A0 or B0, and A1 or B1 (the map of the text is in B1) */
    const unsigned short            *map;
    /** @brief JO_NULL, or the pages of the parameters B, in the bank of map (as many pages) */
    const unsigned short            *map_b;
    /** @brief true: cells of 16 x 16 pixels (jo_vdp2_large_map_entry()), the pages have 32 x 32 of them */
    bool                            large_cells;
    /** @brief 1, 4: one under the other, a texture of 2048 lines, or 16: 4 x 4 pages, a texture of 2048 x 2048 pixels */
    int                             map_pages;
    /** @brief With a map. true: cells of 16 colors (4096 cells in a bank: 512 x 512 pixels, each one with 16 of the colors of
     *  the palette, see jo_vdp2_map_entry()), false: 256 colors */
    bool                            colors16;
    /** @brief Palette of the texture (jo_create_palette()) */
    int                             palette_id;
    /** @brief JO_NULL, or an address in the bank of the tables of the depths (jo_vdp2_rotation_set_depths()) */
    const unsigned short            *depths;
    jo_vdp2_rotation_split          split;
    /** @brief true: the depths are only for the columns of the texture, its lines are linear (kx and ky of the parameters are 1).
     *  The columns are then free on each pixel: a globe that turns around its axis, a cylinder */
    bool                            depths_for_columns;
    /** @brief true: the depths are 32 bits numbers with a line color (JO_VDP2_LONG_DEPTH(), jo_vdp2_rotation_set_long_depths()):
     *  a fog, a light by pixel. depths is then an address in the bank of these numbers */
    bool                            long_depths;
    /** @brief true: the long depths go on in the bank after the one of depths (A0 then A1, or B0 then B1: 65536 of them) */
    bool                            depths_in_2_banks;
    /** @brief true: the entries of the map have 32 bits (JO_VDP2_LONG_MAP_ENTRY()): 16384 cells or more, and with colors16 the 128 groups of 16 colors of
     *  the color RAM (palette_id is not used). A page has 16 KB */
    bool                            long_map;
    /** @brief true: what is outside the 512 x 512 first pixels of the parameters A is transparent (the texture is repeated by default) */
    bool                            not_repeated;
}                                   jo_vdp2_rotation_screen;

/** @brief An entry of a map of 32 bits (jo_vdp2_rotation_screen.long_map)
 *  @param CELL Its place in the VRAM: in cells of 16 colors (32 bytes)
 *  @param PALETTE 0 to 127: a group of 16 colors, or a palette x 16
 */
# define JO_VDP2_LONG_MAP_ENTRY(CELL, PALETTE)  (((unsigned int)(PALETTE) << 16) | (unsigned int)(CELL))

/** @brief Keep a whole bank of the VRAM (128 KB) for the game: the other blocks of the engine go in the other banks
 *  @param bank 0 (A0), 1 (A1) or 2 (B0): A0 before A1 (B1 has the text of jo_printf(), and jo_vdp2_malloc(JO_VDP2_RAM_USER))
 *  @return Address of the bank, JO_NULL if something is already in it: call it at the start, before the backgrounds
 *  @remarks jo_vdp2_free() gives it back. The last 2 bytes of A1 hold the color of the back screen
 */
void                    *jo_vdp2_malloc_bank(const int bank);

#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT
/** @brief Give the VRAM of jo_printf() (16 KB of the bank B1, its font and its map) to jo_vdp2_malloc(): the whole bank is then free, in one block
 *  @remarks For a game without room for the text of the VDP2 (its text is made of sprites: jo_font_create_printf()). jo_printf() writes nothing
 *  any more, NBG0 is hidden. Call it before the blocks of the game. The error screens take their memory back
 */
void                    jo_vdp2_free_printf(void);
/** @brief The font and the map of jo_printf() again, over the blocks of the game (Internal usage: the error screens) */
void                    __jo_vdp2_restore_printf(void);
#endif

/** @brief Show RBG0 with the data of the game (in the place of jo_vdp2_enable_rbg0())
 *  @param screen What it shows
 *  @return false if the memory of the VDP2 is full
 *  @remarks Set its parameters with jo_vdp2_set_rotation(), its priority with jo_core_set_screens_order() or its window as for the
 *  other screens, then display it with jo_set_displayed_screens()
 */
bool                    jo_vdp2_enable_rotation_screen(const jo_vdp2_rotation_screen * const screen);

/*
** RBG0 and RBG1 at the same time: 2 planes of rotation, one over the other
**
** The VDP2 shows then only them and the sprites: no NBG screen, so no jo_printf(). They take the 4 banks of the VRAM. RBG0 has a depth and
** a color to add for each column of the screen, RBG1 a depth for each line. It is what a maze needs: walls, then a floor and a ceiling,
** with an exact perspective (Samples/demo - VDP2 maze)
*/

/** @brief Columns with a depth for RBG0, lines with a depth for RBG1 */
# define JO_VDP2_PAIR_COLUMNS       (320)
# define JO_VDP2_PAIR_LINES         (256)
/** @brief The picture of RBG0, repeated */
# define JO_VDP2_PAIR_WIDTH         (512)
# define JO_VDP2_PAIR_HEIGHT        (256)

/** @brief RBG1: 2048 x 2048 texels, 4 x 4 pages of 64 x 64 cells (or 32 x 32 large cells), repeated */
typedef struct
{
    /** @brief The cells: in the bank B0. The first one is best left empty */
    const void              *cells;
    /** @brief The pages, line by line (several times the same one if needed): in B1. jo_vdp2_map_entry() for each cell
     *  (jo_vdp2_large_map_entry() for a large cell), a page aligned on its size (8 KB, 2 KB for large cells) */
    const unsigned short    *pages[16];
    /** @brief true: cells of 16 colors (the palette of an entry: a group of 16 colors of palette_id), false: 256 colors */
    bool                    colors16;
    int                     palette_id;
    /** @brief true: cells of 16 x 16 pixels (4 cells) */
    bool                    large_cells;
}                           jo_vdp2_rotation_plane;

/** @brief Show RBG0 and RBG1
 *  @param picture RBG0: JO_VDP2_PAIR_WIDTH x JO_VDP2_PAIR_HEIGHT pixels of 256 colors, in the bank A0 (jo_vdp2_malloc_bank()). Its pixels 0
 *  show RBG1
 *  @param palette_id Its palette
 *  @param back RBG1
 *  @return false if there is no more VRAM
 *  @remarks The bank A1 must be free: it is for the depths. The priority of RBG1 is the one of JO_NBG0_SCREEN
 *  @remarks No normal screen is displayed with them: no jo_printf() (see jo_font_create_printf()), no bitmap
 */
bool                    jo_vdp2_enable_rotation_pair(const unsigned char * const picture, const int palette_id, const jo_vdp2_rotation_plane * const back);

/** @brief Hide RBG0 and RBG1: the normal screens can be displayed again */
void                    jo_vdp2_disable_rotation_pair(void);

/** @brief The rotation parameters of RBG0 and RBG1 for the frame
 *  @param front Parameters of RBG0 (its depths are the ones of jo_vdp2_set_pair_columns(): this function sets them)
 *  @param back Parameters of RBG1 (jo_vdp2_set_pair_lines())
 */
void                    jo_vdp2_set_pair_rotation(jo_vdp2_rotation_parameter * const front, jo_vdp2_rotation_parameter * const back);

/** @brief The depths of RBG0 for the frame
 *  @param depths JO_VDP2_PAIR_COLUMNS numbers: JO_VDP2_LONG_DEPTH() (its color: see jo_vdp2_set_depth_colors())
 *  @param height Texels of the picture seen over and under the middle of the screen (half of a wall). Farther, a column shows only RBG1:
 *  the picture is repeated, a far wall would be seen again over itself
 *  @remarks The part cut is a multiple of 1 / 8 of the screen: a wall of 128 texels, eyes in its middle, is right until a depth of 6.0
 */
void                    jo_vdp2_set_pair_columns(const unsigned int * const depths, const int height);

/** @brief The depths of RBG1
 *  @param depths JO_VDP2_PAIR_LINES numbers: JO_VDP2_LONG_DEPTH() (without color), or JO_VDP2_NO_LONG_DEPTH
 */
void                    jo_vdp2_set_pair_lines(const unsigned int * const depths);

/** @brief Before the CPU writes in the memory of the VDP2 or of the VDP1 at an address (not needed for the functions of the engine), while the slave CPU can
 *  copy there with the SCU DMA (the commands of a frame): on a console, words are lost when both use the bus. It waits
 *  for the end of a copy (about 0.1 ms), the next one waits for jo_vdp2_end_access()
 *  @remarks Already done in a VBLANK callback. For a short time: no wait for a VBLANK or for the slave CPU before jo_vdp2_end_access()
 */
void                    jo_vdp2_begin_access(void);

/** @brief After jo_vdp2_begin_access() */
void                    jo_vdp2_end_access(void);

/** @brief 2 banks of depths, a table in each one: the VDP2 reads only the one displayed, the CPUs write in the other one at full speed
 *  @param bank The bank of the table of the frame (0 to 2: A0, A1, B0), or -1: none, before other data is written in both (RBG0 not displayed)
 *  @remarks After jo_vdp2_enable_rotation_screen() with depths_in_2_banks. Applied with the image of the frame
 */
void                    jo_vdp2_rotation_show_depth_bank(const int bank);

/** @brief Change the side of the window where the parameters B are (jo_vdp2_enable_rotation_screen() with a split by window)
 *  @param window JO_VDP2_WINDOW_0 or JO_VDP2_WINDOW_1
 *  @param area JO_VDP2_WINDOW_SHOW_INSIDE (as after jo_vdp2_enable_rotation_screen()) or JO_VDP2_WINDOW_SHOW_OUTSIDE
 *  @remarks Called by a callback of jo_core_run(): applied with the window and the parameters of the frame
 */
void                    jo_vdp2_set_rotation_window(const int window, const jo_vdp2_window_area area);

/** @brief The planes of a rotation parameter */
# define JO_VDP2_ROTATION_PLANES                 (16)

/** @brief The page of each plane of a rotation parameter (4 lines of 4 planes of 512 x 512 pixels): the same page can come several times, with
 *  another palette for its cells in another page (the same floor in the light and in the shadow)
 *  @param parameter 0: A, 1: B
 *  @param pages Pages of 64 x 64 entries (jo_vdp2_map_entry()), all of them in the bank of jo_vdp2_rotation_screen.map
 *  @remarks After jo_vdp2_enable_rotation_screen() with a map of 1 page
 */
void                    jo_vdp2_set_rotation_planes(const int parameter, const unsigned short * const pages[JO_VDP2_ROTATION_PLANES]);

/** @brief The size of the planes of a rotation parameter: a bigger picture before it is repeated (2048 x 2048 pixels with 1 page)
 *  @param parameter 0: A, 1: B
 *  @param pages 1, 2 (side by side: 4096 x 2048) or 4 (2 lines of 2 pages, one after the other in the VRAM: 4096 x 4096)
 *  @remarks After jo_vdp2_enable_rotation_screen(), then jo_vdp2_set_rotation_planes() with the first page of each plane, aligned on the size
 *  of the plane (a page: 8 KB, 2 KB with large cells)
 */
void                    jo_vdp2_set_rotation_plane_pages(const int parameter, const int pages);

/** @brief Hide the screen of jo_vdp2_enable_rotation_screen(): RBG0 is again the one of jo_vdp2_enable_rbg0() */
void                    jo_vdp2_disable_rotation_screen(void);

/** @brief The VDP2 reads the frame buffer of the VDP1 with the rotation parameters A: the whole image of the VDP1 (sprites and
 *  polygons) turns and zooms, without any work for the CPUs and the VDP1. Its motion can go on between 2 frames of the 3D
 *  @return false if the memory of the VDP2 is full
 *  @remarks A shock, a drunken camera, a view that leans in a turn. The scroll screens don't turn, except RBG0 with the same
 *  parameters. The image is the one of the screen: zoom it to hide its corners (jo_vdp2_fit_frame_buffer())
 *  @warning RBG0 must be displayed (jo_set_displayed_screens()), even empty behind the image: the VDP2 reads its parameters
 *  only then. 320 and 352 pixels screens only. The rotation parameters are the ones of the RBG0 functions: not with
 *  jo_vdp2_enable_rbg0()
 *  @remarks A frame rate of 1: the VDP1 erases a frame buffer read this way in the VBLANK only (not all its lines), the engine
 *  clears it with a polygon as at the other frame rates (jo_3d_set_frame_clear()), about 4 ms of VDP1 time
 */
bool                    jo_vdp2_enable_frame_buffer_rotation(void);

/** @brief The image of the VDP1 is displayed as it is drawn again */
void                    jo_vdp2_disable_frame_buffer_rotation(void);

/** @brief Turn and zoom the image of the VDP1 around a point
 *  @param angle Angle (positive: the image turns to the left)
 *  @param step Pixels of the image from a pixel of the screen to the next one: JO_FIXED_1, JO_FIXED_1 / 2: twice larger
 *  @param x Point of the screen that does not move
 *  @param y (the same)
 *  @param move_x The pixels of the image go to the right (16.16)
 *  @param move_y The pixels of the image go down
 *  @remarks In a callback of jo_core_run(): with the image of the frame. In a VBLANK callback: at the next VBLANK
 */
void                    jo_vdp2_rotate_frame_buffer(const jo_angle angle, const jo_fixed step, const int x, const int y,
                                                    const jo_fixed move_x, const jo_fixed move_y);

/** @brief The largest step without empty corners for an angle, around the middle of the screen
 *  @param angle Angle
 *  @return Step for jo_vdp2_rotate_frame_buffer()
 */
jo_fixed                jo_vdp2_fit_frame_buffer(const jo_angle angle);

/** @brief Give the rotation parameters of the frame: applied with its image
 *  @param a Parameters A (JO_NULL: not changed)
 *  @param b Parameters B (JO_NULL: not changed)
 */
void                    jo_vdp2_set_rotation(const jo_vdp2_rotation_parameter * const a, const jo_vdp2_rotation_parameter * const b);

/** @brief The number of the frame the CPUs work on, to give to jo_vdp2_is_frame_displayed() */
unsigned int            jo_vdp2_get_frame(void);

/** @brief Are the changes of the VDP2 made in a frame (rotation parameters, scrolls, windows, colors) applied ?
 *  @param frame Number given by jo_vdp2_get_frame() in this frame
 *  @return true when its image, or a later one, is displayed
 *  @remarks The image is 1 to 3 frames late: a table of the VRAM replaced by another one is still read until then. Write in it
 *  only after it, or the image tears
 */
bool                    jo_vdp2_is_frame_displayed(const unsigned int frame);

/** @brief Rotation parameters without rotation
 *  @param p Parameters
 *  @param center_x Pixel of the screen in front of the eye (the end of a tunnel, the center of a ball)
 *  @param center_y Pixel of the screen in front of the eye
 *  @param focal Distance from the eye to the screen (pixels), 0 for a face without perspective
 */
void                    jo_vdp2_rotation_init(jo_vdp2_rotation_parameter * const p, const int center_x, const int center_y, const int focal);

/** @brief Set the texture seen: the texel of a pixel is eye + depth x (column or line . direction of the pixel)
 *  @param p Parameters (jo_vdp2_rotation_init() first)
 *  @param column Change of the texture column for a move of 1 to the right, to the bottom and forward (from the eye)
 *  @param line Change of the texture line
 *  @param eye_column Texel of the eye (16.16)
 *  @param eye_line Texel of the eye
 *  @remarks For a plane whose texture has the axes U and V in the world: column = (U . right, U . down, U . forward) with the
 *  axes of the camera (jo_3d_orbit_camera_get_axes()), eye_column = U . position of the camera. The numbers of the axes go from
 *  -8 to 7.99 at every angle (an error with JO_DEBUG): with smaller axes, the depths are bigger by the same factor
 */
void                    jo_vdp2_rotation_set_axes(jo_vdp2_rotation_parameter * const p, const jo_vector_fixed * const column,
                                                  const jo_vector_fixed * const line, const jo_fixed eye_column, const jo_fixed eye_line);

/** @brief Change the first pixel and the first depth of the parameters B from the next line of the screen, while it is displayed:
 *  the same shape again under the first one, with its own place and its own depths (the matrix and the move stay the same)
 *  @param xst First pixel of this line (see jo_vdp2_rotation_parameter)
 *  @param yst (the same)
 *  @param kast First depth of this line
 *  @remarks Call it during the line before, from a loop on the line counter (JO_VDP2_VCNT). jo_vdp2_set_rotation() at each frame:
 *  the first values again
 */
void                    jo_vdp2_change_rotation_b(const jo_fixed xst, const jo_fixed yst, const unsigned int kast);

/** @brief Set the depths read by the parameters
 *  @param p Parameters
 *  @param depths The depth of the first pixel of the screen (in the bank given to jo_vdp2_enable_rotation_screen())
 *  @param line_step Depths from a line to the next one
 *  @param pixel_step Depths from a pixel to the next one (JO_FIXED_1, JO_FIXED_1 / 2: a depth for 2 pixels, 0: one per line)
 */
void                    jo_vdp2_rotation_set_depths(jo_vdp2_rotation_parameter * const p, const unsigned short * const depths,
                                                    const int line_step, const jo_fixed pixel_step);

/** @brief A picture in front of the eye, turned and zoomed around the middle of the screen (depths of 1.0 for no zoom)
 *  @param p Parameters (jo_vdp2_rotation_init() first)
 *  @param angle Turn of the picture
 *  @param step Texels for a pixel (JO_FIXED_1: the picture as it is, 2 x JO_FIXED_1: a half of its size)
 *  @param column The texel shown at the middle of the screen (px, py): its column and its line (16.16)
 *  @param line The same
 */
void                    jo_vdp2_rotation_set_picture(jo_vdp2_rotation_parameter * const p, const jo_angle angle, const jo_fixed step,
                                                     const jo_fixed column, const jo_fixed line);

/** @brief The ground (or a ceiling) seen by a camera that turns: the texel of a pixel is the place of the eye + depth x way
 *  @param p Parameters (jo_vdp2_rotation_init() first)
 *  @param yaw Turn of the camera: 0 looks along the lines of the texture (more lines when it goes forward)
 *  @param right Texels for a depth of 1.0: for a pixel to the right
 *  @param down For a pixel down (0: a camera without pitch, or a depth by pixel that holds the pitch)
 *  @param forward For the distance of the screen (focal)
 *  @param column Place of the eye on the texture (16.16)
 *  @param line The same
 *  @remarks The numbers of the matrix go from -8 to 7.99
 */
void                    jo_vdp2_rotation_set_ground(jo_vdp2_rotation_parameter * const p, const jo_angle yaw, const jo_fixed right,
                                                    const jo_fixed down, const jo_fixed forward, const jo_fixed column, const jo_fixed line);

/** @brief Colors of the long depths (JO_VDP2_LONG_DEPTH()) */
# define JO_VDP2_DEPTH_COLORS       (128)

/** @brief The color of each long depth is added to its pixel of RBG0: a mist, a light, a shadow (less light), by pixel
 *  @param colors JO_VDP2_DEPTH_COLORS colors (black: nothing added)
 *  @return false if there is no palette left
 *  @remarks It uses a palette of 256 colors, the line color screen and the blend mode JO_VDP2_BLEND_ADD (the same one for all the
 *  screens). Again with other colors: the mist changes
 */
bool                    jo_vdp2_set_depth_colors(const jo_color * const colors);

/** @brief The colors of the long depths are a light: from none (0) to all of it (JO_VDP2_DEPTH_COLORS - 1)
 *  @param red The light added by the last color (0 to 255)
 *  @param green The same
 *  @param blue The same
 *  @return false if there is no palette left
 *  @remarks See jo_vdp2_set_depth_colors(). Again with another light: a flame that dances, a lamp that goes out
 */
bool                    jo_vdp2_set_depth_light(const int red, const int green, const int blue);

/** @brief The same as jo_vdp2_rotation_set_depths() for depths of 32 bits (jo_vdp2_rotation_screen.long_depths) */
void                    jo_vdp2_rotation_set_long_depths(jo_vdp2_rotation_parameter * const p, const unsigned int * const depths,
                                                         const int line_step, const jo_fixed pixel_step);

/** @brief Show cells of the game in a scroll screen
 *  @param screen JO_NBG0_SCREEN to JO_NBG3_SCREEN
 *  @param cells Any address in the bank of the cells
 *  @param maps The 4 pages of 64 x 64 cells: top left, top right, bottom left, bottom right (they can be the same one)
 *  @param colors16 true: cells of 16 colors (32 bytes), false: 256 colors (64 bytes)
 *  @param palette_id Palette (jo_create_palette())
 *  @remarks See jo_vdp2_map_entry(), and jo_vdp2_move_printf_to_nbg2() before the use of NBG0
 */
void                    jo_vdp2_set_screen_cells(const jo_scroll_screen screen, const void * const cells, const unsigned short * const maps[4],
                                                 const bool colors16, const int palette_id);

/** @brief Show a bitmap of the game of 512 x 256 pixels in a scroll screen
 *  @param screen JO_NBG0_SCREEN or JO_NBG1_SCREEN
 *  @param bitmap Start of a bank (jo_vdp2_malloc_bank())
 *  @param colors16 true: 16 colors (64 KB, the first ones of the palette), false: 256 colors (128 KB)
 *  @param palette_id Palette (jo_create_palette())
 */
void                    jo_vdp2_set_screen_bitmap(const jo_scroll_screen screen, const void * const bitmap, const bool colors16, const int palette_id);

/** @brief The value of a cell in a map
 *  @param cell Address of the cell in the VRAM
 *  @param palette_id 256 colors: the palette. 16 colors: 0 to 15, the group of 16 colors in the palette of the screen
 *  @return Value for the map
 */
static  __jo_force_inline unsigned short    jo_vdp2_map_entry(const void * const cell, const int palette_id)
{
    return ((unsigned short)(palette_id << 12 | (((int)cell >> 5) & 0xFFF)));
}

/** @brief The entry of a map for a large cell (16 x 16 pixels: 4 cells, one after the other: top left, top right, bottom left, bottom
 *  right)
 *  @param cells Address of the 4 cells (a multiple of 128 bytes)
 *  @param palette_id Palette, or group of 16 colors
 *  @return Entry
 */
static  __jo_force_inline unsigned short    jo_vdp2_large_map_entry(const void * const cells, const int palette_id)
{
    return ((unsigned short)(palette_id << 12 | (((int)cells >> 7) & 0xFFF)));
}

/** @brief Show a picture made of cells of 256 colors in a scroll screen: its cells and its map go in the VRAM
 *  @param screen JO_NBG0_SCREEN or JO_NBG1_SCREEN
 *  @param cells The cells (64 bytes each): the first one is shown around the picture, empty most of the time (bytes 0)
 *  @param count Cells count (1024 at most, with the 64 KB of the map entries: less than a bank)
 *  @param numbers The number of the cell of each place, line by line (JO_NULL: 0, 1, 2...)
 *  @param width Cells per line (64 at most)
 *  @param height Lines of cells (64 at most)
 *  @param palette_id Palette (jo_create_palette())
 *  @return The map (64 x 64 entries, jo_vdp2_map_entry()): the game can change it. JO_NULL if the VRAM is full
 *  @remarks The map is repeated: a scroll of 512 pixels shows the same picture
 */
unsigned short          *jo_vdp2_show_cells(const jo_scroll_screen screen, const void * const cells, const int count,
                                            const unsigned short * const numbers, const int width, const int height, const int palette_id);

/** @brief The text of jo_printf() is shown by NBG2: NBG0, the screen that can zoom and scroll by lines, is free for the game
 *  @remarks Once, at the start. The priority of NBG2 is the one NBG0 had
 */
void                    jo_vdp2_move_printf_to_nbg2(void);

/** @brief A line of NBG0 or NBG1 (16.16) */
typedef struct
{
    /** @brief The texel of the first pixel of the line */
    int                             x;
    int                             y;
    /** @brief Texels from a pixel to the next one (8 bits after the point) */
    int                             zoom;
}                                   jo_vdp2_line_position;

/** @brief Place and zoom each line of a scroll screen: a floor, a road, a face without perspective, a tube
 *  @param screen JO_NBG0_SCREEN or JO_NBG1_SCREEN
 *  @param lines The lines of the screen, from the top (JO_NULL: back to a scroll screen without lines)
 *  @param count Lines count (JO_VDP2_LINE_POSITIONS at most; the lines after them are not changed)
 *  @param max_zoom The largest zoom of the lines: 1 in all cases, 2 with 16 or 256 colors, 4 with 16 colors. Over 1, the VDP2
 *  reads more: JO_FIXED_1 when no line needs it
 *  @return false if the memory of the VDP2 is full
 *  @remarks Copied, and applied with the image of the frame: call it at each frame where a line changes
 *  @remarks A line reads 1 line of the picture: see jo_vdp2_set_column_scroll() for a slope
 */
bool                    jo_vdp2_set_line_positions(const jo_scroll_screen screen, const jo_vdp2_line_position * const lines, const int count,
                                                   const jo_fixed max_zoom);
# define JO_VDP2_LINE_POSITIONS     (256)

/** @brief Add a vertical scroll to each column of 8 pixels of NBG0 (with the one of the lines: a slope)
 *  @param columns A scroll for each column, from the left (16.16), JO_NULL: no more columns
 *  @param count Columns count (JO_VDP2_COLUMNS at most: the ones of the screen and 2 more)
 *  @return false if the memory of the VDP2 is full
 *  @remarks Copied, and applied with the image of the frame, as jo_vdp2_set_line_positions()
 *  @warning The table is in the bank B1, with the text of jo_printf()
 */
bool                    jo_vdp2_set_column_scroll(const int * const columns, const int count);
# define JO_VDP2_COLUMNS            (48)

#ifdef __cplusplus
}
#endif

#endif /* !__JO_VDP2_H__ */

/*
** END OF FILE
*/
