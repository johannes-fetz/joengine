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
/** @file internal/3d.h
 *  @author Johannes Fetz
 *
 *  @brief 3D: internal functions of the engine (see jo/3d.h)
 *  @warning Not part of the API: only for the source files of the engine (included after jo/3d.h). The games
 *  include jo/jo.h, which doesn't include this file
 *  @bug No known bugs.
 */

#ifndef __JO_INTERNAL_3D_H__
# define __JO_INTERNAL_3D_H__

#ifdef JO_COMPILE_WITH_3D_SUPPORT

/** @brief How much the current matrix makes a sphere bigger: once for all the spheres tested with the same matrix (Internal usage) */
jo_fixed                            __jo_3d_get_matrix_stretch(void);

/** @brief jo_3d_is_bounding_sphere_seen() with this known (Internal usage)
 *  @param stretch __jo_3d_get_matrix_stretch() of the current matrix
 */
bool                                __jo_3d_is_stretched_sphere_seen(const jo_pos3D_fixed * const center, const jo_fixed radius, const jo_fixed stretch);

/** @brief The polygon data of the meshes and the models drawn by the master CPU replaced by this function before they are
 *  drawn, JO_NULL: none (Internal usage: the masks of the transparency layer, see jo_3d_transparency_mask_begin())
 *  @return The polygon data to draw, JO_NULL: nothing drawn
 */
extern const jo_3d_polygon_data     *(*__jo_3d_master_polygon_filter)(const jo_3d_polygon_data * const pdata);

/** @brief The offset to the gouraud tables of a mesh for this frame (Internal usage: the point lights write the tables of
 *  a lit mesh in 2 copies in turn, the frame drawn by the VDP1 reads the other one, see jo/light.h), JO_NULL: none
 *  @return Added to the address of the tables of its polygons (0: the first copy)
 */
extern unsigned short               (*__jo_3d_gouraud_frame_offset)(const jo_3d_polygon_data * const pdata);

/** @brief The light of a polygon lit in detail by the point lights (Internal usage: a lamp near a big wall, its light in the
 *  middle of the wall, see light.c): a grid of JO_3D_LIGHT_DETAIL x JO_3D_LIGHT_DETAIL parts, the polygon drawn in parts
 *  with the colors of the grid at their corners when it is big on the screen */
# define JO_3D_LIGHT_DETAIL                 (4)
# define JO_3D_LIGHT_DETAIL_POINTS          ((JO_3D_LIGHT_DETAIL + 1) * (JO_3D_LIGHT_DETAIL + 1))
# define JO_3D_LIGHT_NO_DETAIL              (0xffff)
/** @brief The colors of a grid (see __jo_3d_light_detail_grid): its points, then the parts per side its light needs (2 or
 *  JO_3D_LIGHT_DETAIL, given for a polygon drawn in more than 2 x 2 parts) */
# define JO_3D_LIGHT_DETAIL_PARTS           (JO_3D_LIGHT_DETAIL_POINTS)
# define JO_3D_LIGHT_DETAIL_GRID            (JO_3D_LIGHT_DETAIL_POINTS + 1)
/** @brief A flag of the sort options of a polygon (jo_3d_polygon_attribute.sort): lit in detail (set by the point lights) */
# define JO_3D_LIGHT_IN_DETAIL              (1 << 6)
/** @brief A flag of the sort options of a polygon (jo_3d_polygon_attribute.sort): its normal was measured, a unit vector (set
 *  when the polygon is lit, see jo_3d_mesh_normals_changed()) */
# define JO_3D_UNIT_NORMAL                  (1 << 7)
/** @brief Pixels: a polygon lit in detail smaller than this on the screen is drawn as one, in 2 x 2 parts up to 4 times that */
# define JO_3D_LIGHT_DETAIL_PIXELS          (32)

/** @brief The grids of the light of the polygons of a mesh lit in detail (Internal usage, see JO_3D_LIGHT_DETAIL), JO_NULL: none.
 *  Read by the 3D for the polygons with JO_3D_LIGHT_IN_DETAIL only, again when __jo_3d_light_detail_generation changed
 *  @param polygons The polygons of the mesh
 *  @return The grid of each polygon of the mesh (JO_3D_LIGHT_NO_DETAIL: none), JO_NULL: the mesh has none
 */
