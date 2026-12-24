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
/** @file maze.c
 *  @author Johannes Fetz
 *
 *  @brief A maze in 3D by the VDP2 (RBG0 and RBG1)
 *  @bug No known bugs.
 */

/*
** INCLUDES
*/
#include "jo/jo.h"
#include "internal/tools.h"

#ifdef JO_COMPILE_WITH_FS_SUPPORT

/** @brief Texels of a side of a square of light: a large cell of the floor */
# define JO_MAZE_LIGHT_SHIFT            (4)
/** @brief The light of a map entry of the floor: 16 groups of 16 colors */
# define JO_MAZE_GROUP_SHIFT            (4)
/** @brief The least way of a ray along an axis: its inverse stays in 32 bits */
# define JO_MAZE_LEAST_WAY              (JO_FIXED_1 / 64)
/** @brief The rows of a column (see jo_vdp2_set_pair_columns()): the picture of the walls is seen again after them */
# define JO_MAZE_ROW_LINES              (JO_TV_HEIGHT / 8)
/** @brief The walls are seen a little farther than their height: the depths are cut by rows */
# define JO_MAZE_WALL_MARGIN            (4)
/** @brief The farthest floor displayed */
# define JO_MAZE_FLOOR_FARTHEST         (JO_INT_TO_FIXED(16))
# define JO_MAZE_SIDE_LIGHT             (192)
# define JO_MAZE_SPRITE_NEAREST         (32)

/** @brief The floor: 16 colors, 4 x 4 pages of 32 x 32 large cells */
# define JO_MAZE_CELL_BYTES             (128)
# define JO_MAZE_PAGES                  (4)
# define JO_MAZE_PAGE_CELLS             (32)
# define JO_MAZE_PAGE_ENTRIES           (JO_MAZE_PAGE_CELLS * JO_MAZE_PAGE_CELLS)

enum {JO_MAZE_BANK_WALLS, JO_MAZE_BANK_FLOOR = 2};
enum {JO_MAZE_VRAM_WALLS, JO_MAZE_VRAM_FLOOR, JO_MAZE_VRAM_MAP};

/** @brief The start of the file. Then: the cells, the light, the objects, the cells of the floor, the walls, the sprites */
typedef struct
{
    short                               map_shift;
    short                               cell_shift;
    short                               wall_height;
    short                               floor_side;
    short                               objects_count;
    short                               sprites_count;
    short                               unused[2];
    jo_color                            wall_colors[JO_PALETTE_MAX_COLORS + 1];
    jo_color                            floor_colors[JO_PALETTE_MAX_COLORS + 1];
}                                       jo_maze_file;

/** @brief The light along a wall, mixed between 2 squares
 *  @param square The first square of a line of squares
 *  @param step Squares from one to the next
 *  @param mask Squares of a side of the world - 1
 *  @param place Place along the wall (texels, 16.16)
 */
static  __jo_force_inline int           jo_vdp2_maze_light_along(const unsigned char * const square, const int step, const int mask, jo_fixed place)
{
    int                                 first;
    int                                 part;

    // (the light of a square is the one of its middle)
    place -= JO_INT_TO_FIXED(1 << (JO_MAZE_LIGHT_SHIFT - 1));
    first = place >> (16 + JO_MAZE_LIGHT_SHIFT);
    part = (place >> (8 + JO_MAZE_LIGHT_SHIFT)) & 0xFF;
    return ((square[(first & mask) * step] * (256 - part) + square[((first + 1) & mask) * step] * part) >> 8);
}

