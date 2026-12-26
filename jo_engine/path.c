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
/** @file path.c
 *  @author Johannes Fetz
 *
 *  @brief Ways through a level (see jo/path.h)
 */

#include <stdbool.h>
#include "jo/conf.h"
#include "jo/types.h"
#include "jo/sega_saturn.h"
#include "jo/smpc.h"
#include "jo/core.h"
#include "jo/tools.h"
#include "jo/malloc.h"
#include "jo/colors.h"
#include "jo/vdp1_command_pipeline.h"
#include "jo/sprites.h"
#include "jo/fs.h"
#include "jo/math.h"
#include "jo/list.h"
#include "jo/image.h"
#include "jo/3d.h"
#include "jo/level.h"
#include "jo/cell.h"
#include "jo/path.h"
#include "internal/vdp1_command_pipeline.h"

/** @brief No way between 2 points (a wall) */
#define JO_PATH_NONE                        (0xFFFF)
/** @brief A point not reached */
#define JO_PATH_FAR                         (0x7FFFFFFF)
/** @brief The rays from the position to go to are computed again when it moved farther than this (world units) */
#define JO_PATH_END_MOVED                   (8)
/** @brief A part of the period of a follower depends on its position: the followers alerted together don't compute their
 *  ways in the same frame (milliseconds, a mask) */
#define JO_PATH_PERIOD_SPREAD               (127)

static jo_pos3D_fixed                       __jo_path_points[JO_PATH_MAX_POINTS];   // On the floor
static jo_pos3D_fixed                       __jo_path_rays[JO_PATH_MAX_POINTS];     // At the height of the rays
static short                                __jo_path_cells[JO_PATH_MAX_POINTS];    // The room of each point, -1: none
static unsigned short                       *__jo_path_lengths = JO_NULL;           // count x count, JO_PATH_NONE: a wall
static int                                  __jo_path_count = 0;
static bool                                 __jo_path_pairs;
static jo_fixed                             __jo_path_height;
static int                                  __jo_path_step;
static jo_line_clear_function               __jo_path_is_clear = JO_NULL;
/** @brief The lengths to the points seen from the position to go to (-1: not seen), kept for the next calls: the position,
 *  the VBLANK when they were computed */
static jo_pos3D_fixed                       __jo_path_end;
static unsigned int                         __jo_path_end_vblank;
static bool                                 __jo_path_end_valid = false;
static int                                  __jo_path_end_lengths[JO_PATH_MAX_POINTS];
/** @brief The ways computed by jo_path_follow() in a frame (see JO_PATH_BUDGET) */
static unsigned int                         __jo_path_budget_frame;
static int                                  __jo_path_budget_used = 0;

static  __jo_force_inline int               jo_path_length(const jo_fixed ax, const jo_fixed az, const jo_fixed bx, const jo_fixed bz)
{
    return (jo_distance_2d_approx(JO_ABS(jo_fixed2int(ax - bx)), JO_ABS(jo_fixed2int(az - bz))));
}

static int                                  jo_path_cell_of(const jo_pos3D_fixed * const floor)
{
#if defined(JO_COMPILE_WITH_FS_SUPPORT) && defined(JO_COMPILE_WITH_3D_SUPPORT)
    return (jo_cells_count() > 0 ? jo_cells_find(floor->x, floor->y, floor->z, __jo_path_step) : -1);
#else
    JO_UNUSED_ARG(floor);
    return (-1);
#endif
}

void                                        jo_path_free(void)
{
    if (__jo_path_lengths != JO_NULL)
        jo_free(__jo_path_lengths);
    __jo_path_lengths = JO_NULL;
    __jo_path_count = 0;
    __jo_path_is_clear = JO_NULL;
    __jo_path_end_valid = false;
}

