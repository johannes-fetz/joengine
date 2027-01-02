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
/** @file scene.h
 *  @author Johannes Fetz
 *
 *  @brief Jo Engine scenes: a level drawn by the engine from its file (a JOL file, see Documentation/level_format.md): its
 *  models placed by its instances, its lamps, the reflection in its floor, its collision boxes. Nothing of the level is
 *  in the program
 *
 *  - Each instance is drawn when its box is in the view; the instances are shared between the 2 CPUs
 *  - An instance can be seen in a floor that reflects, be this floor, or be a mask that hides the halos of the lamps
 *  - An instance can be drawn behind the polygons near it (INST.depth_bias): the pillars under a floor, never drawn over
 *    it when the camera passes over them
 *  - With lamps that are not baked (LGHT.baked = 0), the instances are lit by the point lights of the engine
 *    (jo/light.h), computed while the slave CPU draws; the boxes with MBOX.occluder cast their shadows
 *
 *  Usage:
 *      jo_3d_scene_load(jo_level_load("LEVEL.JOL"));
 *      ...
 *      jo_3d_lamps_update(time);                        (each frame)
 *      jo_3d_scene_push_out(&camera_position, radius);  (the walker out of the walls)
 *      jo_3d_scene_draw(time);                          (after the camera is placed)
 *      jo_3d_scene_draw_glows(&camera_position);
 *      jo_3d_scene_draw_end();
 *
 *  How to make the level and its lamps: Documentation/scene.md and Documentation/lighting.md (samples: demo - 3D baked
 *  lights, demo - 3D lights)
 *
 *  In the makefile of the game: JO_COMPILE_WITH_3D_MODULE = 1 and JO_COMPILE_WITH_FS_MODULE = 1.
 */

#ifndef __JO_SCENE_H__
# define __JO_SCENE_H__