/** @brief A ray for each column: the distance of its wall (in units of the focal), then the light of this place */
static void                             jo_vdp2_maze_cast(const int first, const int end, void *data)
{
    jo_vdp2_maze                        *maze;
    const unsigned char                 *cells;
    jo_fixed                            way_x;
    jo_fixed                            way_z;
    jo_fixed                            next_x;
    jo_fixed                            next_z;
    jo_fixed                            step_x;
    jo_fixed                            step_z;
    jo_fixed                            depth;
    jo_fixed                            farthest;
    jo_fixed                            side;
    int                                 cell_x;
    int                                 cell_z;
    int                                 side_x;
    int                                 side_z;
    int                                 mask;
    int                                 size;
    int                                 light_mask;
    int                                 light;
    int                                 place;
    int                                 column;
    int                                 squares;
    int                                 start_x;
    int                                 start_z;

    maze = (jo_vdp2_maze *)data;
    cells = maze->cells;
    farthest = maze->farthest;
    size = (int)__jo_bits[maze->grid.map_shift];
    mask = size - 1;
    squares = (int)__jo_bits[maze->grid.cell_shift - JO_MAZE_LIGHT_SHIFT];
    side = JO_FIXED_1 << maze->grid.cell_shift;
    light_mask = (jo_grid_get_size(&maze->grid) >> JO_MAZE_LIGHT_SHIFT) - 1;
    start_x = maze->x >> maze->grid.cell_shift;
    start_z = maze->z >> maze->grid.cell_shift;
    for (column = first; column < end; ++column)
    {
        // (the way of the ray for a depth of 1.0, in texels)
        way_x = maze->focal * maze->sine + (column - JO_VDP2_PAIR_COLUMNS / 2) * maze->cosine;
        way_z = maze->focal * maze->cosine - (column - JO_VDP2_PAIR_COLUMNS / 2) * maze->sine;
        cell_x = start_x >> 16;
        cell_z = start_z >> 16;
        side_x = way_x < 0 ? -1 : 1;
        side_z = way_z < 0 ? -1 : 1;
        way_x = JO_MAX(JO_ABS(way_x), JO_MAZE_LEAST_WAY);
        way_z = JO_MAX(JO_ABS(way_z), JO_MAZE_LEAST_WAY);
        // The depth of the next side of a cell, along x and along z
        step_x = jo_fixed_div(side, way_x);
        step_z = jo_fixed_div(side, way_z);
        next_x = start_x & (JO_FIXED_1 - 1);
        next_x = jo_fixed_mult(side_x < 0 ? next_x : JO_FIXED_1 - next_x, step_x);
        next_z = start_z & (JO_FIXED_1 - 1);
        next_z = jo_fixed_mult(side_z < 0 ? next_z : JO_FIXED_1 - next_z, step_z);
        for (;;)
        {
            if (next_x < next_z)
            {
                cell_x += side_x;
                depth = next_x;
                if (cells[(cell_z & mask) * size + (cell_x & mask)])
                {
                    place = (cell_x + (side_x < 0)) * squares - (side_x > 0);
                    light = jo_vdp2_maze_light_along(maze->light + (place & light_mask), light_mask + 1, light_mask, maze->z + side_z * jo_fixed_mult(way_z, depth));
                    break;
                }
                next_x += step_x;
            }
            else
            {
                cell_z += side_z;
                depth = next_z;
                if (cells[(cell_z & mask) * size + (cell_x & mask)])
                {
                    place = (cell_z + (side_z < 0)) * squares - (side_z > 0);
                    light = jo_vdp2_maze_light_along(maze->light + (place & light_mask) * (light_mask + 1), 1, light_mask, maze->x + side_x * jo_fixed_mult(way_x, depth));
                    light = (light * maze->side_light) >> 8;
                    break;
                }
                next_z += step_z;
            }
            if (depth > farthest)
                break;
        }
        maze->columns[column] = depth > farthest ? JO_VDP2_NO_LONG_DEPTH : JO_VDP2_LONG_DEPTH(depth, light / (256 / JO_VDP2_DEPTH_COLORS));
    }
}

void                                    jo_vdp2_maze_draw(jo_vdp2_maze * const maze, const jo_fixed x, const jo_fixed z, const jo_angle yaw)
{
    jo_vdp2_rotation_parameter          walls;
    jo_vdp2_rotation_parameter          ground;
    jo_vector_fixed                     column;
    jo_vector_fixed                     line;

    maze->x = x;
    maze->z = z;
    jo_sincos_angle(yaw, &maze->sine, &maze->cosine);
    jo_core_split_rows(&maze->split, jo_vdp2_maze_cast, maze, JO_VDP2_PAIR_COLUMNS);
    jo_vdp2_set_pair_columns(maze->columns, JO_MAX(maze->eye_height, maze->wall_height - maze->eye_height) + JO_MAZE_WALL_MARGIN);
    // (the column of the picture is x + z: a wall along x and a wall along z use the same matrix)
    jo_memset(&line, 0, sizeof(line));
    column = line;
    column.x = maze->cosine - maze->sine;
    column.z = maze->sine + maze->cosine;
    line.y = JO_FIXED_1;
    jo_vdp2_rotation_init(&walls, JO_VDP2_PAIR_COLUMNS / 2, JO_TV_HEIGHT / 2, maze->focal);
    jo_vdp2_rotation_set_axes(&walls, &column, &line, x + z, JO_INT_TO_FIXED(maze->wall_height - maze->eye_height));
    jo_vdp2_rotation_init(&ground, JO_VDP2_PAIR_COLUMNS / 2, JO_TV_HEIGHT / 2, maze->focal);
    jo_vdp2_rotation_set_ground(&ground, yaw, JO_FIXED_1, 0, JO_FIXED_1, x, z);
    jo_vdp2_set_pair_rotation(&walls, &ground);
}