bool                                        jo_path_build(const jo_pos3D_fixed * const points, const int count, const bool pairs,
                                                          const int height, const int step, const jo_line_clear_function is_clear)
{
    int                                     i;
    int                                     j;
    unsigned short                          length;

    jo_path_free();
    if (count < 0 || count > JO_PATH_MAX_POINTS || (pairs && (count & 1) != 0) || is_clear == JO_NULL)
        return (false);
    if (count > 0 &&
        (__jo_path_lengths = (unsigned short *)jo_malloc((unsigned int)(count * count) * sizeof(unsigned short))) == JO_NULL)
        return (false);
    __jo_path_count = count;
    __jo_path_pairs = pairs;
    __jo_path_height = jo_int2fixed(height);
    __jo_path_step = step;
    __jo_path_is_clear = is_clear;
    for (i = 0; i < count; ++i)
    {
        __jo_path_points[i] = points[i];
        __jo_path_rays[i] = points[i];
        __jo_path_rays[i].y -= __jo_path_height;
        __jo_path_cells[i] = (short)jo_path_cell_of(&points[i]);
    }
    for (i = 0; i < count; ++i)
    {
        __jo_path_lengths[i * count + i] = 0;
        for (j = i + 1; j < count; ++j)
        {
            // (the 2 sides of a doorway: through it)
            if ((pairs && j == i + 1 && (i & 1) == 0) || is_clear(&__jo_path_rays[i], &__jo_path_rays[j]))
                length = (unsigned short)JO_MIN(jo_path_length(points[i].x, points[i].z, points[j].x, points[j].z), JO_PATH_NONE - 1);
            else
                length = JO_PATH_NONE;
            __jo_path_lengths[i * count + j] = length;
            __jo_path_lengths[j * count + i] = length;
        }
    }
    return (true);
}

int                                         jo_path_count(void)
{
    return (__jo_path_count);
}

const jo_pos3D_fixed                        *jo_path_get_point(const int index)
{
    return (&__jo_path_points[index]);
}

/** @brief The most points kept to test their rays */
#define JO_PATH_MOST_RAYS                   JO_MAX(JO_PATH_ROOM_RAYS, JO_PATH_FALLBACK_RAYS)

/** @brief The nearest points of a position, the nearest first (the same length: the first one added first) */
typedef struct
{
    int                                     count;
    int                                     points[JO_PATH_MOST_RAYS];
    int                                     lengths[JO_PATH_MOST_RAYS];
}                                           jo_path_nearest;

static void                                 jo_path_add_nearest(jo_path_nearest * const nearest, const int most, const int point, const int length)
{
    int                                     j;

    if (nearest->count < most)
        j = nearest->count++;
    else if (length >= nearest->lengths[most - 1])
        return;
    else
        j = most - 1;
    for (; j > 0 && nearest->lengths[j - 1] > length; --j)
    {
        nearest->points[j] = nearest->points[j - 1];
        nearest->lengths[j] = nearest->lengths[j - 1];
    }
    nearest->points[j] = point;
    nearest->lengths[j] = length;
}

/** @brief The lengths to the points seen from a position (-1: not seen)
 *  @remarks The rays only toward the nearest points of its room (the other side of its doorways too: the walls hide the
 *  others, a point of another room is reached through the doorways of this one). A room has points but none is seen (a
 *  piece of furniture between): the nearest one, the furniture is gone around on the way. No room with points: the
 *  nearest points, a few of them
 */
static void                                 jo_path_seen(const jo_pos3D_fixed * const floor, const jo_pos3D_fixed * const ray,
                                                         int lengths[JO_PATH_MAX_POINTS])
{
    jo_path_nearest                         nearest;
    int                                     cell;
    bool                                    seen;
    int                                     i;

    cell = jo_path_cell_of(floor);
    nearest.count = 0;
    for (i = 0; i < __jo_path_count; ++i)
    {
        lengths[i] = -1;
        if (cell >= 0 && (__jo_path_cells[i] == cell || (__jo_path_pairs && __jo_path_cells[i ^ 1] == cell)))
            jo_path_add_nearest(&nearest, JO_PATH_ROOM_RAYS, i, jo_path_length(floor->x, floor->z, __jo_path_points[i].x, __jo_path_points[i].z));
    }
    if (nearest.count > 0)
    {
        seen = false;
        for (i = 0; i < nearest.count; ++i)
            if (__jo_path_is_clear(ray, &__jo_path_rays[nearest.points[i]]))
            {
                lengths[nearest.points[i]] = nearest.lengths[i];
                seen = true;
            }
        if (!seen)
            lengths[nearest.points[0]] = nearest.lengths[0];
        return;
    }
    for (i = 0; i < __jo_path_count; ++i)
        jo_path_add_nearest(&nearest, JO_PATH_FALLBACK_RAYS, i, jo_path_length(floor->x, floor->z, __jo_path_points[i].x, __jo_path_points[i].z));
    for (i = 0; i < nearest.count; ++i)
        if (__jo_path_is_clear(ray, &__jo_path_rays[nearest.points[i]]))
        {
            lengths[nearest.points[i]] = nearest.lengths[i];
            return;
        }
}

