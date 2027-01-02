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
/** @file box_shadow.h
 *  @author Johannes Fetz
 *
 *  @brief Box shadows: the shadow of an object (a car, a crate, a character) cast by the sun on flat ground, long when the
 *  sun is low and short at noon
 *
 *  - The object is seen as a box (its half width, its half length, its height) turned by its heading: its shadow on the
 *    ground is its footprint swept away from the sun (a hexagon, 2 quads that do not overlap: the ground under it is
 *    darkened once)
 *  - The VDP1 darkens the pixels under it (the color calculation "shadow": half as bright, a hard edge in steps on the
 *    screen). It is an ordinary mesh (shadow->mesh, in world space): sorted with the other polygons on its center (the
 *    ground under it: sorted on its farthest point, JO_3D_SORT_MAX, it stays behind the shadow), cut near the camera
 *  - A soft shadow (jo_3d_create_soft_box_shadow()): one texture of the game (its edge the color of the ground, darker
 *    toward its middle) drawn half transparent over the ground, as one quad: no edge shared by 2 polygons (drawn twice,
 *    a line), its corners a parallelogram on the screen with its short edges as the edges A-D and B-C of the VDP1 (its
 *    lines never pile up: no pixel darkened twice, no stripes, no steps). Sorted on its middle like a mesh
 *  - Unused, it takes no room in the program and no time (its own file: nothing of it is linked)
 *
 *  Usage: jo_3d_create_box_shadow() once; when the sun moves jo_3d_box_shadow_direction(); at each frame
 *  jo_3d_box_shadow_place() with the place of the object, then jo_3d_box_shadow_draw()
 *  @bug No known bugs.
 */

#ifndef __JO_BOX_SHADOW_H__
# define __JO_BOX_SHADOW_H__

#ifdef __cplusplus
extern "C" {
#endif

#ifdef JO_COMPILE_WITH_3D_SUPPORT

/** @brief The points of the shadow on the ground (the footprint swept by the sun) */
# define JO_3D_BOX_SHADOW_POINTS            (6)

/** @brief A box shadow */
typedef struct
{
    jo_3d_mesh                      *mesh;
    jo_fixed                        half_width;
    jo_fixed                        half_length;
    jo_fixed                        height;
    int                             sprite;         // A soft shadow: its texture (-1: a hard shadow, the mesh)
    jo_pos3D_fixed                  quad[4];        // A soft shadow: its corners on the ground (world)
    bool                            screen_doors;   // A soft shadow: drawn in screen doors, not half transparent
}                                   jo_3d_box_shadow;

/** @brief Create a box shadow
 *  @param half_width Half the width of the object (its local x)
 *  @param half_length Half its length (its local z: the way it goes)
 *  @param height Its height (the length of the shadow at the elevation of 45 degrees)
 *  @return The shadow or JO_NULL if out of memory
 */
jo_3d_box_shadow                    *jo_3d_create_box_shadow(const jo_fixed half_width, const jo_fixed half_length, const jo_fixed height);

/** @brief Create a soft box shadow: a texture drawn half transparent on the ground (see the file description)
 *  @param half_width Half the width of the object
 *  @param half_length Half its length
 *  @param height Its height
 *  @param sprite_id Its texture (RGB, square, the same turned by a quarter of a turn: any corner can be its first one):
 *  the color of the ground at its edge (mixed with the ground: unchanged), darker toward its middle (mixed: the ground
 *  darker by half the difference). A generator makes it from the mean color of the ground
 *  @return The shadow or JO_NULL if out of memory
 *  @remarks Not drawn when a corner is nearer than 16 units of depth; on another ground than its color, its edge shows a
 *  little. Half transparency: the VDP1 reads the frame buffer under the shadow (a few hundred pixels: cheap)
 */
jo_3d_box_shadow                    *jo_3d_create_soft_box_shadow(const jo_fixed half_width, const jo_fixed half_length, const jo_fixed height,
                                                                  const int sprite_id);

/** @brief A soft box shadow drawn in screen doors (one pixel out of 2, like the shadows of Sega Rally) instead of half
 *  transparent: the VDP1 draws the pixels of the steps of the lines of a slanted quad twice (a half transparent pixel
 *  darkened twice: dark stripes across a long shadow), a screen door pixel drawn twice stays the same
 *  @param shadow A soft shadow (jo_3d_create_soft_box_shadow())
 *  @param screen_doors True: screen doors, false: half transparent (the default)
 */
static __jo_force_inline void       jo_3d_box_shadow_set_screen_doors(jo_3d_box_shadow * const shadow, const bool screen_doors)
{
    shadow->screen_doors = screen_doors;
}

/** @brief A box shadow (jo_3d_create_box_shadow()) in one color, opaque: the cheapest one (the VDP1 does not read the ground under it), and no stripe on
 *  a ground drawn by the VDP1 (the darkened shadow darkens twice the pixels that the lines of a slanted quad draw twice)
 *  @param shadow A hard shadow
 *  @param color Its color (the dark of the ground)
 */
void                                jo_3d_box_shadow_set_plain(jo_3d_box_shadow * const shadow, const jo_color color);

/** @brief A box shadow (jo_3d_create_box_shadow()) on a ground drawn by the VDP2 (a plane of RBG0, a scrolling screen): it darkens the
 *  screens of jo_vdp2_enable_shadow() under it, the VDP1 alone darkens only what it drew itself
 *  @param shadow A hard shadow
 *  @remarks Behind the objects that stand on it: a depth bias (jo_3d_set_depth_bias()) around jo_3d_box_shadow_draw()
 */
void                                jo_3d_box_shadow_set_on_screens(jo_3d_box_shadow * const shadow);

/** @brief Free a box shadow
 *  @param shadow Shadow
 */
void                                jo_3d_free_box_shadow(jo_3d_box_shadow * const shadow);

/** @brief The way the shadows go on the ground: away from the sun, as long as a unit of height casts (once when the sun moves)
 *  @param azimuth The heading toward the sun (as the heading of an object: 0 toward z)
 *  @param elevation Above the horizon (clamped to 1/64 of a turn: no endless shadow)
 *  @param direction Output: x and z (y: 0)
 */
void                                jo_3d_box_shadow_direction(const jo_angle azimuth, const jo_angle elevation,
                                                               jo_vector_fixed * const direction);

/** @brief Place a shadow under its object
 *  @param shadow Shadow
 *  @param position The middle of the bottom of the object (the ground: its y)
 *  @param heading Heading of the object
 *  @param direction The way the shadows go (see jo_3d_box_shadow_direction())
 */
void                                jo_3d_box_shadow_place(jo_3d_box_shadow * const shadow, const jo_pos3D_fixed * const position,
                                                           const jo_angle heading, const jo_vector_fixed * const direction);

/** @brief Draw a shadow (where jo_3d_box_shadow_place() put it), the camera matrix as the current matrix
 *  @param shadow Shadow
 */
void                                jo_3d_box_shadow_draw(const jo_3d_box_shadow * const shadow);

#endif /* JO_COMPILE_WITH_3D_SUPPORT */

#ifdef __cplusplus
}
#endif

#endif /* !__JO_BOX_SHADOW_H__ */

/*
** END OF FILE
*/
