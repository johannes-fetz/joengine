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
/** @file light.h
 *  @author Johannes Fetz
 *
 *  @brief Jo Engine point lights: light sources (a position, a color, a radius, a strength; all around like a bulb or in a
 *  cone like a torch) that light the static meshes (in world coordinates: the rooms of the cells, the buildings...)
 *  through their gouraud tables (no sprite: the colors of the corners of the polygons)
 *
 *  - The light of a source on a corner of a polygon: strength x facing x radius^2 / (radius^2 + distance^2) (facing: the
 *    face turned toward the light, both sides), up to 4 x radius. With shadows (jo_3d_point_lights_set_occlusion()), a
 *    ray from the light to the corner: a wall between them stops it (the light goes through the doors)
 *  - The light is computed once for each corner (when a light or a mesh is added, or a light moves); a change of the
 *    intensity, of the color or a light switched on or off only writes the gouraud tables of the polygons it lights:
 *    a light can flicker or pulse at each frame for little CPU time
 *  - The gouraud tables of the meshes keep their colors (the light baked in them): the lights are added to them
 *  - Only the changes are computed (the difference of the light of a light on its polygons), only on the meshes seen;
 *    the tables are written in a copy in the work RAM, copied into the VRAM by the DMA controller (the CPU waits a long
 *    time for the VRAM of the VDP1 while it draws)
 *  - Usage: jo_3d_point_lights_add_mesh() for each mesh (or jo_cells_add_point_light_meshes()), jo_3d_point_light_add()
 *    for each light, then jo_3d_point_lights_update() at each frame. jo_3d_point_lights_clear() before the meshes are freed
 *  - Option: jo_3d_point_lights_enable(false) gives the meshes their colors back (no point light)
 *  - Option: a light that multiplies the textures at each pixel instead of being added to them (the dark parts of a texture
 *    stay dark, a warm lamp and a cold one mix): jo_3d_point_lights_load_per_pixel()
 *  - A light that moves at each frame (the headlights of a car, a torch): jo_3d_point_light_set_shadows(false) and
 *    jo_3d_point_light_set_sampled(false), then jo_3d_point_light_set_position() and jo_3d_point_light_set_spot() each frame:
 *    only the polygons in its reach are computed (about 1 ms for a circuit of 500 polygons). Without a cone:
 *    jo_3d_point_light_set_dynamic()
 *  - A light that moves is the most expensive light of a frame (all the polygons in its reach, each time it moves): one
 *    or two at most, with a small radius. The lamps of a level that don't move are better baked in its models, the ones
 *    that flicker or pulse in color lookup tables (jo/lamp.h), a flash is jo_effect_flash(): see
 *    Documentation/lighting.md
 */

#ifndef __JO_LIGHT_H__
# define __JO_LIGHT_H__