/** @brief The depth of the wall of a column (no wall: the farthest one) */
static  __jo_force_inline jo_fixed      jo_vdp2_maze_get_depth(const jo_vdp2_maze * const maze, const int column)
{
    return (maze->columns[column] & JO_VDP2_NO_LONG_DEPTH ? maze->farthest : (jo_fixed)(maze->columns[column] & JO_VDP2_LONG_DEPTH_MASK));
}

int                                     jo_vdp2_maze_get_distance(const jo_vdp2_maze * const maze, const int column)
{
    return (jo_fixed2int(jo_vdp2_maze_get_depth(maze, column) * maze->focal));
}

bool                                    jo_vdp2_maze_draw_sprite(const jo_vdp2_maze * const maze, const int sprite_id, const int x, const int z, const int bottom,
                                                                 const jo_fixed texels)
{
    jo_pos2D_fixed                      points[4];
    jo_fixed                            forward;
    jo_fixed                            right;
    jo_fixed                            depth;
    jo_fixed                            scale;
    int                                 first;
    int                                 end;
    int                                 left_side;
    int                                 right_side;
    int                                 distance;

    forward = jo_grid_look(&maze->grid, maze->x, maze->z, maze->sine, maze->cosine, x, z, &right);
    if (forward < JO_INT_TO_FIXED(JO_MAZE_SPRITE_NEAREST) || forward > maze->farthest * maze->focal)
        return (false);
    depth = jo_int_div(forward, maze->focal);
    scale = jo_fixed_div(JO_INT_TO_FIXED(maze->focal), forward);
    points[2].y = points[3].y = JO_INT_TO_FIXED(JO_TV_HEIGHT / 2) + (maze->eye_height - bottom) * scale;
    right = JO_INT_TO_FIXED(JO_VDP2_PAIR_COLUMNS / 2) + jo_fixed_mult(right, scale);
    scale = jo_fixed_mult(scale, texels);
    points[0].x = points[3].x = right - jo_sprite_get_width(sprite_id) * scale / 2;
    points[1].x = points[2].x = points[0].x + jo_sprite_get_width(sprite_id) * scale;
    points[0].y = points[1].y = points[2].y - jo_sprite_get_height(sprite_id) * scale;
    first = left_side = JO_MAX(jo_fixed2int(points[0].x), 0);
    end = right_side = JO_MIN(jo_fixed2int(points[1].x) + 1, JO_VDP2_PAIR_COLUMNS);
    while (first < end && jo_vdp2_maze_get_depth(maze, first) < depth)
        ++first;
    while (first < end && jo_vdp2_maze_get_depth(maze, end - 1) < depth)
        --end;
    if (first >= end)
        return (false);
    if (first == left_side && end == right_side)
    {
        jo_sprite_draw_4p_fixed(sprite_id, points, forward, false);
        return (true);
    }
    distance = jo_fixed2int(forward) + 1;
    jo_sprite_set_clipping_area((unsigned int)first, 0, (unsigned int)(end - first), JO_TV_HEIGHT, distance);
    jo_sprite_enable_clipping(false);
    jo_sprite_draw_4p_fixed(sprite_id, points, forward, false);
    jo_sprite_disable_clipping();
    return (true);
}

