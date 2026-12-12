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
/** @file stereo.h
 *  @author Johannes Fetz
 *
 *  @brief Stereoscopic 3D for anaglyph glasses (red and cyan by default, see jo_3d_stereo_set_glasses()): the 3D drawn once
 *  per eye, in real time
 *
 *  The 2 images share the screen as a checkerboard: the right eye drawn first on the whole screen, then one pixel of 2
 *  cleared and the left eye drawn there with the mesh of the VDP1 (each eye on half of the pixels, its own depth sort, no
 *  copy of the frame buffer). The cameras of the eyes are apart (jo_3d_stereo_set_depth()), the images moved apart by the
 *  local coordinates of the VDP1 put the screen at a given distance: what is nearer comes out of the screen. Each eye sees
 *  the colors of its filter (red for the left eye, cyan for the right eye by default): copies of the textures in these colors (jo_3d_stereo_enable()), the colors of the polygons
 *  and the gouraud tables of the light tinted at each frame by the CPU that sends the commands (the slave CPU). The colors
 *  of each eye are brighter (it sees half of the pixels)
 *
 *  In the makefile of the game: JO_COMPILE_WITH_3D_MODULE = 1 and JO_COMPILE_WITH_3D_STEREO_MODULE = 1 (off: no code of
 *  it in the program, nothing tested while the frames are sent)
 *
 *  - jo_3d_stereo_enable(): after the textures are loaded (their 2 copies: 3 times their VRAM)
 *  - jo_3d_stereo_draw(): in the draw callback, the 3D of the game drawn by its own function, once per eye; what is drawn
 *    after it (the HUD, sprites on the screen) is drawn once, in its colors
 *  - jo_3d_stereo_set_depth(), jo_3d_stereo_set_colors(), jo_3d_stereo_set_glasses(): the relief, the colors and the
 *    filters of the glasses, any time
 *  @remarks Twice the polygons: twice the CPU time of the 3D and nearly twice the VDP1 time (see jo_vdp1_command_max())
 *  @remarks Uses the windows 0 to 2 (jo_3d_select_window(), windows apart): no split screen or mirror with it
 *  @remarks The backgrounds of the VDP2 are seen by both eyes in their colors: on the plane of the screen
 *  @remarks The textures of the color RAM (16, 64, 128 or 256 colors in a color bank) keep their colors, the textures
 *  changed after jo_3d_stereo_enable() are tinted again by jo_3d_stereo_update_texture()
 */

#ifndef __JO_STEREO_H__
# define __JO_STEREO_H__