#ifdef __cplusplus
extern "C" {
#endif

#ifdef JO_COMPILE_WITH_3D_SUPPORT

/** @brief Point lights at most */
# define JO_MAX_POINT_LIGHTS                (8)
/** @brief Meshes lit by the point lights at most */
# define JO_MAX_POINT_LIGHT_MESHES          (64)
/** @brief Strength of a light that doubles the color of a polygon in front of it (gouraud: 16 is the color of the texture,
 *  a light of this strength adds 16) */
# define JO_POINT_LIGHT_STRENGTH_DEFAULT    (256)

/** @brief Add a point light
 *  @param position Position (world, Q16.16)
 *  @param r Red (0 to 255)
 *  @param g Green (0 to 255)
 *  @param b Blue (0 to 255)
 *  @param radius Distance where the light is half of its strength (world units); it stops at 4 x radius
 *  @param strength Light in front of it (JO_POINT_LIGHT_STRENGTH_DEFAULT: the color doubled)
 *  @return Id of the light, -1 if there are too many lights
 */
int                                 jo_3d_point_light_add(const jo_pos3D_fixed * const position, const unsigned char r, const unsigned char g,
                                                          const unsigned char b, const int radius, const int strength);

/** @brief A dynamic light: a light that moves or changes at each frame (a torch carried, a fireball, the lamps of a
 *  vehicle). Its light is computed again at each update on the corners in its reach only, nothing is kept: moving it costs
 *  no more than leaving it where it is, far less than a light computed once (the default: for the lamps that don't move,
 *  free until they change)
 *  @param id Light
 *  @param dynamic true: strength x (1 - distance^2 / reach^2)^2, reach: 2 x its radius (4095 units at most); no shadow
 *  by default (see jo_3d_point_light_set_dynamic_shadows()), no cone (jo_3d_point_light_set_spot()), no grazing, no light in detail: the corners of the polygons only (rooms built as a
 *  grid of small quads). The faces turned away from it are not lit. When no dynamic light changes, nothing is computed
 */
void                                jo_3d_point_light_set_dynamic(const int id, const bool dynamic);

/** @brief A vertical box that stops the light of the dynamic lights: a pillar, a crate, a wall (world, Q16.16) */
typedef struct
{
    jo_pos3D_fixed                  center;
    jo_pos3D_fixed                  half_size;
}                                   jo_3d_light_box;

/** @brief The boxes that cast the shadows of the dynamic lights (see jo_3d_point_light_set_dynamic_shadows()). A level drawn by
 *  jo/scene.h: its occluder boxes, already given
 *  @param boxes Boxes: kept by the game while the lights use them (not copied); a little smaller than the model (2 units:
 *  its own faces are not in its shadow)
 *  @param count Number of boxes (at most 16 in the reach of a light: the first ones)
 *  @remarks Boxes that moved: call it again
 */
void                                jo_3d_point_lights_set_shadow_boxes(const jo_3d_light_box * const boxes, const int count);

/** @brief The shadows of a dynamic light (off by default, see jo_3d_point_light_set_dynamic()): the boxes of
 *  jo_3d_point_lights_set_shadow_boxes() stop its light
 *  @param id Id of the light
 *  @param shadows true: with shadows
 *  @remarks Their edges are soft (about 1.4 meters at 40 units per meter): the light is known at the corners of the polygons
 *  only, a box thinner than the quads around it casts a shadow that comes and goes. Each point in the reach of the light is
 *  tested against each box in its reach: a few boxes, not all the walls of a level
 */
void                                jo_3d_point_light_set_dynamic_shadows(const int id, const bool shadows);

/** @brief Intensity of a light (a flicker, a pulse: cheap)
 *  @param id Id of the light
 *  @param intensity 0 (off) to 256 (its strength)
 */
void                                jo_3d_point_light_set_intensity(const int id, const int intensity);

/** @brief The intensity of a flame at a time (a torch, a candle, a fire): 2 waves and a little noise, for
 *  jo_3d_point_light_set_intensity() and for jo_3d_glow_set_intensity()
 *  @param time Time (frames or ticks: it flickers at the speed of this clock)
 *  @param seed A number of the lamp (2 lamps with 2 seeds don't flicker together)
 *  @param intensity Intensity of the flame at its brightest (256: its strength)
 *  @param depth How far it falls (0: steady, intensity: down to off)
 *  @return Intensity, from intensity - depth to intensity
 */
int                                 jo_3d_light_flicker(const int time, const int seed, const int intensity, const int depth);

/** @brief Color of a light (cheap)
 *  @param id Id of the light
 *  @param r Red (0 to 255)
 *  @param g Green (0 to 255)
 *  @param b Blue (0 to 255)
 */
void                                jo_3d_point_light_set_color(const int id, const unsigned char r, const unsigned char g, const unsigned char b);

/** @brief Move a light (its light is computed again on all the meshes: costly)
 *  @param id Id of the light
 *  @param position Position (world, Q16.16)
 */
void                                jo_3d_point_light_set_position(const int id, const jo_pos3D_fixed * const position);

/** @brief Give a halo to a light (a lamp: its light and its glow, see jo/glow.h): the glow follows the light when it moves,
 *  when its intensity changes and when its color changes
 *  @param id Id of the light
 *  @param glow_id Id of the glow (jo_3d_glow_add()), -1: none
 *  @param intensity Intensity of the glow when the light is at its full intensity (0 to 256)
 */
void                                jo_3d_point_light_set_glow(const int id, const int glow_id, const int intensity);

/** @brief A spot light (a torch, a lamp with a shade): the light goes in a cone; or all around (a bulb, the default)
 *  @param id Id of the light
 *  @param direction Direction of the cone (world, unit vector Q16.16), JO_NULL: all around (a bulb)
 *  @param angle Angle of the cone (degrees, 1 to 179): full light in its inner 3/4, none outside of it (see
 *  jo_3d_point_light_set_spot_fade())
 *  @remarks The light is computed again on all the meshes (costly, like jo_3d_point_light_set_position())
 */
void                                jo_3d_point_light_set_spot(const int id, const jo_pos3D_fixed * const direction, const int angle);

/** @brief How softly the light of a spot fades to its edge (see jo_3d_point_light_set_spot())
 *  @param id Id of the light
 *  @param fade The part of the half angle of the cone where its light fades to nothing (x 256: 64 by default, its outer
 *  quarter; 256: from its axis to its edge). A narrow cone with the default lights a ground of big quads with a hard
 *  edge (its fade within one row of corners): the headlights of a car, 60 to 90 degrees, fade from their middle
 *  @remarks Set before jo_3d_point_light_set_spot() (it computes the cone)
 */
void                                jo_3d_point_light_set_spot_fade(const int id, const int fade);

/** @brief How much light the faces that a light grazes take: at least light, none when turned less than cut toward it
 *  @param id Id of the light
 *  @param light The light of a face at a grazing angle (x 256, 0 to 256: 38 by default, a little light on the floor along a
 *  wall)
 *  @param cut A face turned less than this toward the light gets none of it, more turned its light rises from 0 to all
 *  of it (x 256: the cosine of the angle between its normal and the way to the light; 0 by default: no cut, at least
 *  light)
 *  @remarks The light of a polygon is in its corners: a moving lamp near a ground of big quads (the headlights of a car
 *  over a road of 8 meters long quads) lights them in steps, a line at each row of corners. Its light on the ground is
 *  better drawn by a texture (a pool of light) and the lamp lights only the faces turned toward it: cut 128 (60 degrees)
 *  @remarks The light is computed again on all the meshes (costly, like jo_3d_point_light_set_position())
 */
void                                jo_3d_point_light_set_grazing(const int id, const int light, const int cut);

/** @brief Shadows of a light (on by default when jo_3d_point_lights_set_occlusion() is set): off for a light that moves
 *  at each frame (a muzzle flash, an explosion): its light is computed again faster (no ray)
 *  @param id Id of the light
 *  @param shadows true: the walls stop its light
 */
void                                jo_3d_point_light_set_shadows(const int id, const bool shadows);

/** @brief Light of a light seen by jo_3d_point_lights_sample() (the objects, the weapon of the player): on by default; off
 *  for a light that is only a sheen on the walls (a torch on the camera would light the weapon in front of it)
 *  @param id Id of the light
 *  @param sampled true: jo_3d_point_lights_sample() adds its light
 */
void                                jo_3d_point_light_set_sampled(const int id, const bool sampled);

/** @brief Switch a light on or off (cheap)
 *  @param id Id of the light
 *  @param enabled true: on
 */
void                                jo_3d_point_light_enable(const int id, const bool enabled);

/** @brief The point lights on or off (off: the meshes get their colors back)
 *  @param enabled true: on (the default)
 */
void                                jo_3d_point_lights_enable(const bool enabled);

/** @brief Add a mesh lit by the point lights: its points in world coordinates (a mesh drawn without a matrix of its own),
 *  its polygons with gouraud tables (JO_VDP1_COLOR_CALC_GOURAUD). Its gouraud tables are read now: their colors are kept
 *  @param mesh Mesh
 *  @return true if added
 *  @remarks Each polygon needs its own table (the light of each polygon is written in it): the polygons of a mesh that share
 *           a table (a model loaded by jo_3d_load_model(): the same colors, one table) get a table each here, in a new block
 *           of the VRAM (the models of the cells: loaded with a table per polygon). The polygons without gouraud get one too
 *           (jo_3d_load_model() takes the gouraud off the polygons whose 4 corners have the same color), in the color modes
 *           the VDP1 shades (RGB, 16 colors with a table)
 *  @remarks A light never brightens a texel over 31 (the VDP1 adds the gouraud without saturation: a bright texel would
 *           wrap to dark): the brightest texel of each texture is read once
 */
bool                                jo_3d_point_lights_add_mesh(jo_3d_mesh * const mesh);

/** @brief The light in detail on the polygons of a mesh (on by default): the light of a lamp computed in a grid of 4 x 4 parts
 *  of the polygons where it changes too much to be drawn from their corners (a lamp near the middle of a big wall: dark
 *  corners), these polygons drawn in parts with the light of the grid at their corners when they are big on the screen
 *  @param mesh Mesh (added by jo_3d_point_lights_add_mesh())
 *  @param detail false: the light at the corners of its polygons only (less CPU time: a mesh of small polygons, a light
 *  far from its polygons). The choice for rooms built as a grid of small quads (1 to 2 m): the texture of a polygon drawn
 *  in parts is up to half a texel away from where it is on the whole polygon, it moves when a lamp comes on the polygon
 *  @remarks The lights are computed again (costly, like jo_3d_point_light_set_position())
 */
void                                jo_3d_point_lights_set_mesh_detail(const jo_3d_mesh * const mesh, const bool detail);

/** @brief A mesh is seen or not in this frame (for instance the cells drawn, see jo_cells_prepare()): the light changes of
 *  the meshes not seen are applied when they are seen again (a light that pulses costs nothing in the rooms not seen)
 *  @param mesh Mesh (added by jo_3d_point_lights_add_mesh())
 *  @param seen true: seen (the default)
 */
void                                jo_3d_point_lights_set_mesh_seen(const jo_3d_mesh * const mesh, const bool seen);

/** @brief Shadows: a function that tells if a ray hits a wall (for instance the walls of the cells, see
 *  jo_cells_add_point_light_meshes()), JO_NULL: no shadow
 *  @param hit The ray from origin along dir (unit vector) hits something before max_t (Q16.16)
 */
void                                jo_3d_point_lights_set_occlusion(bool (*hit)(const jo_pos3D_fixed * const origin, const jo_pos3D_fixed * const dir,
                                                                                 const jo_fixed max_t));

/** @brief Write the gouraud tables changed by the lights (computes the light of the lights added or moved first): once
 *  per frame, before the meshes are drawn. Its work is bounded (see jo_3d_point_lights_set_update_work()): with many
 *  lights that move or flicker in the same frame, each one changes every 2 or 3 frames and the frame rate holds */
void                                jo_3d_point_lights_update(void);

/** @brief The update of this frame will run while the CPUs draw (optional): call it before the slave CPU starts to draw
 *  (jo_core_exec_on_slave()), then jo_3d_point_lights_update() right after the slave CPU has started, before the master
 *  CPU draws its own objects. The time of the update is then shared with the drawing of the slave CPU instead of being
 *  added to the frame: give more objects to the slave CPU (the master CPU computes the lights meanwhile)
 *  @remarks The polygons lit in detail (see jo_3d_point_lights_set_mesh_detail()) drawn before the end of the update keep
 *  their light of the last frame. jo_3d_point_lights_update() must be called in the same frame, before it ends. The
 *  colors of this update are written in the tables by the slave CPU, after its drawings (its time left in the frame)
 */
void                                jo_3d_point_lights_start_update(void);

/** @brief Compute the light of the lights that moved while the frame is drawn (optional): call it at each frame after
 *  jo_3d_point_lights_update(), when the slave CPU has started to draw (jo_core_exec_on_slave()), before the master CPU
 *  draws its own objects. The next jo_3d_point_lights_update() puts these lights on the polygons: a light that moves is
 *  seen one frame later, its computation (the most of its cost) takes no time of the frame as long as the slave CPU draws
 *  longer than the master CPU. Nothing read by the CPUs that draw changes meanwhile
 *  @remarks Once called, jo_3d_point_lights_update() leaves the lights that moved to it (a light added, a mesh added or seen
 *  again are still computed by the update, at once). Its work is bounded like the one of the update (see
 *  jo_3d_point_lights_set_update_work()). On the master CPU only
 */
void                                jo_3d_point_lights_prepare(void);

/** @brief The dynamic lights that move or change (see jo_3d_point_light_set_dynamic()) computed in turns: each update
 *  computes about one of them in turns (the ones that waited the most), the others keep their light of the last time.
 *  With 3 lights that move and 3 turns, each update computes one of them: the time of the dynamic lights is divided by 3
 *  at each frame, each light follows its place with up to 2 frames of delay
 *  @param turns 1 (the default): all of them at each update
 *  @remarks A dynamic light that does not change is never computed again (whatever the turns); all of them are computed
 *  at once when a mesh is seen again or hidden (see jo_3d_point_lights_set_mesh_seen())
 */
void                                jo_3d_point_lights_set_dynamic_turns(const int turns);

/** @brief The work of jo_3d_point_lights_update() in a frame by default (see jo_3d_point_lights_set_update_work()) */
# define JO_POINT_LIGHT_UPDATE_WORK         (300)

/** @brief The work of jo_3d_point_lights_update() in a frame: the polygons whose light changes its intensity (a polygon
 *  whose light is computed again, a light that moves, counts for 5). Over it, the other lights that changed keep their
 *  light and come first at the next frame. More: the lights follow closer, the frame is longer (about 20 microseconds
 *  per polygon). A light added, a mesh added or seen again are always computed at once
 *  @param polygons Polygons (JO_POINT_LIGHT_UPDATE_WORK by default)
 */
void                                jo_3d_point_lights_set_update_work(const int polygons);

/** @brief The light of the lights at a point (for an object that moves: a character, a weapon, see jo_3d_set_tint())
 *  @param position Point (world)
 *  @param r Red added (gouraud units: 16 doubles a color)
 *  @param g Green added
 *  @param b Blue added
 *  @remarks The walls between a light with shadows and the point stop its light (a ray for each light in reach)
 */
void                                jo_3d_point_lights_sample(const jo_pos3D_fixed * const position, int * const r, int * const g, int * const b);

#ifdef JO_COMPILE_WITH_FS_SUPPORT

/** @brief Read the tables of the light by pixel (see jo_3d_point_lights_set_per_pixel()): once the models are loaded and their
 *  meshes added (jo_3d_point_lights_add_mesh(), or jo_3d_scene_load())
 *  @param filename File made by Compiler/COMMON/jo_pixel_light.py from the textures of the models
 *  @return false if a file, the memory or the palettes are missing: the usual light goes on
 *  @remarks Takes the last 4 palettes of the color RAM (4 to 7), and the ones before them that are not created yet: create the
 *  palettes of the game first, 4 at most with the one of jo_printf(). Freed by jo_3d_point_lights_clear()
 */
bool                                jo_3d_point_lights_load_per_pixel(const char * const filename);

#endif

/** @brief The point lights multiply the textures at each pixel, or are added to them (the usual gouraud shading)
 *
 *  A pixel drawn by the VDP1 is then a code: 5 bits for the logarithm of its red, 5 bits for the logarithm of its blue. The gouraud
 *  shading adds the logarithms of the light, the VDP2 makes the color: a product for each pixel. The same time for the
 *  VDP1, about 0.4 ms more per frame for the CPUs with 7 lamps, nothing when it is not used
 *  @param enabled true: by pixel (after jo_3d_point_lights_load_per_pixel(), nothing without it); false: the usual light
 *  (the default). It can change between 2 frames
 *  @remarks 1024 colors on the screen for all the textures lit this way, their green made from their red and their blue: warm,
 *  white and cold lamps, stone, wood, metal. No green, purple or pure red lamp nor texture
 *  @remarks All the polygons of the meshes lit by the point lights have a texture of 16 colors that is in the file. Their light in
 *  detail is off (jo_3d_point_lights_set_mesh_detail(), jo_3d_scene_set_light_detail()). No fog, no tint and no half
 *  transparency on them (they work on RGB colors). The other meshes and the sprites don't change
 */
void                                jo_3d_point_lights_set_per_pixel(const bool enabled);

/** @brief Remove the lights and the meshes (the gouraud tables get their colors back): before the meshes are freed */
void                                jo_3d_point_lights_clear(void);

#endif /* !JO_COMPILE_WITH_3D_SUPPORT */

#ifdef __cplusplus
}
#endif

#endif /* !__JO_LIGHT_H__ */

/*
** END OF FILE
*/
