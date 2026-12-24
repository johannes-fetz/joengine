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
/** @file ray_tracing.h
 *  @author Johannes Fetz
 *
 *  @brief Ray traced mirrors, glass and gold over an endless floor, by the VDP2, without work per pixel for the CPUs
 *  @bug No known bugs.
 */

#ifndef __JO_RAY_TRACING_H__
# define __JO_RAY_TRACING_H__

#ifdef __cplusplus
extern "C" {
#endif

#ifdef JO_COMPILE_WITH_FS_SUPPORT

/*
** The rays are traced on the PC by Compiler/COMMON/jo_ray.py, from a text that says what is in the picture. A file holds pictures of one kind:
**
** - shapes: one object round around the axis from the eye to its middle (a ball, a ring, a lens...). The floor moves and turns under it, the object
**   goes to the left and to the right
** - scenes: any objects, with their reflections in each other and their shadows, that can move in a loop. The floor moves under them, the camera
**   does not turn
**
** The mirrors and the glass always show the floor as it is now. The VDP1 is free. The same functions for the 2 kinds:
**
**     jo_ray_tracing_load("SHOW.RAY");            // once
**     jo_ray_tracing_move_with_pad(&view);        // each frame
**     jo_ray_tracing_draw(&view);
**
** It takes the 4 banks of the VDP2 with the scenes (the text: jo_font_create_printf()), 3 of them with the shapes (jo_printf() is kept).
*/

/** @brief The most pictures in a file */
# define JO_RAY_TRACING_MOST            (16)

/** @brief What the camera sees: 0 at the start */
typedef struct
{
    /** @brief The floor under the middle of the screen (texels, 16.16) */
    jo_fixed                        x;
    jo_fixed                        y;
    /** @brief Texels per tick (16.16) */
    jo_fixed                        speed_x;
    jo_fixed                        speed_y;
    /** @brief Shapes: the direction of the camera */
    jo_angle                        yaw;
    /** @brief Shapes: the place of the object, to the right of the middle of the screen (pixels, 16.16, 72 at most) */
    jo_fixed                        aside;
    /** @brief The pad is not used: it moves by itself */
    bool                            manual;
    /** @brief (internal) */
    unsigned int                    ticks;
}                                   jo_ray_tracing_view;

/** @brief Load a file and show its first picture
 *  @param filename File (8.3) made by jo_ray.py
 *  @return false if the file is not found or if there is no memory
 *  @remarks Before the other screens. The makefile of the game: JO_LOW_WORK_RAM_FOR_MALLOC = 1. One file at a time: the one before is freed
 *  @remarks The other screens are hidden, but the sprites (and with the shapes NBG0 and NBG1, the sky): see jo_set_displayed_screens()
 */
bool                                jo_ray_tracing_load(const char * const filename);

/** @brief Hide the picture and free its memory
 *  @remarks Its palettes too, if the game created no other one after them (jo_palette_free_from())
 */
void                                jo_ray_tracing_free(void);

/** @brief The number of pictures of the file */
int                                 jo_ray_tracing_get_count(void);

/** @brief The name of a picture, from the text given to jo_ray.py
 *  @param index 0 to jo_ray_tracing_get_count() - 1
 */
const char                          *jo_ray_tracing_get_name(const int index);

/** @brief The picture displayed (or the one that is coming) */
int                                 jo_ray_tracing_get_current(void);

/** @brief Show another picture. It takes the place of the other one line by line, while the floor moves
 *  @param index A number too low or too high goes round: jo_ray_tracing_show(jo_ray_tracing_get_current() + 1)
 *  @remarks Shapes: half a second. Scenes: read on the CD, some seconds when they move. Asked before the end of the one before: it waits for it
 */
void                                jo_ray_tracing_show(const int index);

/** @brief Is the picture completely there? */
bool                                jo_ray_tracing_is_ready(void);

/** @brief Draw, once per frame, at the start of the first callback (a scene that moves is written during the VBLANK, by the slave CPU)
 *  @param view What the camera sees
 */
void                                jo_ray_tracing_draw(const jo_ray_tracing_view * const view);

/** @brief Move the camera: it slides, and slows down by itself
 *  @param view What the camera sees
 *  @param right Texels per tick (16.16) added to the speed at each tick
 *  @param forward The same
 *  @param turn Shapes: how much the camera turns, per tick
 */
void                                jo_ray_tracing_move(jo_ray_tracing_view * const view, const jo_fixed right, const jo_fixed forward, const int turn);

/** @brief The pad moves the camera, L and R turn it (shapes). Until a key is pressed, or after Start, it travels by itself */
void                                jo_ray_tracing_move_with_pad(jo_ray_tracing_view * const view);

/** @brief Scenes that move: how many frames each pose stays
 *  @param frames 0: stopped, 1: as fast as possible (the speed of the file)
 */
void                                jo_ray_tracing_set_pose_frames(const int frames);

/** @brief Scenes: the color of the gold (another metal), seen on the floor in it. Nothing is traced again
 *  @param color Color of the metal
 */
void                                jo_ray_tracing_set_metal(const jo_color color);

#endif /* !JO_COMPILE_WITH_FS_SUPPORT */

#ifdef __cplusplus
}
#endif

#endif /* !__JO_RAY_TRACING_H__ */

/*
** END OF FILE
*/