bool                                        jo_path_next_point(const jo_pos3D_fixed * const from, const jo_pos3D_fixed * const to,
                                                               jo_pos3D_fixed * const next)
{
    jo_pos3D_fixed                          a;
    jo_pos3D_fixed                          b;
    int                                     from_start[JO_PATH_MAX_POINTS];
    int                                     best[JO_PATH_MAX_POINTS];
    int                                     first[JO_PATH_MAX_POINTS];
    int                                     way[3];
    bool                                    done[JO_PATH_MAX_POINTS];
    const unsigned short                    *lengths;
    bool                                    start;
    bool                                    end;
    int                                     total;
    int                                     n;
    int                                     i;
    int                                     j;
    int                                     k;

    *next = *to;
    if (__jo_path_is_clear == JO_NULL)
        return (false);
    a = *from;
    a.y -= __jo_path_height;
    b = *to;
    b.y -= __jo_path_height;
    if (__jo_path_is_clear(&a, &b))
        return (true);
    if (__jo_path_count == 0)
        return (false);
    jo_path_seen(from, &a, from_start);
    if (!__jo_path_end_valid ||
        jo_core_get_vblank_count() - __jo_path_end_vblank >= (unsigned int)(JO_PATH_PERIOD * jo_core_get_refresh_rate() / 1000) ||
        jo_path_length(b.x, b.z, __jo_path_end.x, __jo_path_end.z) >= JO_PATH_END_MOVED || b.y != __jo_path_end.y)
    {
        jo_path_seen(to, &b, __jo_path_end_lengths);
        __jo_path_end = b;
        __jo_path_end_vblank = jo_core_get_vblank_count();
        __jo_path_end_valid = true;
    }
    start = end = false;
    for (i = 0; i < __jo_path_count; ++i)
    {
        best[i] = JO_PATH_FAR;
        if (from_start[i] >= 0)
        {
            best[i] = from_start[i];
            start = true;
        }
        if (__jo_path_end_lengths[i] >= 0)
            end = true;
        first[i] = -1;
        done[i] = false;
    }
    // (no way out of a side: nothing to look for)
    if (!start || !end)
        return (false);
    // Dijkstra from the start (the points seen from it first: the first point of their way)
    total = JO_PATH_FAR;
    for (;;)
    {
        k = -1;
        for (i = 0; i < __jo_path_count; ++i)
            if (!done[i] && best[i] != JO_PATH_FAR && (k < 0 || best[i] < best[k]))
                k = i;
        // (the points left are farther than a whole way. The same length: another way as short can still be found, the first point of the list is kept)
        if (k < 0 || best[k] > total)
            break;
        if (__jo_path_end_lengths[k] >= 0 && best[k] + __jo_path_end_lengths[k] < total)
            total = best[k] + __jo_path_end_lengths[k];
        done[k] = true;
        lengths = __jo_path_lengths + k * __jo_path_count;
        for (j = 0; j < __jo_path_count; ++j)
            if (!done[j] && lengths[j] != JO_PATH_NONE && best[k] + lengths[j] < best[j])
            {
                best[j] = best[k] + lengths[j];
                first[j] = k;
            }
    }
    total = JO_PATH_FAR;
    k = -1;
    for (i = 0; i < __jo_path_count; ++i)
        if (__jo_path_end_lengths[i] >= 0 && best[i] != JO_PATH_FAR && best[i] + __jo_path_end_lengths[i] < total)
        {
            total = best[i] + __jo_path_end_lengths[i];
            k = i;
        }
    if (k < 0)
        return (false);
    // The points of the way, from its last one back (first[]: the point before each one, -1: seen from the start). Its 3 first ones are kept
    way[0] = way[1] = way[2] = -1;
    for (n = 0; k >= 0 && n < JO_PATH_MAX_POINTS; k = first[k], ++n)
    {
        way[2] = way[1];
        way[1] = way[0];
        way[0] = k;
    }
    // (the first one not reached yet)
    n = from_start[way[0]] < JO_PATH_REACHED ? 1 : 0;
    // The next point; the one after it instead when it is seen (one ray): the shortest way doesn't go back through the
    // side of a doorway already passed
    k = way[n];
    if (way[n + 1] >= 0 && __jo_path_is_clear(&a, &__jo_path_rays[way[n + 1]]))
        k = way[n + 1];
    if (k >= 0)
        *next = __jo_path_points[k];
    return (true);
}