extern const unsigned short         *(*__jo_3d_light_details)(const jo_3d_polygon * const polygons);

/** @brief Changed by the point lights when the grids of the meshes are others (Internal usage: a mesh added, all cleared) */
extern unsigned int                 __jo_3d_light_detail_generation;

/** @brief The colors of a grid of the light (Internal usage, see JO_3D_LIGHT_DETAIL): computed when a polygon is drawn with
 *  them, the polygons drawn as one (small on the screen) cost nothing (a lamp that flickers changes them at each frame)
 *  @param detail The grid (see __jo_3d_light_details)
 *  @param parts The parts per side of the polygon on the screen
 *  @return Its JO_3D_LIGHT_DETAIL_POINTS colors, line by line from the vertex 0 (to the vertex 1 along a line, to the vertex 3
 *  from a line to the next one), then the parts it needs (JO_3D_LIGHT_DETAIL_PARTS, when parts is more than 2)
 */
extern const jo_color               *(*__jo_3d_light_detail_grid)(const unsigned int detail, const int parts);

/** @brief Called when sprites are freed (Internal usage, see __jo_3d_forget_sprites_from()), JO_NULL: none. Set by the
 *  modules that keep the ids of sprites they added, when they add them: the glows of the transparency layer (their
 *  textures and their color lookup tables, written at each frame), the masks of the layer and the colors seen through the
 *  water (see water_objects.c)
 *  @param sprite_id First sprite freed
 */
extern void                         (*__jo_3d_glow_sprites_freed)(const int sprite_id);
extern void                         (*__jo_3d_transparency_sprites_freed)(const int sprite_id);
extern void                         (*__jo_3d_water_sprites_freed)(const int sprite_id);

/** @brief Draw polygons whose points are in parts, each one transformed by its own matrix: the bones of a skeleton
 *  (one draw for the whole model, see jo_3d_model_draw_pose()) (Internal usage)
 *  @param pdata Polygon data (vertices, polygons and attributes)
 *  @param parts Parts (the points not in a part are not transformed: the polygons must not use them)
 *  @param part_count Number of parts
 *  @return false if the VDP1 command table is full
 */
bool                                __jo_3d_draw_parts(const jo_3d_polygon_data * const pdata, const jo_3d_part * const parts,
                                                       const int part_count);

/** @brief Draw the parts of a mesh on the slave CPU (see __jo_3d_draw_parts(), internal usage) */
bool                                __jo_3d_slave_draw_parts(const jo_3d_polygon_data * const pdata, const jo_3d_part * const parts,
                                                       const int part_count);

#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
/** @brief An object drawn by both CPUs at once (Internal usage): each CPU transforms its points and takes its next polygons until
 *  none is left, so both end together whatever a polygon costs. Called by the master CPU before the job of the slave CPU, then
 *  __jo_3d_slave_cut_mesh_draw() in this job and __jo_3d_cut_mesh_draw(), each one with its matrix. One object at a time
 *  @param mesh The object
 */
void                                __jo_3d_cut_mesh_begin(const jo_3d_mesh * const mesh);

/** @brief The polygons of the master CPU (see __jo_3d_cut_mesh_begin())
 *  @return false if the VDP1 command table is full
 */
bool                                __jo_3d_cut_mesh_draw(const jo_3d_mesh * const mesh);

/** @brief The polygons of the slave CPU (see __jo_3d_cut_mesh_begin())
 *  @return false if its command table is full
 */
bool                                __jo_3d_slave_cut_mesh_draw(const jo_3d_mesh * const mesh);

/** @brief The polygons that a CPU took (see __jo_3d_cut_mesh_begin()), once both ended */
unsigned int                        __jo_3d_cut_mesh_taken(const bool slave);

/** @brief A matrix kept for later in the frame (see __jo_3d_save_matrix()) */
typedef struct
{
    jo_fixed                        matrix[4][3];
    unsigned int                    rotation;       // Known as a rotation and a translation
}                                   jo_3d_saved_matrix;