#ifdef __cplusplus
extern "C" {
#endif

#if defined(JO_COMPILE_WITH_3D_SUPPORT) && defined(JO_COMPILE_WITH_FS_SUPPORT)

/** @brief Most instances of a scene (their draws are indexed on 8 bits). A level with more: an error (debug), the instances
 *  after this count are not drawn */
# define JO_3D_SCENE_MAX                    (256)

/** @brief Load the scene of a level: its models (MODL), placed by its instances (INST), with their collision boxes
 *  (MBOX), and its lamps (LGHT, see jo/lamp.h)
 *  @param level Level (jo_level_load()): kept by the scene, don't free it before jo_3d_scene_clear()
 *  @return false if a model is missing or if the memory is full (see jo_core_error() with JO_DEBUG)
 *  @remarks The models are loaded in the order of MODL (a texture in the first model that uses it), from the pack of the
 *  level when it has one (MPAK: one file read at once, the models with a MODL.pack_size), else from their JOM files. With a floor that
 *  reflects (INST.mirror), the reflection is on (see jo_3d_scene_set_reflection()) and the halos of the lamps are seen in
 *  it (LGHT.reflected). With lamps that are not baked, the meshes of the instances at the origin (no position, no yaw)
 *  that are not masks are lit by the point lights (jo_3d_point_lights_add_mesh(): their corners in the world)
 */
bool                                jo_3d_scene_load(jo_level * const level);

/** @brief Called by jo_3d_scene_load() after each model loaded: a loading bar (draw it, then jo_core_run_frame())
 *  @param loaded Models loaded
 *  @param count Models of the level
 */
typedef void                        (*jo_3d_scene_load_callback)(const int loaded, const int count);

/** @brief Set the function called by jo_3d_scene_load() after each model loaded (the progress of a long load)
 *  @param callback Function, JO_NULL: none (the default)
 */
void                                jo_3d_scene_set_load_callback(jo_3d_scene_load_callback const callback);

/** @brief Draw the scene: the instances in the view, shared between the 2 CPUs (the share of the slave CPU follows the
 *  balance of the CPUs, see jo_core_balance_share()), their reflection in the floor, the lamps
 *  @param time Time (for the lamps, see jo_3d_lamps_draw())
 *  @remarks The slave CPU may still draw when the function returns: draw the rest of the frame (the objects of the game,
 *  jo_3d_scene_draw_glows()), then call jo_3d_scene_draw_end(). The camera is the one of the master CPU when the function
 *  is called (jo_3d_slave_begin())
 */
void                                jo_3d_scene_draw(const int time);

/** @brief Draw the instances in the view with the other meshes of the frame that both CPUs share (the cars of a race): between
 *  jo_3d_shared_begin() and jo_3d_shared_end(), first
 *  @remarks Each mesh goes to the CPU that has the least work: a better balance than jo_3d_scene_draw() when what the game draws changes a
 *  lot from a frame to the next one, or with a long level whose pieces in the view follow each other (a track). No
 *  reflection, no lamp, no jo_3d_scene_draw_end()
 */
void                                jo_3d_scene_draw_shared(void);

/** @brief Draw the halos of the lamps (jo_3d_glows_draw()), hidden behind the instances that are masks (INST.mask: drawn in
 *  the transparency layer, see jo_3d_transparency_init())
 *  @param eye Position of the camera (world, Q16.16)
 */
void                                jo_3d_scene_draw_glows(const jo_pos3D_fixed * const eye);

/** @brief End the draw started by jo_3d_scene_draw(): wait for the slave CPU (jo_3d_slave_end()) */
void                                jo_3d_scene_draw_end(void);

/** @brief Turn the reflection in the floors on or off (INST.mirror: on after jo_3d_scene_load() when the level has one)
 *  @param enabled true: the instances with INST.reflected are also drawn under the floor, seen through it
 */
void                                jo_3d_scene_set_reflection(const bool enabled);

/** @brief Keep a point out of the collision boxes of the scene (a walker: the boxes of the models of its instances, MBOX,
 *  or INST.half_x and INST.half_z)
 *  @param position The point (world, Q16.16), moved out of the boxes
 *  @param radius Radius of the walker (world units)
 *  @return true if the point was in a box
 */
bool                                jo_3d_scene_push_out(jo_pos3D_fixed * const position, const int radius);

/** @brief The light in detail of the lamps that are not baked, for all the instances (see
 *  jo_3d_point_lights_set_mesh_detail(): for big polygons under lamps that don't move)
 *  @param enabled true: in detail
 */
void                                jo_3d_scene_set_light_detail(const bool enabled);

/** @brief The shadows of the lamps that move (LGHT.moving), off by default: the boxes with MBOX.occluder stop their light (see
 *  jo_3d_point_light_set_dynamic_shadows())
 *  @param enabled true: with shadows
 */
void                                jo_3d_scene_set_moving_shadows(const bool enabled);

/** @brief The mesh of an instance of the scene (to change it: its textures, its screen doors...)
 *  @param instance Index of the instance (INST)
 *  @return Mesh, JO_NULL: no such instance
 */
jo_3d_mesh                          *jo_3d_scene_get_mesh(const int instance);

/** @brief The models of the instances by their distance from the camera: the near model of an instance (INST.near_model)
 *  nearer than near_distance, its model farther; an instance farther than far_distance not drawn (a track, a street: the
 *  pieces of the level far away cost their points even out of the view)
 *  @param near_distance World units (0: always the model)
 *  @param far_distance World units (0: no limit, the default)
 *  @remarks The distance from the camera to the box of the instance, along the axis where it is the largest. Call it after
 *  jo_3d_scene_load() (the load clears it)
 */
void                                jo_3d_scene_set_draw_distance(const int near_distance, const int far_distance);

/** @brief Fade the far instances into the screens of the VDP2 under them (the sky, the ground) from a distance to the far
 *  distance of jo_3d_scene_set_draw_distance(), instead of their sudden appearance: the level of their mesh by their
 *  distance (jo_3d_set_mesh_fade_level(): no time of the VDP1 nor of the CPU while drawing)
 *  @param start World units (0: no fade, the default)
 *  @remarks The mesh of the instance (INST.model), not its near mesh: a far model in the colors of a palette (see
 *  jo_3d_set_model_palette()). The VDP2: see jo_3d_set_sprite_fade(). Call it after jo_3d_scene_load() (the load clears it)
 */
void                                jo_3d_scene_set_fade(const int start);

/** @brief Keep the frames on time: the far distance of jo_3d_scene_set_draw_distance() shortened after a frame of many
 *  polygons or a late frame (more after late frames in a row, see jo_core_get_late_frame_count()), lengthened slowly when
 *  the frames are light again; the near distance and the start of the fade (jo_3d_scene_set_fade()) scaled with it
 *  @param least Shortest far distance (world units), 0: off (the default)
 *  @param polygons_high Polygons of a frame (all of them, see jo_3d_get_last_frame_polygon_count()) over which it is shortened:
 *  under the count where the frames get late, a margin
 *  @param polygons_low Polygons under which it is lengthened again
 *  @remarks The distances given to jo_3d_scene_set_draw_distance() and jo_3d_scene_set_fade() are the longest ones. Call
 *  it after jo_3d_scene_load() (the load clears it)
 *  @remarks No gain when the frames are heavy because of what is near the camera
 */
void                                jo_3d_scene_set_auto_draw_distance(const int least, const unsigned int polygons_high,
                                                                       const unsigned int polygons_low);

/** @brief The far distance now (see jo_3d_scene_set_auto_draw_distance()): to draw the objects of the game as far as the scene
 *  @return World units
 */
int                                 jo_3d_scene_get_draw_distance(void);

/** @brief The start of the fade now (see jo_3d_scene_set_auto_draw_distance())
 *  @return World units
 */
int                                 jo_3d_scene_get_fade(void);

/** @brief Remove the scene (its models stay loaded: see jo_3d_free_model()) */
void                                jo_3d_scene_clear(void);

#endif /* !JO_COMPILE_WITH_3D_SUPPORT || !JO_COMPILE_WITH_FS_SUPPORT */

#ifdef __cplusplus
}
#endif

#endif /* !__JO_SCENE_H__ */

/*
** END OF FILE
*/
