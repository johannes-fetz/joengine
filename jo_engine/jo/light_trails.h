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
/** @file light_trails.h
 *  @author Johannes Fetz
 *
 *  @brief Light trails: a soft ribbon left behind a moving light (the rear lights of a car at night, a missile, a sword,
 *  a spark)
 *
 *  - The positions of the light at the last frames make the ribbon: it is long when the light goes fast, short when it
 *    goes slowly, and it bends when the light turns. Or the positions of the light as the camera saw them (see
 *    jo_3d_trail_set_seen(): a photo with a long exposure, the trail of a light that moves across the screen). Between 2 positions the ribbon follows a smooth curve through them
 *    (Catmull-Rom): no corner in the turns
 *  - The ribbon faces the camera and gets thinner toward its tail on the screen (to a point by default): its width is
 *    the one at the depth of its head, a tail that comes near the camera stays thin. It is bright on its center line and
 *    fades toward its edges and toward its tail (the gouraud shading of its vertices)
 *  - It is an ordinary mesh (trail->mesh): it is sorted with the other polygons, cut near the camera and fogged like them
 *  - Half transparent by default. The half transparency of the VDP1 can't add a light (it is the mean of the screen and
 *    the polygon) and draws twice the edges shared by 2 polygons (thin lines across the ribbon): on a dark and even
 *    background (a road at night) an opaque ribbon that fades into the color of the background looks the same, without
 *    these lines and faster to draw (jo_3d_set_mesh_transparency(trail->mesh, false))
 *  - Unused, it takes no room in the program and no time (its own file: nothing of it is linked)
 *
 *  Usage: jo_3d_create_trail() once, jo_3d_trail_set_colors(), then at each frame after the camera (its matrix is the
 *  current matrix) jo_3d_trail_add_point() with the position of the light and jo_3d_trail_draw()
 *  @remarks Cost: (rows - 1) x (points - 1) x steps polygons (3 rows, 5 with a core): the VDP1 time of their pixels is the
 *  cost that matters, keep the ribbons narrow
 *  @bug No known bugs.
 */

#ifndef __JO_LIGHT_TRAILS_H__
# define __JO_LIGHT_TRAILS_H__