#ifdef __cplusplus
extern "C" {
#endif

#if defined(JO_COMPILE_WITH_3D_SUPPORT) && defined(JO_COMPILE_WITH_3D_STEREO_SUPPORT)

/** @brief Colors of the eyes */
typedef enum
{
    /** @brief Each eye sees the components of its filter: the colors of the scene, a pure color seen by one eye only */
    JO_3D_STEREO_COLOR = 0,
    /** @brief The eye of a filter of one component (the red of red and cyan glasses) sees the brightness, the other eye
     *  its components: most colors kept, no color seen by one eye only (the default) */
    JO_3D_STEREO_HALF_COLOR = 1,
    /** @brief The brightness for both eyes: no color, the best relief (the same image for each eye) */
    JO_3D_STEREO_GRAY = 2
}                                   jo_3d_stereo_colors;

/** @brief Filters of the glasses: the left eye, then the right eye */
typedef enum
{
    /** @brief Red and cyan (the default): the most common glasses */
    JO_3D_STEREO_RED_CYAN = 0,
    /** @brief Cyan and red: red and cyan glasses worn the other way round */
    JO_3D_STEREO_CYAN_RED = 1,
    /** @brief Green and magenta: the colors better kept, less tiring */
    JO_3D_STEREO_GREEN_MAGENTA = 2,
    /** @brief Magenta and green */
    JO_3D_STEREO_MAGENTA_GREEN = 3,
    /** @brief Amber and blue: most colors kept, the blue eye darker */
    JO_3D_STEREO_AMBER_BLUE = 4,
    /** @brief Blue and amber */
    JO_3D_STEREO_BLUE_AMBER = 5,
    /** @brief Red and green: each eye sees one component (the brightness in half color, no blue) */
    JO_3D_STEREO_RED_GREEN = 6,
    /** @brief Green and red */
    JO_3D_STEREO_GREEN_RED = 7
}                                   jo_3d_stereo_glasses;

/** @brief Window of the right eye (drawn first) */
# define JO_3D_STEREO_RIGHT_WINDOW          (0)
/** @brief Window of the left eye (drawn in the mesh, after the right eye) */
# define JO_3D_STEREO_LEFT_WINDOW           (1)
/** @brief Window of what is drawn once, in its colors, over the 2 eyes (after jo_3d_stereo_draw()) */
# define JO_3D_STEREO_SCREEN_WINDOW         (2)

/** @brief Start the stereoscopy: the windows of the eyes, the tinted copies of the textures loaded so far
 *  @param colors Colors of the eyes
 *  @return false if the VDP1 VRAM can't keep 2 more copies of the textures (see jo_sprite_free_memory()), or the memory
 *  @remarks Load the textures before; a texture added after is drawn in its colors
 *  @remarks The tinted copies take the VRAM after the last sprite: free the sprites added after it with
 *  jo_3d_stereo_disable()
 */
bool                                jo_3d_stereo_enable(const jo_3d_stereo_colors colors);

/** @brief Stop the stereoscopy: one image again, its VRAM given back (if no sprite was added after jo_3d_stereo_enable())
 */
void                                jo_3d_stereo_disable(void);

/** @brief The stereoscopy is on (see jo_3d_stereo_enable())
 *  @return true if on
 */
bool                                jo_3d_stereo_is_enabled(void);

/** @brief Change the colors of the eyes (the copies of the textures tinted again: a loading time)
 *  @param colors Colors of the eyes
 */
void                                jo_3d_stereo_set_colors(const jo_3d_stereo_colors colors);

/** @brief Change the filters of the glasses (the copies of the textures tinted again: a loading time)
 *  @param glasses Filters of the left and right eyes
 */
void                                jo_3d_stereo_set_glasses(const jo_3d_stereo_glasses glasses);

/** @brief The relief
 *  @param eye_distance Distance between the eyes (world units): the depth of the scene, 0: flat
 *  @param screen_distance Distance from the camera of what is seen on the plane of the screen (world units): nearer, it
 *  comes out of the screen, farther it is behind it
 *  @remarks Default: 8 and 150 (the distance of the camera of jo_3d_camera_init()). The eye distance about the
 *  twentieth of the screen distance keeps the scene easy to see; more, the near objects are seen double
 */
void                                jo_3d_stereo_set_depth(const int eye_distance, const int screen_distance);

/** @brief Draw the 3D for each eye (in the draw callback): the function is called twice, its camera
 *  (jo_3d_camera_look_at()) moved for each eye; then the next drawings are drawn once (the HUD)
 *  @param draw The function that draws the 3D of the game (camera, objects): it must give the same drawings at each call
 *  (move the objects outside of it)
 *  @remarks Without stereoscopy (jo_3d_stereo_enable()), the function is called once
 */
void                                jo_3d_stereo_draw(void (*draw)(void));

/** @brief Tint the copies of a texture again (it was changed after jo_3d_stereo_enable(): jo_sprite_replace())
 *  @param sprite_id Sprite of the texture
 */
void                                jo_3d_stereo_update_texture(const int sprite_id);

#endif /* !JO_COMPILE_WITH_3D_SUPPORT && !JO_COMPILE_WITH_3D_STEREO_SUPPORT */

#ifdef __cplusplus
}
#endif

#endif /* !__JO_STEREO_H__ */

/*
** END OF FILE
*/
