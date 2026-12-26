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
/** @file smooth_camera.h
 *  @author Johannes Fetz
 *
 *  @brief Smooth camera: a view that turns at each field of the screen (60 times per second in NTSC, 50 in PAL) while the 3D is
 *  drawn at 30, 20 or 15 images per second
 *
 *  - The VDP1 draws an image wider than the screen (a margin on each side). At each VBLANK, the VDP2 shows another part of it:
 *    the image slides by the angle that the view turned since it was drawn. The next image takes its place at the right spot
 *  - The cost: the pixels of the margins for the VDP1, about 0.1 ms per field for the master CPU. No polygon is computed again
 *  - Smooth (default): the view goes from the angle of an image to the angle of the next one, which is already drawn: exact, a
 *    small margin is enough (a turn of a field or two)
 *  - Direct (jo_3d_smooth_camera_set_input()): the view has the angle of the pad now, the time taken by the 3D (4 to 6 fields)
 *    is hidden too: the most reactive for a first person view. A wide margin
 *  - Only the turns to the left and to the right slide. A step forward moves at the rate of the 3D (what is near must move more
 *    than what is far), like the objects of the game
 *  - The objects drawn with the 3D slide too: a head-up display, a weapon in front of the camera, a car seen from behind. Draw
 *    the texts and the gauges on a scroll screen of the VDP2 (jo_printf()...)
 *  - 320 and 352 pixels screens, not interlaced. It takes the rotation parameters of RBG0: not with a picture on RBG0
 *    (jo_vdp2_enable_rbg0(), jo_vdp2_enable_rotation_screen()...), nor jo_vdp2_rotate_frame_buffer(). Not with the transparency
 *    layer nor the render to image: they draw in the same part of the frame buffer
 *
 *  Usage:
 *  @code
 *  // once, after jo_core_init() and jo_3d_perspective_angle(): the view turns by 2 degrees per field at most, 30 images per second
 *  jo_3d_smooth_camera_enable(jo_3d_smooth_camera_get_margin(JO_DEG_TO_ANGLE(2), 1));
 *  // each frame:
 *  jo_3d_smooth_camera_begin(camera.yaw, camera.pitch);
 *  jo_3d_free_camera_look_at(&camera);
 *  draw_the_3d();
 *  jo_3d_smooth_camera_end();
 *  @endcode
 *  @bug No known bugs.
 */

#ifndef __JO_SMOOTH_CAMERA_H__
# define __JO_SMOOTH_CAMERA_H__

#ifdef __cplusplus
extern "C" {
#endif

#ifdef JO_COMPILE_WITH_3D_SUPPORT

/** @brief The widest margin on each side of the screen (pixels): the frame buffer of the VDP1 has 512 pixels per line */
# define JO_3D_SMOOTH_CAMERA_MAX_MARGIN     ((JO_VDP1_FB_WIDTH - JO_TV_WIDTH) / 2)

/** @brief Function that gives the angle of the view now (see jo_3d_smooth_camera_set_input()) */
typedef jo_angle    (*jo_smooth_camera_input)(void);
/** @brief Function that receives the angle shown by a field (see jo_3d_smooth_camera_set_background()) */
typedef void        (*jo_smooth_camera_background)(const jo_angle yaw);

/** @brief Start the smooth camera, or change its margin (in a callback of jo_core_run() too, not between
 *  jo_3d_smooth_camera_begin() and jo_3d_smooth_camera_end())
 *  @param margin Pixels drawn on each side of the screen, 0 to JO_3D_SMOOTH_CAMERA_MAX_MARGIN (rounded up to a multiple of 4), see
 *  jo_3d_smooth_camera_get_margin(). 0: no slide, the view turns with the images of the 3D
 *  @return false if it can't run (an error in JO_DEBUG): the margin too wide, high resolution or interlaced screen, the
 *  transparency layer or the render to image running, the memory of the VDP2 full
 *  @remarks A view that turns further than the margin stops at its edge until the next image: never a hole at the side of the
 *  screen
 *  @remarks It displays RBG0 without picture (the VDP2 reads its rotation parameters only then). Stop it before a change of the
 *  resolution of the screen
 */
bool                jo_3d_smooth_camera_enable(const int margin);

/** @brief Stop the smooth camera: the 3D has the width of the screen again */
void                jo_3d_smooth_camera_disable(void);

/** @brief The margin that a turn needs
 *  @param turn The most that the view turns in a field (JO_DEG_TO_ANGLE(2): 120 degrees per second in NTSC)
 *  @param fields Fields hidden: jo_core_get_framerate() - 1 (smooth), about 3 x jo_core_get_framerate() (direct)
 *  @return Pixels for jo_3d_smooth_camera_enable(), at most JO_3D_SMOOTH_CAMERA_MAX_MARGIN
 *  @remarks After jo_3d_perspective_angle()
 */
int                 jo_3d_smooth_camera_get_margin(const jo_angle turn, const int fields);

/** @brief Start the 3D of a frame: what is drawn until jo_3d_smooth_camera_end() is drawn (and rejected out of the view) in the
 *  wide image
 *  @param yaw Angle of the view around the vertical axis, positive to the right (the yaw of jo_3d_free_camera)
 *  @param pitch Angle up or down (its pitch)
 *  @remarks Before the camera. A frame without it (a menu, a map) is shown without slide
 */
void                jo_3d_smooth_camera_begin(const jo_angle yaw, const jo_angle pitch);

/** @brief End the 3D of a frame (it waits for the jobs of the slave CPU: they draw in the wide image) */
void                jo_3d_smooth_camera_end(void);

/** @brief Direct view: the angle comes from a function called at each VBLANK
 *  @param input The function: it reads the pad and returns the angle of the view (short: it runs in the VBLANK interrupt),
 *  JO_NULL: smooth view (default)
 *  @code
 *  static volatile jo_angle view_yaw;
 *
 *  static jo_angle turn_view(void)
 *  {
 *      view_yaw += jo_input_keys_axis(JO_INPUT_PORT1_FIRST_DEVICE, JO_KEY_RIGHT, JO_KEY_LEFT) * TURN_PER_FIELD / JO_INPUT_KEYS_AXIS_FULL;
 *      return (view_yaw);
 *  }
 *  @endcode
 *  @remarks The frame gives the same angle to jo_3d_smooth_camera_begin(): the one it finds when it starts
 */
void                jo_3d_smooth_camera_set_input(const jo_smooth_camera_input input);

/** @brief A background that turns with the view (a sky on a scroll screen): a function called at each VBLANK with the angle shown
 *  @param background The function: it moves the screen (jo_vdp2_move_nbg1()...), its changes are for the same field. JO_NULL: none
 *  @remarks Without it, a sky moved by the frame goes at the rate of the 3D while the polygons slide over it
 */
void                jo_3d_smooth_camera_set_background(const jo_smooth_camera_background background);

#endif /* !JO_COMPILE_WITH_3D_SUPPORT */

#ifdef __cplusplus
}
#endif

#endif /* !__JO_SMOOTH_CAMERA_H__ */

/*
** END OF FILE
*/