/** @brief The depths of the floor and of the ceiling: always the same ones */
static void                             jo_vdp2_maze_set_floor(const jo_vdp2_maze * const maze)
{
    unsigned int                        lines[JO_VDP2_PAIR_LINES];
    int                                 distance;
    int                                 depth;
    int                                 y;

    for (JO_ZERO(y); y < JO_VDP2_PAIR_LINES; ++y)
    {
        // (the middle of the line, in half lines)
        distance = 2 * y + 1 - JO_TV_HEIGHT;
        depth = jo_int_div((distance < 0 ? maze->wall_height - maze->eye_height : maze->eye_height) * JO_FIXED_2, JO_ABS(distance));
        lines[y] = depth < JO_MAZE_FLOOR_FARTHEST ? JO_VDP2_LONG_DEPTH(depth, 0) : JO_VDP2_NO_LONG_DEPTH;
    }
    jo_vdp2_set_pair_lines(lines);
}

/** @brief The map of the floor: its cells repeated, with the light of their squares */
static void                             jo_vdp2_maze_make_map(const jo_vdp2_maze * const maze, unsigned short * const map, const int floor_side)
{
    const char                          *floor;
    int                                 mask;
    int                                 x;
    int                                 y;
    int                                 page;

    floor = (const char *)maze->vram[JO_MAZE_VRAM_FLOOR];
    mask = (jo_grid_get_size(&maze->grid) >> JO_MAZE_LIGHT_SHIFT) - 1;
    for (JO_ZERO(y); y < JO_MAZE_PAGES * JO_MAZE_PAGE_CELLS; ++y)
        for (JO_ZERO(x); x < JO_MAZE_PAGES * JO_MAZE_PAGE_CELLS; ++x)
        {
            page = y / JO_MAZE_PAGE_CELLS * JO_MAZE_PAGES + x / JO_MAZE_PAGE_CELLS;
            map[page * JO_MAZE_PAGE_ENTRIES + y % JO_MAZE_PAGE_CELLS * JO_MAZE_PAGE_CELLS + x % JO_MAZE_PAGE_CELLS] =
                jo_vdp2_large_map_entry(floor + ((y & (floor_side - 1)) * floor_side + (x & (floor_side - 1))) * JO_MAZE_CELL_BYTES,
                                        maze->light[(y & mask) * (mask + 1) + (x & mask)] >> JO_MAZE_GROUP_SHIFT);
        }
}

/** @brief The screens of a maze, from what is after its objects in the file */
static bool                             jo_vdp2_maze_show(jo_vdp2_maze * const maze, const jo_maze_file * const file, const unsigned char *data)
{
    jo_vdp2_rotation_plane              ground;
    jo_palette                          palettes[2];
    jo_img                              image;
    unsigned short                      *map;
    unsigned int                        size;
    int                                 id;
    int                                 i;

    maze->vram[JO_MAZE_VRAM_WALLS] = jo_vdp2_malloc_bank(JO_MAZE_BANK_WALLS);
    maze->vram[JO_MAZE_VRAM_FLOOR] = jo_vdp2_malloc_bank(JO_MAZE_BANK_FLOOR);
    maze->vram[JO_MAZE_VRAM_MAP] = jo_vdp2_malloc(JO_VDP2_RAM_USER, (JO_MAZE_PAGES * JO_MAZE_PAGES + 1) * JO_MAZE_PAGE_ENTRIES * sizeof(*map));
    for (JO_ZERO(i); i < JO_COUNT_OF(maze->vram); ++i)
        if (maze->vram[i] == JO_NULL)
            return (false);
    for (JO_ZERO(i); i < JO_COUNT_OF(palettes); ++i)
        jo_create_palette(&palettes[i]);
    size = (unsigned int)(file->floor_side * file->floor_side * JO_MAZE_CELL_BYTES);
    jo_dma_copy(data, maze->vram[JO_MAZE_VRAM_FLOOR], size);
    data += size;
    size = (unsigned int)(file->wall_height * JO_VDP2_PAIR_WIDTH);
    jo_dma_copy(data, maze->vram[JO_MAZE_VRAM_WALLS], size);
    data += size;
    jo_dma_fill32((char *)maze->vram[JO_MAZE_VRAM_WALLS] + size, 0, JO_VDP2_PAIR_HEIGHT * JO_VDP2_PAIR_WIDTH - size);
    // (a page is aligned on its size)
    size = JO_MAZE_PAGE_ENTRIES * sizeof(*map);
    map = (unsigned short *)(((unsigned int)maze->vram[JO_MAZE_VRAM_MAP] + size - 1) & ~(size - 1));
    jo_vdp2_maze_make_map(maze, map, file->floor_side);
    jo_memset(&ground, 0, sizeof(ground));
    ground.cells = maze->vram[JO_MAZE_VRAM_FLOOR];
    ground.colors16 = ground.large_cells = true;
    ground.palette_id = palettes[1].id;
    for (JO_ZERO(i); i < JO_COUNT_OF(ground.pages); ++i)
        ground.pages[i] = map + i * JO_MAZE_PAGE_ENTRIES;
    if (!jo_vdp2_enable_rotation_pair((const unsigned char *)maze->vram[JO_MAZE_VRAM_WALLS], palettes[0].id, &ground))
        return (false);
    jo_palette_set_colors(&palettes[0], 1, file->wall_colors + 1, JO_PALETTE_MAX_COLORS);
    jo_palette_set_colors(&palettes[1], 1, file->floor_colors + 1, JO_PALETTE_MAX_COLORS);
    jo_vdp2_maze_set_floor(maze);
    for (JO_ZERO(i); i < file->sprites_count; ++i)
    {
        image.width = ((const unsigned short *)data)[0];
        image.height = ((const unsigned short *)data)[1];
        data += 2 * sizeof(short);
        image.data = (unsigned short *)data;
        data += (unsigned int)image.width * image.height * sizeof(*image.data);
        if ((id = jo_sprite_add(&image)) < 0)
            return (false);
        if (!i)
            maze->first_sprite = id;
    }
    return (true);
}

