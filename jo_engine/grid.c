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
/** @file grid.c
 *  @author Johannes Fetz
 *
 *  @brief A world of square cells seen from above
 *  @bug No known bugs.
 */

/*
** INCLUDES
*/
#include "jo/jo.h"
#include "internal/tools.h"

/** @brief The way of each direction, a quarter of a turn from the one before */
static const signed char                __jo_grid_ways[4][2] = {{0, 1}, {1, 0}, {0, -1}, {-1, 0}};
# define JO_GRID_QUARTER                (JO_DEG_TO_ANGLE(90))
/** @brief pi / 4 (16.16): the length of a turn, a quarter of a circle, for a cell */
# define JO_GRID_TURN_LENGTH            (JO_FLOAT_TO_FIXED(0.7854f))
/** @brief jo_grid_tour.turn: a dead end */
# define JO_GRID_BACK                   (2)

int                                     jo_grid_get_size(const jo_grid * const grid)
{
    return ((int)__jo_bits[grid->cell_shift + grid->map_shift]);
}

int                                     jo_grid_get(const jo_grid * const grid, const int x, const int z)
{
    unsigned int                        mask;

    mask = __jo_bits[grid->map_shift] - 1;
    return (grid->cells[(((unsigned int)(z >> grid->cell_shift) & mask) << grid->map_shift) + ((unsigned int)(x >> grid->cell_shift) & mask)]);
}

void                                    jo_grid_start(const jo_grid * const grid, jo_grid_walker * const walker, const int cell_x, const int cell_z)
{
    const signed char                   *way;
    int                                 cell;
    int                                 x;
    int                                 z;

    cell = (int)__jo_bits[grid->cell_shift];
    x = cell_x * cell + cell / 2;
    z = cell_z * cell + cell / 2;
    walker->x = JO_INT_TO_FIXED(x);
    walker->z = JO_INT_TO_FIXED(z);
    JO_ZERO(walker->tour.turn);
    for (JO_ZERO(walker->tour.direction); walker->tour.direction < JO_COUNT_OF(__jo_grid_ways) - 1; ++walker->tour.direction)
        if (!jo_grid_get(grid, x + __jo_grid_ways[walker->tour.direction][0] * cell, z + __jo_grid_ways[walker->tour.direction][1] * cell))
            break;
    way = __jo_grid_ways[walker->tour.direction];
    walker->yaw = (jo_angle)(walker->tour.direction * JO_GRID_QUARTER);
    walker->tour.start_x = x - way[0] * cell / 2;
    walker->tour.start_z = z - way[1] * cell / 2;
    walker->tour.place = JO_INT_TO_FIXED(cell / 2);
    walker->automatic = true;
}

void                                    jo_grid_move(const jo_grid * const grid, jo_grid_walker * const walker, const jo_fixed forward, const jo_fixed right)
{
    jo_fixed                            sine;
    jo_fixed                            cosine;
    jo_fixed                            move;
    jo_fixed                            mask;
    int                                 x;
    int                                 z;

    // (it only turns, or goes along one axis: no cell to look for)
    if (forward != 0 || right != 0)
    {
        jo_sincos_angle(walker->yaw, &sine, &cosine);
        move = jo_fixed_mult(forward, sine) + jo_fixed_mult(right, cosine);
        if (move != 0)
        {
            x = jo_fixed2int(walker->x + move) + (move < 0 ? -walker->size : walker->size);
            z = jo_fixed2int(walker->z);
            if (!jo_grid_get(grid, x, z - walker->size + 1) && !jo_grid_get(grid, x, z + walker->size - 1))
                walker->x += move;
        }
        move = jo_fixed_mult(forward, cosine) - jo_fixed_mult(right, sine);
        if (move != 0)
        {
            x = jo_fixed2int(walker->x);
            z = jo_fixed2int(walker->z + move) + (move < 0 ? -walker->size : walker->size);
            if (!jo_grid_get(grid, x - walker->size + 1, z) && !jo_grid_get(grid, x + walker->size - 1, z))
                walker->z += move;
        }
    }
    mask = JO_INT_TO_FIXED(jo_grid_get_size(grid)) - 1;
    walker->x &= mask;
    walker->z &= mask;
}

/** @brief The way in a cell */
static jo_fixed                         jo_grid_tour_length(const jo_grid_tour * const tour, const int cell)
{
    if (tour->turn == JO_GRID_BACK)
        return (JO_INT_TO_FIXED(cell) + 2 * cell * JO_GRID_TURN_LENGTH);
    return (tour->turn ? cell * JO_GRID_TURN_LENGTH : JO_INT_TO_FIXED(cell));
}