#ifdef __cplusplus
extern "C" {
#endif

#ifdef JO_COMPILE_WITH_3D_SUPPORT

/** @brief Points of a trail at least (its head and one more) */
# define JO_3D_TRAIL_MIN_POINTS             (2)
/** @brief Parts of the curve between 2 positions at most (see jo_3d_create_trail()) */
# define JO_3D_TRAIL_MAX_STEPS              (8)
/** @brief Positions that make a part of the curve (the 2 around it and their neighbors) */
# define JO_3D_TRAIL_CURVE_POINTS           (4)

/** @brief A light trail (see jo_3d_create_trail()) */
typedef struct
{
    jo_3d_mesh                              *mesh;              // The ribbon: rows of vertices across it, one per point
    jo_pos3D_fixed                          *history;           // The last positions (a ring)
    jo_pos3D_fixed                          *world;             // The positions seen, put back in the world at a draw
    unsigned short                          capacity;           // Points at most
    unsigned short                          count;              // Points kept
    unsigned short                          newest;             // Index of the head in history
    unsigned short                          rows;               // Vertices across the ribbon (3, 5 with a core)
    unsigned short                          steps;              // Parts of the curve between 2 positions
    bool                                    seen;               // The positions in the view (see jo_3d_trail_set_seen())
    unsigned short                          gouraud;            // First gouraud table (address / 8), one per polygon
    jo_fixed                                core;               // Half width of the core / half width of the ribbon
    jo_fixed                                head_half_width;
    jo_fixed                                tail_half_width;
    jo_fixed                                (*weights)[JO_3D_TRAIL_CURVE_POINTS];      // Catmull-Rom weights of each step (steps x 4)
    unsigned short                          *kept;              // The points of the curve kept on the screen at the last draw (along)
    jo_color                                *colors;            // The color of each polygon (see jo_3d_trail_set_colors())
}                                           jo_3d_trail;

/** @brief Create a light trail
 *  @param point_count Positions kept (the frames of light behind the head, JO_3D_TRAIL_MIN_POINTS at least): 8 to 12 for
 *  a car
 *  @param steps Parts of the curve between 2 positions (1: straight from one position to the next one; 2 or 3: a smooth
 *  curve; JO_3D_TRAIL_MAX_STEPS at most)
 *  @param core Half width of a bright core / half width of the ribbon (Q16.16, below JO_FIXED_1), JO_FIXED_0: no core,
 *  the light falls from the center line to the edges
 *  @return The trail or JO_NULL if out of memory (memory or gouraud tables)
 *  @remarks The trail is white: see jo_3d_trail_set_colors()
 */
jo_3d_trail                                 *jo_3d_create_trail(const unsigned int point_count, const unsigned int steps,
                                                                const jo_fixed core);

/** @brief Free a trail (jo_3d_create_trail())
 *  @param trail Trail
 *  @remarks Its gouraud tables are given back like the ones of jo_3d_add_gouraud_tables(): free the trails in the reverse
 *  order of their creation
 */
void                                        jo_3d_free_trail(jo_3d_trail * const trail);

/** @brief Colors of a trail (at its head, they fade into the background color toward the tail)
 *  @param trail Trail
 *  @param center Color of the center line
 *  @param glow Color at the edge of the core (a trail with a core, see jo_3d_create_trail(); else not used)
 *  @param background Color of the edges and of the tail: the color behind the trail (its half transparency mixes it with
 *  the screen)
 */
void                                        jo_3d_trail_set_colors(jo_3d_trail * const trail, const jo_color center,
                                                                   const jo_color glow, const jo_color background);

/** @brief Width of a trail
 *  @param trail Trail
 *  @param head_half_width Half width at the head (world units, Q16.16)
 *  @param tail_half_width Half width at the tail (as seen at the depth of the head: the screen keeps the taper)
 *  @remarks Default: 1 unit at the head, 0 at the tail (a point)
 */
static  __jo_force_inline void              jo_3d_trail_set_width(jo_3d_trail * const trail, const jo_fixed head_half_width,
                                                                  const jo_fixed tail_half_width)
{
    trail->head_half_width = head_half_width;
    trail->tail_half_width = tail_half_width;
}

/** @brief The trail as the camera sees it (a photo with a long exposure): the positions of the light are kept in the
 *  view, and drawn around the camera of the frame. A light that moves across the screen leaves a trail (a car that
 *  changes its lane or takes a turn ahead of the camera, a car that slides); a light that the camera follows (the car of
 *  the player seen from behind on a straight road) leaves almost none
 *  @param trail Trail
 *  @param seen true: as the camera sees it; false: the way of the light in the world (the default)
 *  @remarks The positions kept are forgotten (jo_3d_trail_clear())
 */
static  __jo_force_inline void              jo_3d_trail_set_seen(jo_3d_trail * const trail, const bool seen)
{
    trail->seen = seen;
    trail->count = 0;
}

/** @brief Add the position of the light at this frame (the new head; the oldest point is forgotten when the trail is full)
 *  @param trail Trail
 *  @param position Position of the light (world)
 *  @remarks Once per frame: the length of the trail is the way of the light during its points. A trail seen by the camera
 *  (jo_3d_trail_set_seen()): after the camera (its matrix is the current matrix, the master CPU)
 */
void                                        jo_3d_trail_add_point(jo_3d_trail * const trail, const jo_pos3D_fixed * const position);

/** @brief Move the positions kept by a trail (world, not for a trail seen by the camera): a trail that follows a moving
 *  object shows only the way of the light around it (the rear lights of a car as a camera that follows the car sees
 *  them: no trail in a straight line, a trail in the turns and the slides; a sword around its fighter)
 *  @param trail Trail
 *  @param delta The way of the object since the last point (world), before jo_3d_trail_add_point()
 */
void                                        jo_3d_trail_move(jo_3d_trail * const trail, const jo_pos3D_fixed * const delta);

/** @brief Forget the points of a trail (the light jumps: a respawn, a new lap) */
static  __jo_force_inline void              jo_3d_trail_clear(jo_3d_trail * const trail)
{
    trail->count = 0;
}

/** @brief Draw a trail (after the camera: its matrix is the current matrix, the points are in the world)
 *  @param trail Trail
 *  @param eye Position of the camera (world): the ribbon faces it
 *  @return false if the VDP1 command table is full
 *  @remarks Its polygons are sorted on their nearest vertex: a trail just above the ground is drawn after it. The ribbon
 *  stops at the first point near the camera (the polygons cut by the near plane are slow, and that end is below the screen)
 */
bool                                        jo_3d_trail_draw(jo_3d_trail * const trail, const jo_pos3D_fixed * const eye);

#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
/** @brief Draw a trail on the slave CPU (see jo_3d_trail_draw(), between jo_3d_slave_begin() and jo_3d_slave_end())
 *  @param trail Trail
 *  @param eye Position of the camera (world)
 *  @return false if the command table of the slave CPU is full
 */
bool                                        jo_3d_slave_trail_draw(jo_3d_trail * const trail, const jo_pos3D_fixed * const eye);
#endif /* !JO_COMPILE_WITH_DUAL_CPU_SUPPORT */

#endif /* !JO_COMPILE_WITH_3D_SUPPORT */

#ifdef __cplusplus
}
#endif

#endif /* !__JO_LIGHT_TRAILS_H__ */

/*
** END OF FILE
*/
