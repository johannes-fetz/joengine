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
/** @file maze.h
 *  @author Johannes Fetz
 *
 *  @brief A maze in 3D by the VDP2: textured walls, floor and ceiling, without polygon and without work per pixel
 *  @bug No known bugs.
 */

#ifndef __JO_MAZE_H__
# define __JO_MAZE_H__

#ifdef __cplusplus
extern "C" {
#endif

#ifdef JO_COMPILE_WITH_FS_SUPPORT

/*
** Corridors and rooms made of square cells, seen with an exact perspective at the resolution of the screen
**
** RBG0 is the walls, RBG1 the floor and the ceiling (jo_vdp2_enable_rotation_pair()): the 2 CPUs only find the wall of each column of the
** screen. The VDP1 has nothing to draw: it is free for the monsters and the objects. The files are made by Compiler/COMMON/jo_maze.py.
*/

/** @brief Something placed by the tool: a torch, a monster, a key. What it is: the game knows */
typedef struct
{
    /** @brief Texels */
    short                           x;
    short                           z;
    short                           kind;
    short                           value;
}                                   jo_vdp2_maze_object;

/** @brief A maze */
typedef struct
{
    /** @brief For jo_grid_get(), jo_grid_move_with_pad() */
    jo_grid                         grid;
    /** @brief The cells of the grid: the game can change them (a wall that opens) */
    unsigned char                   *cells;
    /** @brief The light (0 to 255) of each square of 16 x 16 texels, line by line */
    unsigned char                   *light;
    /** @brief The light on the walls along x (256: the same as on the ones along z) */
    int                             side_light;
    /** @brief Texels: from the floor to the ceiling, from the floor to the eye */
    int                             wall_height;
    int                             eye_height;
    /** @brief Distance from the eye to the screen (pixels) */
    int                             focal;
    const jo_vdp2_maze_object       *objects;
    int                             objects_count;
    /** @brief The sprites of the file have the numbers first_sprite, first_sprite + 1... */
    int                             first_sprite;
    /** @brief (internal) */
    jo_fixed                        farthest;
    jo_fixed                        x;
    jo_fixed                        z;
    jo_fixed                        sine;
    jo_fixed                        cosine;
    jo_core_split                   split;
    void                            *vram[3];
    unsigned int                    columns[JO_VDP2_PAIR_COLUMNS];
}                                   jo_vdp2_maze;

/** @brief Load a maze and show it
 *  @param filename File (8.3) made by jo_maze.py
 *  @param eye_height From the floor to the eye (texels)
 *  @param focal Distance from the eye to the screen (pixels): 160 is a view of 90 degrees
 *  @return The maze, JO_NULL if the file is not found or if there is no memory
 *  @remarks Before the other screens: it takes the 4 banks of the VDP2 (see jo_vdp2_enable_rotation_pair()). The text: jo_font_create_printf()
 *  @remarks The light of the walls is added to them: jo_vdp2_set_depth_light() gives its color
 */
jo_vdp2_maze                        *jo_vdp2_load_maze(const char * const filename, const int eye_height, const int focal);

/** @brief Hide a maze and free its memory (not its sprites nor its 2 palettes) */
void                                jo_vdp2_free_maze(jo_vdp2_maze * const maze);

/** @brief Draw the maze seen by an eye, once per frame (the work of the 2 CPUs)
 *  @param maze Maze
 *  @param x Place of the eye (texels, 16.16)
 *  @param z The same
 *  @param yaw Its direction: 0 toward + z, a quarter of a turn toward + x
 *  @remarks The walls are seen until about 6 times focal for walls of 128 texels: no corridor longer
 */
void                                jo_vdp2_maze_draw(jo_vdp2_maze * const maze, const jo_fixed x, const jo_fixed z, const jo_angle yaw);

/** @brief The distance of the wall of a column, after jo_vdp2_maze_draw(): what a shot hits
 *  @param maze Maze
 *  @param column 0 to JO_VDP2_PAIR_COLUMNS - 1
 *  @return Distance along the view (texels)
 */
int                                 jo_vdp2_maze_get_distance(const jo_vdp2_maze * const maze, const int column);

/** @brief Draw a sprite that stands in the maze, cut by the walls in front of it, after jo_vdp2_maze_draw()
 *  @param maze Maze
 *  @param sprite_id Sprite
 *  @param x Its place (texels)
 *  @param z The same
 *  @param bottom From the floor to its lowest line (texels)
 *  @param texels Texels for a pixel of the sprite (16.16)
 *  @return false if it is not seen
 */
bool                                jo_vdp2_maze_draw_sprite(const jo_vdp2_maze * const maze, const int sprite_id, const int x, const int z, const int bottom,
                                                             const jo_fixed texels);

#endif /* !JO_COMPILE_WITH_FS_SUPPORT */

#ifdef __cplusplus
}
#endif

#endif /* !__JO_MAZE_H__ */

/*
** END OF FILE
*/