void                                    jo_grid_follow_tour(const jo_grid * const grid, jo_grid_walker * const walker, const jo_fixed move)
{
    jo_grid_tour                        *tour;
    const signed char                   *way;
    const signed char                   *side_way;
    jo_fixed                            length;
    jo_fixed                            along;
    jo_fixed                            across;
    jo_fixed                            mask;
    jo_angle                            angle;
    int                                 half;
    int                                 side;
    int                                 try;

    tour = &walker->tour;
    half = (int)__jo_bits[grid->cell_shift] / 2;
    mask = JO_INT_TO_FIXED(jo_grid_get_size(grid)) - 1;
    length = jo_grid_tour_length(tour, 2 * half);
    tour->place += move;
    if (tour->place >= length)
    {
        // The next cell: from the middle of its side
        tour->place -= length;
        side = (tour->direction + tour->turn) & 3;
        tour->start_x = (tour->start_x + (__jo_grid_ways[tour->direction][0] + __jo_grid_ways[side][0]) * half) & (jo_grid_get_size(grid) - 1);
        tour->start_z = (tour->start_z + (__jo_grid_ways[tour->direction][1] + __jo_grid_ways[side][1]) * half) & (jo_grid_get_size(grid) - 1);
        tour->direction = side;
        // (a way without a wall)
        tour->turn = jo_random(3) - 2;
        way = __jo_grid_ways[tour->direction];
        for (JO_ZERO(try); try < 3; ++try)
        {
            side_way = __jo_grid_ways[(tour->direction + tour->turn) & 3];
            if (!jo_grid_get(grid, tour->start_x + (way[0] + side_way[0]) * half + side_way[0], tour->start_z + (way[1] + side_way[1]) * half + side_way[1]))
                break;
            tour->turn = tour->turn == 1 ? -1 : tour->turn + 1;
        }
        if (try == 3)
            tour->turn = JO_GRID_BACK;
        length = jo_grid_tour_length(tour, 2 * half);
    }
    along = tour->place;
    JO_ZERO(across);
    walker->yaw = (jo_angle)(tour->direction * JO_GRID_QUARTER);
    if (tour->turn == JO_GRID_BACK)
    {
        // To the middle of the cell, half a turn, then the same way
        across = JO_CLAMP(along - JO_INT_TO_FIXED(half), 0, length - JO_INT_TO_FIXED(2 * half));
        walker->yaw = (jo_angle)(walker->yaw + 2 * jo_fixed_mult(jo_fixed_div(across, length - JO_INT_TO_FIXED(2 * half)), JO_GRID_QUARTER));
        along = JO_MIN(along, JO_INT_TO_FIXED(half)) - JO_MAX(along - (length - JO_INT_TO_FIXED(half)), 0);
        JO_ZERO(across);
    }
    else if (tour->turn)
    {
        angle = (jo_angle)jo_fixed_mult(jo_fixed_div(tour->place, length), JO_GRID_QUARTER);
        along = jo_sin_angle(angle) * half;
        across = (JO_FIXED_1 - jo_cos_angle(angle)) * half * tour->turn;
        walker->yaw = (jo_angle)(walker->yaw + angle * tour->turn);
    }
    way = __jo_grid_ways[tour->direction];
    side_way = __jo_grid_ways[(tour->direction + 1) & 3];
    walker->x = (JO_INT_TO_FIXED(tour->start_x) + way[0] * along + side_way[0] * across) & mask;
    walker->z = (JO_INT_TO_FIXED(tour->start_z) + way[1] * along + side_way[1] * across) & mask;
}

void                                    jo_grid_move_with_pad(const jo_grid * const grid, jo_grid_walker * const walker)
{
    int                                 ticks;
    int                                 turn;
    int                                 forward;
    int                                 right;

    ticks = jo_core_get_frame_ticks();
    turn = jo_is_pad1_key_pressed(JO_KEY_RIGHT) - jo_is_pad1_key_pressed(JO_KEY_LEFT);
    forward = jo_is_pad1_key_pressed(JO_KEY_UP) - jo_is_pad1_key_pressed(JO_KEY_DOWN);
    right = jo_is_pad1_key_pressed(JO_KEY_R) - jo_is_pad1_key_pressed(JO_KEY_L);
    if (turn || forward || right)
        walker->automatic = false;
    if (jo_is_pad1_key_down(JO_KEY_START))
        walker->automatic = true;
    if (walker->automatic)
    {
        jo_grid_follow_tour(grid, walker, walker->speed * ticks);
        return;
    }
    if (jo_is_pad1_key_pressed(JO_KEY_A))
        forward *= walker->run;
    walker->yaw = (jo_angle)(walker->yaw + turn * walker->turn_speed * ticks);
    jo_grid_move(grid, walker, forward * walker->speed * ticks, right * walker->speed * ticks);
}

jo_fixed                                jo_grid_look(const jo_grid * const grid, const jo_fixed eye_x, const jo_fixed eye_z, const jo_fixed sine, const jo_fixed cosine,
                                                     const int x, const int z, jo_fixed * const right)
{
    jo_fixed                            way_x;
    jo_fixed                            way_z;
    int                                 half;
    int                                 mask;

    mask = JO_INT_TO_FIXED(jo_grid_get_size(grid)) - 1;
    half = (mask + 1) / 2;
    way_x = ((JO_INT_TO_FIXED(x) - eye_x + half) & mask) - half;
    way_z = ((JO_INT_TO_FIXED(z) - eye_z + half) & mask) - half;
    *right = jo_fixed_mult(way_x, cosine) - jo_fixed_mult(way_z, sine);
    return (jo_fixed_mult(way_x, sine) + jo_fixed_mult(way_z, cosine));
}

/*
** END OF FILE
*/
