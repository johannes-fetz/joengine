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
/** @file internal/vdp1_command_pipeline.h
 *  @author Johannes Fetz
 *
 *  @brief VDP1 command pipeline: internal functions of the engine (see jo/vdp1_command_pipeline.h)
 *  @warning Not part of the API: only for the source files of the engine (included after jo/vdp1_command_pipeline.h). The games
 *  include jo/jo.h, which doesn't include this file
 *  @bug No known bugs.
 */

#ifndef __JO_INTERNAL_VDP1_COMMAND_PIPELINE_H__
# define __JO_INTERNAL_VDP1_COMMAND_PIPELINE_H__

/** @brief 3D windows (internal usage) */
extern jo_vdp1_window       __jo_vdp1_windows[JO_VDP1_WINDOW_COUNT];

/** @brief Only the off screen window (JO_VDP1_OFF_SCREEN_WINDOW) draws beyond the screen: the system clipping of the
 *  other windows stays on the screen, whatever the system clipping area (Internal usage: the transparency layer)
 *  @param only true: the other windows on the screen, false: the system clipping area for all (default)
 */
void                        __jo_vdp1_set_off_screen_window(const bool only);

/** @brief The image drawn is wider than the screen: all the windows, the drawing area and the erase take its width, the
 *  center of the projection is its middle (Internal usage, see jo/smooth_camera.h)
 *  @param pixels Pixels more than the width of the screen (a multiple of 8), 0: the image of the screen
 */
void                        __jo_vdp1_set_extra_width(const int pixels);

/** @brief The right of the area where a window draws (system clipping, the screen at most but for the off screen window
 *  when only it draws beyond the screen: see __jo_vdp1_set_off_screen_window())
 *  @param window Window
 *  @return Right (pixels)
 */
short                       __jo_vdp1_window_area_right(const int window);

/** @brief The bottom of the area where a window draws (see __jo_vdp1_window_area_right())
 *  @param window Window
 *  @return Bottom (pixels)
 */
short                       __jo_vdp1_window_area_bottom(const int window);

/** @brief Initialize the VDP1 (internal usage) */
void                        __jo_vdp1_init(void);

/** @brief Sort the commands of the frame and copy them into the VDP1 VRAM (internal usage) */
void                        __jo_vdp1_end_frame(void);

/** @brief Copy from the high work RAM to the VRAM of the VDP1 or of the VDP2 with the SCU DMA, about 6 times faster than a CPU (both CPUs wait for the
 *  bus). By any CPU: it waits for the commands sent to the VDP1 by the other one (the same DMA level). Multiples of 4 bytes
 */
void                        __jo_scu_dma_copy_to_vram(const void * const src, void * const dest, const unsigned int size);

/** @brief Parts to copy together by the SCU DMA (its indirect mode) */
# define JO_VRAM_COPY_PARTS         (84)
/** @brief Bytes of a list at most: the VBLANK interrupt is taken between 2 lists. Each start costs a part of a line: with 8 KB, 4 to 5 lines of the 39 of
 *  the VBLANK in NTSC */
# define JO_VRAM_COPY_LIST_BYTES    (32768u)
/** @brief The size of the parts of a list rounded up to a power of 2: a list anywhere else freezes a console, no emulator shows it */
# define JO_VRAM_COPY_ALIGNMENT     (1024)
_Static_assert(JO_VRAM_COPY_PARTS * JO_SCU_DMA_INDIRECT_WORDS * sizeof(unsigned int) <= JO_VRAM_COPY_ALIGNMENT, "The parts of a list after its alignment");
typedef struct
{
    /** @brief For each part: bytes, address in the VRAM, address in the high work RAM (with JO_SCU_DMA_INDIRECT_END for the last one). The SCU reads
     *  it: in the high work RAM, on a multiple of its size */
    unsigned int            parts[JO_VRAM_COPY_PARTS][JO_SCU_DMA_INDIRECT_WORDS];
    unsigned int            count;
    unsigned int            bytes;
}                           __attribute__((aligned(JO_VRAM_COPY_ALIGNMENT))) __jo_vram_copy_list;

/** @brief Copy lists of parts in the VRAM of the VDP2, like __jo_scu_dma_copy_to_vram() (Internal usage)
 *  @param lists Lists (see __jo_vram_copy_add())
 *  @param count Count of them
 */
void                        __jo_scu_dma_copy_lists_to_vram(const __jo_vram_copy_list * const lists, const int count);

