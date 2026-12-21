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
/** @file path.h
 *  @author Johannes Fetz
 *
 *  @brief Ways through a level: the shortest way from a position to another through points the game gives (the 2 sides
 *  of each doorway between 2 rooms), for the enemies that hunt the player from room to room
 *
 *  - jo_path_build(): the points and a function that tells if nothing is between 2 points (the walls: jo_cells_ray_hit(),
 *    and the obstacles of the game). The lengths between the points that see each other are computed once (a ray for
 *    each pair: at the loading of the level)
 *  - jo_path_next_point(): the point to walk to now. The position itself when nothing is between, else the first point of
 *    the shortest way (Dijkstra on the points), the rays only toward the points of the room of each end (see jo/cell.h)
 *  - jo_path_follow(): the same for an enemy that walks (jo_path_follower): its way computed again every JO_PATH_PERIOD
 *    milliseconds or when the position it goes to moved, JO_PATH_BUDGET ways computed per frame at most (an alert of all
 *    the enemies in the same frame)
 *  @remarks Positions on the floor (Saturn Y: the feet); the rays at a height over the floor (see jo_path_build())
 */

#ifndef __JO_PATH_H__
# define __JO_PATH_H__

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Points of the ways at most */
# define JO_PATH_MAX_POINTS                 (64)
/** @brief The way of a follower is computed again after this time (milliseconds, see jo_path_follow()) */
# define JO_PATH_PERIOD                     (500)
/** @brief Ways computed per frame at most by jo_path_follow() (the others keep their next point one more frame) */
# define JO_PATH_BUDGET                     (1)
/** @brief A point nearer than this is reached (world units) */
# define JO_PATH_REACHED                    (20)
/** @brief The position a follower goes to moved: farther than this, its way is computed again (world units) */
# define JO_PATH_TARGET_MOVED               (32)
/** @brief Rays from a position toward the nearest points of its room (a ray costs 0.4 to 0.7 ms in a level of cells) */
# define JO_PATH_ROOM_RAYS                  (4)
/** @brief Rays toward the nearest points when the position is in no room that has points (a room without a doorway) */
# define JO_PATH_FALLBACK_RAYS              (3)

/** @brief An enemy that walks on the ways (see jo_path_follow()): set it to zero (jo_path_follower_reset()) when it spawns */
typedef struct
{
    int                             timer;          // Milliseconds until its way is computed again
    jo_fixed                        target_x;       // The position its way goes to
    jo_fixed                        target_z;
    jo_fixed                        x;              // Its next point (the position itself, or a point of the way)
    jo_fixed                        z;
    bool                            valid;          // x and z computed (the game can write them: its own way, see jo_path_follow())
}                                   jo_path_follower;

/** @brief Create the ways between points (the previous ones are freed)
 *  @param points Points on the floor (copied)
 *  @param count Number of points (up to JO_PATH_MAX_POINTS; 0: a level without doorways, jo_path_next_point() only goes
 *  straight to a position seen)
 *  @param pairs true: the points 2k and 2k + 1 are the 2 sides of a doorway, always joined (its door between them), and
 *  a position in the room of one of them sees both
 *  @param height Height of the rays over the floor (world units: the waist, over the furniture)
 *  @param step The room of a point: its floor can be this much over it (world units, see jo_cells_find())
 *  @param is_clear Nothing between 2 points (at the height of the rays, see jo_line_clear_function)
 *  @return false if there are too many points, an odd count of pairs, no is_clear or no memory
 *  @remarks A ray for each pair of points (13 doorways: 26 points, 325 rays, about 0.2 s)
 */
bool                                jo_path_build(const jo_pos3D_fixed * const points, const int count, const bool pairs,
                                                  const int height, const int step, const jo_line_clear_function is_clear);

/** @brief Free the ways (a new level) */
void                                jo_path_free(void);

/** @brief Number of points */
int                                 jo_path_count(void);

/** @brief A point of the ways
 *  @param index Index (0 to jo_path_count() - 1)
 *  @return The point on the floor
 */
const jo_pos3D_fixed                *jo_path_get_point(const int index);

/** @brief The point to walk to now on the way from a position to another
 *  @param from Position (on the floor)
 *  @param to Position to go to (on the floor)
 *  @param next The point to walk to (on the floor): to itself when nothing is between them, else a point of the way (output)
 *  @return false if no way was found or jo_path_build() was not called (next is to: the game can choose another way)
 *  @remarks The rays from to toward the points are kept JO_PATH_PERIOD milliseconds for the next calls while to doesn't
 *  move (all the enemies hunt the player: once for them all)
 */