jo_vdp2_maze                            *jo_vdp2_load_maze(const char * const filename, const int eye_height, const int focal)
{
    jo_vdp2_maze                        *maze;
    const jo_maze_file                  *file;
    unsigned int                        cells;
    unsigned int                        squares;
    unsigned int                        size;

    file = (const jo_maze_file *)jo_fs_read_file(filename, JO_NULL);
    if (file == JO_NULL)
        return (JO_NULL);
    cells = __jo_bits[2 * file->map_shift];
    squares = __jo_bits[2 * (file->map_shift + file->cell_shift - JO_MAZE_LIGHT_SHIFT)];
    size = cells + squares + (unsigned int)file->objects_count * sizeof(*maze->objects);
    maze = (jo_vdp2_maze *)jo_malloc(sizeof(*maze) + size);
    if (maze == JO_NULL)
    {
        jo_free(file);
        return (JO_NULL);
    }
    jo_memset(maze, 0, sizeof(*maze));
    maze->cells = (unsigned char *)(maze + 1);
    jo_memcpy(maze->cells, file + 1, size);
    maze->light = maze->cells + cells;
    maze->objects = (const jo_vdp2_maze_object *)(maze->light + squares);
    maze->objects_count = file->objects_count;
    maze->grid.cells = maze->cells;
    maze->grid.map_shift = file->map_shift;
    maze->grid.cell_shift = file->cell_shift;
    maze->side_light = JO_MAZE_SIDE_LIGHT;
    maze->wall_height = file->wall_height;
    maze->eye_height = eye_height;
    maze->focal = focal;
    // (a row never reaches the next picture of the walls)
    maze->farthest = JO_INT_TO_FIXED(JO_VDP2_PAIR_HEIGHT - JO_MAX(eye_height, file->wall_height - eye_height)) / JO_MAZE_ROW_LINES;
    if (!jo_vdp2_maze_show(maze, file, (const unsigned char *)(file + 1) + size))
    {
        jo_vdp2_free_maze(maze);
        maze = JO_NULL;
    }
    jo_free(file);
    return (maze);
}

void                                    jo_vdp2_free_maze(jo_vdp2_maze * const maze)
{
    int                                 i;

    jo_vdp2_disable_rotation_pair();
    for (JO_ZERO(i); i < JO_COUNT_OF(maze->vram); ++i)
        if (maze->vram[i] != JO_NULL)
            jo_vdp2_free(maze->vram[i]);
    jo_free(maze);
}

#endif /* !JO_COMPILE_WITH_FS_SUPPORT */

/*
** END OF FILE
*/