/** @brief The lines of the VBLANK that a copy of lists takes on a console (Internal usage) */
int                         __jo_scu_dma_get_copy_lines(const __jo_vram_copy_list * const lists, const int count);

/** @brief The same in the VBLANK-IN interrupt (see __jo_core_copy_vblank) (Internal usage)
 *  @return false: nothing is copied. The program interrupted uses the B-bus, or there is no time for all of them in this VBLANK
 */
bool                        __jo_scu_dma_copy_lists_in_interrupt(const __jo_vram_copy_list * const lists, const int count);

/** @brief Add a part to lists (Internal usage)
 *  @param list The last list, its count is 0 for the first part
 *  @return The last list now
 */
__jo_vram_copy_list         *__jo_vram_copy_add(__jo_vram_copy_list *list, const void * const src, void * const dest, unsigned int size);

/** @brief Copy a texture in the VDP1 VRAM with the SCU DMA, finished when the function returns (internal usage)
 *  @param src Pixels in the high work RAM (the SCU DMA can't read the low work RAM)
 *  @param dest Address in the VDP1 VRAM
 *  @param size Bytes
 *  @return false: nothing copied (not in the high work RAM, or not a multiple of 4 bytes)
 *  @remarks Master CPU, not from an interrupt. About 5 times faster than the DMA controller of the CPU, and the VDP1 waits
 *  less: it doesn't draw while its VRAM is written
 */
bool                        __jo_vdp1_copy_texture(const void * const src, void * const dest, const unsigned int size);
/** @brief A frame of the game starts (internal usage, the master CPU after the VBLANK it waited for): the table of the
 *  frame is sent in its last field at the earliest (a frame rate of 2 or more, see __jo_vdp1_end_frame()) */
void                        __jo_vdp1_frame_start(void);

/** @brief Display the last complete command table (internal usage, called during VBLANK-IN, as early as possible: the
 *  VBLANK erase of the manual change mode must be requested in the first line of the VBLANK) */
void                        __jo_vdp1_vblank(void);

/** @brief End of the VBLANK erase requested by __jo_vdp1_vblank() (internal usage, called during VBLANK-OUT) */
void                        __jo_vdp1_vblank_out(void);

/** @brief Number of the frame being built (internal usage): the VDP2 changes that must match the image of this frame are
 *  kept with this number and applied when it is displayed (see __jo_vdp1_displayed_frame_changed())
 *  @return Frame number (it increases at each frame)
 */
unsigned int                __jo_vdp1_frame_tag(void);

/** @brief Wait until the VDP1 has taken the preceding command table before reusing double-buffered data.
 *  @param frame Number of the frame being built when the update was scheduled
 */
void                        __jo_vdp1_wait_previous_table(const unsigned int frame);

/** @brief Called during the VBLANK, after __jo_vdp1_vblank() (internal usage, a VBLANK callback): the image of an other
 *  frame is displayed from this field
 *  @param tag Output: number of the frame displayed (see __jo_vdp1_frame_tag())
 *  @return true if the frame displayed changes at this VBLANK
 */
bool                        __jo_vdp1_displayed_frame_changed(unsigned int * const tag);

/** @brief Number of the last frame given to the VDP1 (internal usage): at the VBLANK where the frame displayed changes (see
 *  __jo_vdp1_displayed_frame_changed()), the frame drawn from the end of this VBLANK
 */
unsigned int                __jo_vdp1_drawn_frame_tag(void);

/** @brief The cells of jo_vdp1_row_span: 8 pixels */
# define JO_VDP1_SPAN_SHIFT (3)

/** @brief The part of a row that the commands of the off screen window draw in (internal usage): from the cell first to the
 *  cell before end, end 0: nothing */
typedef struct
{
    unsigned char           first;
    unsigned char           end;
}                           jo_vdp1_row_span;

/** @brief Function called when a frame is sent to the VDP1, with the parts of the rows that its off screen window draws in
 *  (internal usage: the transparency layer copies only them)
 *  @param tag Number of the frame (see __jo_vdp1_frame_tag())
 *  @param rows JO_VDP1_OFF_SCREEN_ROWS rows from the top of the frame buffer (valid during the call)
 *  @remarks Called by the slave CPU when it sends the frame
 */
typedef void                (*jo_vdp1_off_screen_drawn)(const unsigned int tag, const jo_vdp1_row_span * const rows);

/** @brief Set the function called with the parts of the off screen window drawn by each frame (internal usage)
 *  @param drawn Function, JO_NULL: none
 *  @param left The left of the first cell of the rows (pixels of the frame buffer)
 */