bool                                jo_path_next_point(const jo_pos3D_fixed * const from, const jo_pos3D_fixed * const to,
                                                   jo_pos3D_fixed * const next);

/** @brief A follower ready to compute its way (its first call to jo_path_follow())
 *  @param follower Follower
 */
static  __jo_force_inline void      jo_path_follower_reset(jo_path_follower * const follower)
{
    follower->timer = 0;
    follower->valid = false;
}

/** @brief The point a follower walks to now (see jo_path_next_point()): its way kept JO_PATH_PERIOD milliseconds while to
 *  doesn't move and its next point is not reached, JO_PATH_BUDGET ways computed per frame at most
 *  @param follower Follower
 *  @param from Its position (on the floor)
 *  @param to Position to go to (on the floor)
 *  @param elapsed Milliseconds since its last call
 *  @param x The point to walk to (output)
 *  @param z The point to walk to (output)
 *  @return false if its way was computed now and none was found (x, z: to). The game can choose another way and write it
 *  in follower->x and follower->z: kept as its way
 */
bool                                jo_path_follow(jo_path_follower * const follower, const jo_pos3D_fixed * const from,
                                               const jo_pos3D_fixed * const to, const int elapsed, jo_fixed * const x,
                                               jo_fixed * const z);

/*
** Rails: a closed line of frames sampled every step (a race track, a ride, the way of a camera): the frame at a distance
** along it, the points across and over it, its turns
*/

/** @brief A frame of a rail: its position and its axes (unit vectors, Saturn Y: down) */
typedef struct
{
    jo_pos3D_fixed                  pos;
    jo_vector_fixed                 fwd;
    jo_vector_fixed                 right;
    jo_vector_fixed                 up;
}                                   jo_rail_frame;

/** @brief A rail: its frames (the data of the game, a file of the CD for example: not copied) */
typedef struct
{
    const jo_rail_frame             *frames;
    int                             count;
    jo_fixed                        step;           // Distance between 2 frames
    jo_fixed                        length;         // count x step: the distance of a lap
}                                   jo_rail;

/** @brief Start a rail on its frames
 *  @param rail Rail
 *  @param frames The frames, one every step along the line (the last one followed by the first one)
 *  @param count Number of frames
 *  @param step Distance between 2 frames
 */
void                                jo_rail_init(jo_rail * const rail, const jo_rail_frame * const frames, const int count,
                                                 const jo_fixed step);

/** @brief A distance along a rail brought back in its lap (0 to its length)
 *  @param rail Rail
 *  @param s Distance (any: before the start or after a lap)
 *  @return The distance in the lap
 */
jo_fixed                            jo_rail_wrap(const jo_rail * const rail, jo_fixed s);

/** @brief The frame of a rail before a distance
 *  @param rail Rail
 *  @param s Distance along it (any)
 *  @return Index of the frame
 */
int                                 jo_rail_sample(const jo_rail * const rail, const jo_fixed s);

/** @brief The frame of a rail at a distance: the 2 frames around it interpolated
 *  @param rail Rail
 *  @param s Distance along it (any)
 *  @param out The frame (its axes are about unit vectors)
 */
void                                jo_rail_frame_at(const jo_rail * const rail, const jo_fixed s, jo_rail_frame * const out);

/** @brief A point across and over a frame of a rail
 *  @param frame Frame
 *  @param across Distance on its right (left < 0)
 *  @param over Distance along its up
 *  @param out The point in the world
 */
void                                jo_rail_point(const jo_rail_frame * const frame, const jo_fixed across, const jo_fixed over,
                                                  jo_pos3D_fixed * const out);

/** @brief How fast a rail turns after a frame, toward an axis of this frame (its right: the turns, its up: the dips and the
 *  crests), in radians per unit of distance (16.16)
 *  @param rail Rail
 *  @param sample Index of the frame
 *  @param axis An axis of the frame (&rail->frames[sample].right or &rail->frames[sample].up)
 *  @return The turn toward the axis per unit (> 0: toward it)
 */
jo_fixed                            jo_rail_turn(const jo_rail * const rail, const int sample, const jo_vector_fixed * const axis);

#ifdef __cplusplus
}
#endif

#endif /* !__JO_PATH_H__ */

/*
** END OF FILE
*/
