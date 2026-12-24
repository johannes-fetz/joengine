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
/** @file grid.h
 *  @author Johannes Fetz
 *
 *  @brief A world of square cells seen from above (a maze, the streets of a city): what is free, who walks in it
 *  @bug No known bugs.
 */

#ifndef __JO_GRID_H__
# define __JO_GRID_H__

#ifdef __cplusplus
extern "C" {
#endif

/** @brief A world of square cells, repeated on its 2 axes */
typedef struct
{
    /** @brief 1 << map_shift lines of as many cells. 0: free, anything else: a wall */
    const unsigned char             *cells;
    int                             map_shift;
    /** @brief Texels of a side of a cell: 1 << cell_shift */
    int                             cell_shift;
}                                   jo_grid;

/** @brief A tour along the free cells, in the middle of them: ahead, a turn in a crossing (by chance), back in a dead end */
typedef struct
{
    /** @brief The side of the cell where the walker came in (texels), its direction (0: + z, 1: + x, 2: - z, 3: - x), its turn (- 1, 0, 1,
     *  2: back), its way in the cell (texels, 16.16) */
    int                             start_x;
    int                             start_z;
    int                             direction;
    int                             turn;
    jo_fixed                        place;
}                                   jo_grid_tour;

/** @brief Someone who walks: the eye of the player, an enemy */
typedef struct
{
    /** @brief Its place (texels, 16.16), its direction (0 toward + z, a quarter of a turn toward + x) */
    jo_fixed                        x;
    jo_fixed                        z;
    jo_angle                        yaw;
    /** @brief From its middle to its sides (texels) */
    int                             size;
    /** @brief For jo_grid_move_with_pad(), for 1 / 60 s: texels (16.16), angle, how many times faster with A */
    jo_fixed                        speed;
    int                             turn_speed;
    int                             run;
    /** @brief true: it follows its tour until a key of the pad is pressed */
    bool                            automatic;
    jo_grid_tour                    tour;
}                                   jo_grid_walker;

/** @brief Texels of a side of the world */
int                                 jo_grid_get_size(const jo_grid * const grid);

/** @brief The value of the cell of a place
 *  @param grid World
 *  @param x Place (texels)
 *  @param z The same
 *  @return 0: free
 */
int                                 jo_grid_get(const jo_grid * const grid, const int x, const int z);

/** @brief Put a walker in the middle of a free cell, at the start of a tour
 *  @param grid World
 *  @param walker Walker (its size and its speeds are not changed)
 *  @param cell_x The cell
 *  @param cell_z The same
 */
void                                jo_grid_start(const jo_grid * const grid, jo_grid_walker * const walker, const int cell_x, const int cell_z);

/** @brief Move a walker, stopped by the walls: it slides along them
 *  @param grid World
 *  @param walker Walker
 *  @param forward Its move ahead (texels, 16.16, less than its size)
 *  @param right Its move to its right (the same)
 */
void                                jo_grid_move(const jo_grid * const grid, jo_grid_walker * const walker, const jo_fixed forward, const jo_fixed right);

/** @brief Go on with the tour of a walker
 *  @param grid World
 *  @param walker Walker: its place and its direction are set
 *  @param move Texels (16.16)
 */
void                                jo_grid_follow_tour(const jo_grid * const grid, jo_grid_walker * const walker, const jo_fixed move);

/** @brief Move a walker with the pad 1, once per frame: up, down, L, R to walk, left, right to turn, A to run, start: automatic again
 *  @param grid World
 *  @param walker Walker
 */
void                                jo_grid_move_with_pad(const jo_grid * const grid, jo_grid_walker * const walker);

/** @brief A place seen by an eye: the world is repeated, the nearest one is taken
 *  @param grid World
 *  @param eye_x The eye (texels, 16.16)
 *  @param eye_z The same
 *  @param sine The sine of its direction
 *  @param cosine Its cosine
 *  @param x Place (texels)
 *  @param z The same
 *  @param right Its distance to the right of the eye (texels, 16.16)
 *  @return Its distance ahead of the eye
 */
jo_fixed                            jo_grid_look(const jo_grid * const grid, const jo_fixed eye_x, const jo_fixed eye_z, const jo_fixed sine, const jo_fixed cosine,
                                                 const int x, const int z, jo_fixed * const right);

#ifdef __cplusplus
}
#endif

#endif /* !__JO_GRID_H__ */

/*
** END OF FILE
*/