bool                                        jo_path_follow(jo_path_follower * const follower, const jo_pos3D_fixed * const from,
                                                           const jo_pos3D_fixed * const to, const int elapsed, jo_fixed * const x,
                                                           jo_fixed * const z)
{
    jo_pos3D_fixed                          next;
    bool                                    found;

    follower->timer -= elapsed;
    if (__jo_vdp1_frame_tag() != __jo_path_budget_frame)
    {
        __jo_path_budget_frame = __jo_vdp1_frame_tag();
        __jo_path_budget_used = 0;
    }
    // The same way: the time is not over, to didn't move and the next point is not reached; or the ways of this frame are
    // computed: the next point of the last way one more frame
    if ((follower->timer > 0 && jo_path_length(to->x, to->z, follower->target_x, follower->target_z) < JO_PATH_TARGET_MOVED &&
         jo_path_length(from->x, from->z, follower->x, follower->z) >= JO_PATH_REACHED) ||
        (__jo_path_budget_used >= JO_PATH_BUDGET && follower->valid &&
         jo_path_length(from->x, from->z, follower->x, follower->z) >= JO_PATH_REACHED))
    {
        *x = follower->x;
        *z = follower->z;
        return (true);
    }
    // (no way yet and the ways of this frame computed: toward to itself for one frame)
    if (__jo_path_budget_used >= JO_PATH_BUDGET)
    {
        *x = to->x;
        *z = to->z;
        return (true);
    }
    ++__jo_path_budget_used;
    follower->timer = JO_PATH_PERIOD - ((int)(from->x >> 16) & JO_PATH_PERIOD_SPREAD);
    follower->target_x = to->x;
    follower->target_z = to->z;
    found = jo_path_next_point(from, to, &next);
    *x = next.x;
    *z = next.z;
    follower->x = next.x;
    follower->z = next.z;
    follower->valid = true;
    return (found);
}

void                                jo_rail_init(jo_rail * const rail, const jo_rail_frame * const frames, const int count,
                                                 const jo_fixed step)
{
    rail->frames = frames;
    rail->count = count;
    rail->step = step;
    rail->length = step * count;
}

jo_fixed                            jo_rail_wrap(const jo_rail * const rail, jo_fixed s)
{
    while (s >= rail->length)
        s -= rail->length;
    while (s < 0)
        s += rail->length;
    return (s);
}

int                                 jo_rail_sample(const jo_rail * const rail, const jo_fixed s)
{
    const int                       sample = jo_fixed2int(jo_fixed_div(jo_rail_wrap(rail, s), rail->step));

    return (JO_MIN(sample, rail->count - 1));
}

void                                jo_rail_frame_at(const jo_rail * const rail, const jo_fixed s, jo_rail_frame * const out)
{
    const jo_rail_frame             *a;
    const jo_rail_frame             *b;
    jo_fixed                        t;
    int                             i;

    t = jo_fixed_div(jo_rail_wrap(rail, s), rail->step);
    i = JO_MIN(jo_fixed2int(t), rail->count - 1);
    a = &rail->frames[i];
    b = &rail->frames[i + 1 >= rail->count ? 0 : i + 1];
    t &= JO_FIXED_1 - 1;
    jo_vector_fixed_lerp((const jo_vector_fixed *)&a->pos, (const jo_vector_fixed *)&b->pos, t, (jo_vector_fixed *)&out->pos);
    jo_vector_fixed_lerp(&a->fwd, &b->fwd, t, &out->fwd);
    jo_vector_fixed_lerp(&a->right, &b->right, t, &out->right);
    jo_vector_fixed_lerp(&a->up, &b->up, t, &out->up);
}

void                                jo_rail_point(const jo_rail_frame * const frame, const jo_fixed across, const jo_fixed over,
                                                  jo_pos3D_fixed * const out)
{
    out->x = frame->pos.x + jo_fixed_mult(frame->right.x, across) + jo_fixed_mult(frame->up.x, over);
    out->y = frame->pos.y + jo_fixed_mult(frame->right.y, across) + jo_fixed_mult(frame->up.y, over);
    out->z = frame->pos.z + jo_fixed_mult(frame->right.z, across) + jo_fixed_mult(frame->up.z, over);
}

jo_fixed                            jo_rail_turn(const jo_rail * const rail, const int sample, const jo_vector_fixed * const axis)
{
    const jo_rail_frame             *next;

    next = &rail->frames[sample + 1 >= rail->count ? 0 : sample + 1];
    return (jo_fixed_div(jo_vector_fixed_dot(&next->fwd, axis), rail->step));
}

/*
** END OF FILE
*/