void                        __jo_vdp1_set_off_screen_drawn(const jo_vdp1_off_screen_drawn drawn, const int left);

/** @brief Rows of the off screen window (see jo_vdp1_off_screen_drawn) */
# define JO_VDP1_OFF_SCREEN_ROWS    (256)

/** @brief Allocate a command for the current frame (internal usage)
 *  @param z Depth used to sort the commands (bigger = farther)
 *  @return Command or JO_NULL if the table is full
 */
jo_vdp1_command             *__jo_vdp1_add_command(const jo_fixed z);

/** @brief Reserve commands for the current frame (internal usage)
 *  @param count Wanted command count
 *  @param keys Output: depth keys of the reserved commands (see __jo_vdp1_sort_key())
 *  @param reserved Output: reserved command count (less than count if the table is full)
 *  @return First reserved command
 *  @remarks The commands are added by __jo_vdp1_commit_commands(). link must be set to 0.
 */
jo_vdp1_command             *__jo_vdp1_reserve_commands(const unsigned int count, unsigned short **keys, unsigned int *reserved);

/** @brief Add the first commands reserved by __jo_vdp1_reserve_commands() to the frame, their windows written by the caller
 *  (internal usage: the slave CPU copies its commands, see jo_3d_slave_end())
 *  @param used Command count
 *  @return The windows of the commands (to write)
 */
unsigned short              *__jo_vdp1_commit_commands_without_window(const unsigned int used);

/** @brief Add the first commands reserved by __jo_vdp1_reserve_commands() to the frame (internal usage)
 *  @param used Command count
 */
void                        __jo_vdp1_commit_commands(const unsigned int used);

/** @brief Depth key of a command (internal usage)
 *  @param z Depth (bigger = farther)
 *  @return Key used to sort the commands
 */
static  __jo_force_inline unsigned short __jo_vdp1_sort_key(const jo_fixed z)
{
    int                     key;

    key = JO_FIXED_TO_INT(z) + __jo_vdp1_depth_bias;
    if (key < 0)
        return (0);
    if (key > JO_VDP1_MAX_KEY)
        return (JO_VDP1_MAX_KEY);
    return ((unsigned short)key);
}

#ifdef JO_COMPILE_WITH_3D_STEREO_SUPPORT

/** @brief A pass over the commands of a frame before their copy into the VRAM (internal usage: the stereoscopy, see
 *  jo/stereo.h), on the CPU that copies them (the slave CPU when it runs)
 *  @param commands The commands of the frame
 *  @param windows The window of each command
 *  @param count Command count
 */
typedef void                (*jo_vdp1_frame_pass)(jo_vdp1_command * const commands, const unsigned short * const windows,
                                                  const unsigned int count);

/** @brief The pass of the next frames, JO_NULL: none (internal usage) */
extern jo_vdp1_frame_pass   __jo_vdp1_frame_pass;

/** @brief Horizontal shift of the local coordinates of each window, added at the end of the frame (internal usage: the
 *  images of the 2 eyes moved apart, see jo/stereo.h) */
extern short                __jo_vdp1_window_shift_x[JO_VDP1_WINDOW_COUNT];

/** @brief Allocate the first command drawn in the current window (internal usage): the farthest depth, before the commands
 *  of the same depth added after it
 *  @return Command (its link and gouraud table 0) or JO_NULL if the table is full
 */
jo_vdp1_command             *__jo_vdp1_add_first_command(void);

#endif /* !JO_COMPILE_WITH_3D_STEREO_SUPPORT */

/** @brief Right of the system clipping area (internal usage) */
extern short                __jo_vdp1_system_clip_right;

/** @brief Bottom of the system clipping area (internal usage) */
extern short                __jo_vdp1_system_clip_bottom;

/** @brief Fill the drawing part of a command from a sprite attribute (internal usage)
 *  @param cmd VDP1 command
 *  @param attr Sprite attribute
 *  @return true if the command is textured
 *  @remarks The coordinates are not set
 */
bool                        __jo_vdp1_set_attribute(jo_vdp1_command *cmd, const jo_vdp1_sprite_attribute *attr);

/** @brief Near clipping distance (internal usage)
 *  @return Projection distance divided by 2^display level (Q16.16)
 *  @remarks Polygons and sprites nearer than this distance are not displayed
 */
static  __jo_force_inline jo_fixed __jo_vdp1_near_clip(void)
{
    return (__jo_vdp1_near_z);
}