/** @brief Keep the current matrix (master CPU, Internal usage) */
void                                __jo_3d_save_matrix(jo_3d_saved_matrix * const saved);

/** @brief Push a matrix kept by __jo_3d_save_matrix() (then jo_3d_pop_matrix()) */
void                                __jo_3d_push_saved_matrix(const jo_3d_saved_matrix * const saved);
#endif

/** @brief The matrix of a bone (Internal usage, see jo_3d_model_draw_pose()): the matrix of its parent turned around its
 *  joint (the same operations as jo_3d_translate_matrix_fixed() and __jo_3d_rotate() on the current matrix)
 *  @param out Matrix of the bone (output)
 *  @param parent Matrix of its parent
 *  @param pivot Joint
 *  @param angles Around X, Y and Z
 */
void                                __jo_3d_bone_matrix(jo_fixed (* const out)[3], const jo_fixed (* const parent)[3],
                                                        const jo_pos3D_fixed * const pivot, const jo_angle * const angles);

/** @brief The current matrix (Internal usage): 4 rows of 3 */
jo_fixed                            (*__jo_3d_current_matrix(void))[3];

/** @brief The current matrix of the slave CPU (Internal usage): 4 rows of 3 */
jo_fixed                            (*__jo_3d_slave_current_matrix(void))[3];

/** @brief Forget the tiles and the smaller copies of the textures freed from a sprite (Internal usage, see
 *  jo_3d_model_free_textures_from())
 *  @param sprite_id First sprite freed
 */
void                                __jo_3d_forget_sprites_from(const int sprite_id);

/** @brief Forget the tinted copies of the gouraud tables of a mesh: its polygons got other tables (Internal usage, see
 *  jo_3d_point_lights_add_mesh())
 *  @param pdata Polygons of the mesh
 */
void                                __jo_3d_forget_tint(const jo_3d_polygon_data * const pdata);

/** @brief Forget the environment map of a mesh freed (Internal usage, see jo_3d_free_mesh()) */
void                                __jo_3d_forget_environment(const jo_3d_polygon_data * const pdata);

/** @brief Sprites freed from a sprite (see jo_sprite_free_from()): the shared sprite of the gouraud tables is dropped
 *  if it is among them
 *  @param sprite_id First sprite freed
 */
void                                __jo_3d_gouraud_pool_freed(const int sprite_id);

/** @brief A sprite needs the VRAM up to end (offset, bytes): the tiles made by the engine there are given back (Internal
 *  usage, see jo_3d_tile_cache_update()) */
void                                __jo_3d_tile_cache_give_back(const unsigned int end);

/** @brief The pixels of a texture changed: the tiles made by the engine from the old ones are given back (Internal usage) */
void                                __jo_3d_tile_cache_forget(const int sprite_id);

#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
/** @brief A texture changed: its mean color for the fog is computed again (see jo_3d_set_fog())
 *  @param sprite_id Texture
 */
void                                __jo_3d_fog_forget_texture(const int sprite_id);
#endif

/** @brief The polygons of a mesh moved (Internal usage, see jo_3d_model_use_fast_memory()): their copy of the vertex
 *  indexes (see jo_3d_set_polygon_indexes()) follows them
 *  @param from The polygons before
 *  @param to Their copy
 */
void                                __jo_3d_move_polygon_indexes(const jo_3d_polygon * const from, const jo_3d_polygon * const to);

/** @brief The brightest texel of a polygon on each channel (5 bits, Internal usage): the gouraud added to it stays at most 31
 *  @param a Its attribute (a texture, or a color)
 *  @param brightest Red, green, blue (output)
 */
void                                __jo_3d_brightest_texel(const jo_3d_polygon_attribute * const a, unsigned char * const brightest);

/** @brief The width of the image of the 3D changed (Internal usage): the sides of the view are computed again by the tests of
 *  the objects out of the screen (between 2 jobs of the slave CPU) */
void                                __jo_3d_screen_width_changed(void);

#endif /* !JO_COMPILE_WITH_3D_SUPPORT */

#endif /* !__JO_INTERNAL_3D_H__ */

/*
** END OF FILE
*/