/** @brief Draw a sprite on the screen (internal usage)
 *  @param pos Position relative to the center of the current window, depth and scale (scale_x, negative scale: perspective scale)
 *  @param attr Sprite attribute
 *  @param angle Rotation
 *  @return false if the sprite is not visible or if the command table is full
 */
bool                        __jo_vdp1_draw_sprite(const jo_vdp1_sprite_position * const pos, const jo_vdp1_sprite_attribute * const attr, const jo_angle angle);

/** @brief Draw a sprite on the screen with different horizontal and vertical scale (internal usage)
 *  @param pos Position relative to the center of the current window, depth and scales (negative scale: perspective scale)
 *  @param attr Sprite attribute
 *  @param angle Rotation
 *  @return false if the sprite is not visible or if the command table is full
 */
bool                        __jo_vdp1_draw_sprite_hv(const jo_vdp1_sprite_position * const pos, const jo_vdp1_sprite_attribute * const attr, const jo_angle angle);

/** @brief Draw a sprite or a polygon using 4 points (internal usage)
 *  @param points 4 points relative to the center of the current window (clockwise from the top left corner)
 *  @param z Depth
 *  @param attr Sprite attribute
 *  @return false if the sprite is not visible or if the command table is full
 */
#ifdef JO_PC
/* (the sprite drawn stands in the 3D: its depth is the real one) */
extern bool                 __jo_pc_stands;
#endif
bool                        __jo_vdp1_draw_sprite_4p(const jo_pos2D_fixed * const points, const jo_fixed z, const jo_vdp1_sprite_attribute * const attr);
void                        __jo_vdp1_draw_color_rectangle(int left, int top, int right, int bottom, const jo_fixed z,
                                                           const jo_vdp1_sprite_attribute * const attr);
/** @brief A command of one color on 4 points in pixels (a polygon, a polyline, or a line: its first 2 points)
 *  @param xy x0, y0, x1, y1, x2, y2, x3, y3, relative to the center of the current window
 *  @param z Depth
 *  @param attr Attribute (its direction: the command)
 */
void                        __jo_vdp1_draw_color_points(const int * const xy, const jo_fixed z, const jo_vdp1_sprite_attribute * const attr);

/** @brief Write the command of a sprite using 4 points in a command table of the caller (internal usage: the slave CPU, see
 *  jo_3d_slave_draw_standing_sprite())
 *  @param cmd Command (its sort key is written by the caller)
 *  @param points 4 points relative to the center of the window (clockwise from the top left corner)
 *  @param z Depth
 *  @param attr Sprite attribute
 *  @param window Window (its center and its far limit)
 *  @param near_z Near clipping distance (of the CPU that draws, see __jo_vdp1_near_clip())
 *  @return false if the sprite is not visible (the command is not written)
 */
bool                        __jo_vdp1_write_sprite_4p(jo_vdp1_command * const cmd, const jo_pos2D_fixed * const points, const jo_fixed z,
                                                      const jo_vdp1_sprite_attribute * const attr, const int window,
                                                      const jo_fixed near_z);

/** @brief Attribute of a sprite with some sprite attributes (internal usage: the slave CPU uses its copy of them, see
 *  jo_3d_slave_begin())
 *  @param attr Attribute (output)
 *  @param sprite_id Sprite Id
 *  @param state Sprite attributes
 */
void                        __jo_sprite_attributes_of(jo_vdp1_sprite_attribute *attr, const int sprite_id, const jo_sprite_attributes * const state);

/** @brief Draw a sprite in the 3D space using the current matrix (internal usage)
 *  @param pos Position in the 3D space and scale (scale_x)
 *  @param attr Sprite attribute
 *  @param angle Rotation
 *  @return false if the sprite is not visible or if the command table is full
 *  @remarks The sprite always faces the camera (billboard)
 */
bool                        __jo_vdp1_draw_sprite_3d(const jo_vdp1_sprite_position * const pos, const jo_vdp1_sprite_attribute * const attr, const jo_angle angle);

/** @brief VDP1 commands of the frame being made by the master CPU, read without the cache (internal usage: the budget of
 *  the subdivisions, see 3d.c; the commands of the slave CPU are added at jo_3d_slave_end()) */
int                         __jo_vdp1_frame_command_count(void);

#endif /* !__JO_INTERNAL_VDP1_COMMAND_PIPELINE_H__ */

/*
** END OF FILE
*/
