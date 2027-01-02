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

#ifdef JO_COMPILE_WITH_3D_SUPPORT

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
#include "jo/vdp2_malloc.h"
#include "jo/vdp2.h"
#include "jo/math.h"
#include "jo/list.h"
#include "jo/3d.h"
#include "jo/box_shadow.h"

/** @brief The corners of the footprint, around it */
# define JO_3D_BOX_SHADOW_CORNERS           (4)
/** @brief The 2 quads of the hexagon (they share its points 0 and 3) */
# define JO_3D_BOX_SHADOW_QUADS             (2)
/** @brief The lowest elevation of the sun (a shadow at most 10 times as long as the object is high) */
# define JO_3D_BOX_SHADOW_MIN_ELEVATION     (JO_ANGLE_TURN / 64)

static const unsigned short         __jo_box_shadow_quads[JO_3D_BOX_SHADOW_QUADS][4] = {{0, 1, 2, 3}, {0, 3, 4, 5}};
/** @brief A soft shadow nearer than this to the camera is not drawn (its corners projected on the screen) */
# define JO_3D_BOX_SHADOW_NEAREST           (JO_FIXED_1 * 16)
/** @brief The footprint: the signs of the half width and of the half length of each corner */
static const signed char            __jo_box_shadow_signs[JO_3D_BOX_SHADOW_CORNERS][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};

/** @brief A shadow: its mesh of quads (their points given), flat on the ground, seen from both sides */
static jo_3d_box_shadow             *jo_3d_new_box_shadow(const jo_fixed half_width, const jo_fixed half_length, const jo_fixed height,
                                                          const int points, const int quads, const unsigned short (*indexes)[4],
                                                          const jo_color color)
{
    jo_3d_box_shadow                *shadow;
    jo_3d_polygon_attribute         *a;
    int                             k;
    int                             v;

    shadow = (jo_3d_box_shadow *)jo_malloc(sizeof(*shadow));
    if (shadow == JO_NULL)
        return (JO_NULL);
    shadow->mesh = jo_3d_create_indexed_mesh((unsigned int)points, (unsigned int)quads);
    if (shadow->mesh == JO_NULL)
    {
        jo_free(shadow);
        return (JO_NULL);
    }
    shadow->half_width = half_width;
    shadow->half_length = half_length;
    shadow->height = height;
    shadow->sprite = -1;
    shadow->screen_doors = false;
    for (k = 0; k < quads; ++k)
    {
        for (v = 0; v < 4; ++v)
            shadow->mesh->data.polygons[k].vertices[v] = indexes[k][v];
        shadow->mesh->data.polygons[k].normal.x = JO_FIXED_0;
        shadow->mesh->data.polygons[k].normal.y = -JO_FIXED_1;
        shadow->mesh->data.polygons[k].normal.z = JO_FIXED_0;
        jo_3d_set_mesh_polygon_color(shadow->mesh, color, (unsigned int)k);
        a = &shadow->mesh->data.attributes[k];
        a->plane = JO_3D_DUAL_PLANE;
        a->sort = JO_3D_SORT_CENTER | JO_VDP1_DIRECTION_OPTIONS(JO_VDP1_POLYGON);
        a->draw_mode = JO_VDP1_COLOR_MODE_RGB | JO_VDP1_COLOR_CALC_SHADOW | JO_VDP1_DIRECTION_DRAW_MODE(JO_VDP1_POLYGON);
        a->gouraud_table = JO_VDP1_NO_GOURAUD;
    }
    return (shadow);
}

jo_3d_box_shadow                    *jo_3d_create_box_shadow(const jo_fixed half_width, const jo_fixed half_length, const jo_fixed height)
{
    return (jo_3d_new_box_shadow(half_width, half_length, height, JO_3D_BOX_SHADOW_POINTS, JO_3D_BOX_SHADOW_QUADS,
                                 __jo_box_shadow_quads, JO_COLOR_Black));
}

jo_3d_box_shadow                    *jo_3d_create_soft_box_shadow(const jo_fixed half_width, const jo_fixed half_length, const jo_fixed height,
                                                                  const int sprite_id)
{
    jo_3d_box_shadow                *shadow;

    shadow = jo_3d_create_box_shadow(half_width, half_length, height);
    if (shadow != JO_NULL)
        shadow->sprite = sprite_id;
    return (shadow);
}

void                                jo_3d_box_shadow_set_plain(jo_3d_box_shadow * const shadow, const jo_color color)
{
    unsigned int                    k;

    for (JO_ZERO(k); k < shadow->mesh->data.polygon_count; ++k)
    {
        jo_3d_set_mesh_polygon_color(shadow->mesh, color, k);
        shadow->mesh->data.attributes[k].draw_mode = JO_VDP1_COLOR_MODE_RGB | JO_VDP1_DIRECTION_DRAW_MODE(JO_VDP1_POLYGON);
    }
}

void                                jo_3d_box_shadow_set_on_screens(jo_3d_box_shadow * const shadow)
{
    jo_3d_box_shadow_set_plain(shadow, JO_VDP2_SHADOW_COLOR);
}

void                                jo_3d_free_box_shadow(jo_3d_box_shadow * const shadow)
{
    if (shadow == JO_NULL)
        return;
    jo_3d_free_mesh(shadow->mesh);
    jo_free(shadow);
}

#ifdef JO_PC
static jo_vector_fixed              __jo_box_shadow_way;
static bool                         __jo_box_shadow_way_known = false;

/** @brief The sun of the game, from the way of its shadows */
static void                         jo_3d_box_shadow_give_sun(void)
{
    jo_fixed                        m[4][3];

    if (!__jo_box_shadow_way_known)
        return;
    jo_3d_get_matrix((jo_fixed *)m);
    __jo_pc_sun(-jo_fixed_mult(__jo_box_shadow_way.x, m[0][0]) - m[1][0] - jo_fixed_mult(__jo_box_shadow_way.z, m[2][0]),
                -jo_fixed_mult(__jo_box_shadow_way.x, m[0][1]) - m[1][1] - jo_fixed_mult(__jo_box_shadow_way.z, m[2][1]),
                -jo_fixed_mult(__jo_box_shadow_way.x, m[0][2]) - m[1][2] - jo_fixed_mult(__jo_box_shadow_way.z, m[2][2]));
}
#endif

void                                jo_3d_box_shadow_direction(const jo_angle azimuth, const jo_angle elevation,
                                                               jo_vector_fixed * const direction)
{
    jo_fixed                        s;
    jo_fixed                        c;
    jo_fixed                        se;
    jo_fixed                        ce;

    jo_sincos_angle(azimuth, &s, &c);
    jo_sincos_angle((jo_angle)JO_MAX(elevation, JO_3D_BOX_SHADOW_MIN_ELEVATION), &se, &ce);
    ce = jo_fixed_div(ce, se);
    direction->x = -jo_fixed_mult(s, ce);
    direction->y = JO_FIXED_0;
    direction->z = -jo_fixed_mult(c, ce);
#ifdef JO_PC
    __jo_box_shadow_way = *direction;
    __jo_box_shadow_way_known = true;
#endif
}

/** @brief A soft shadow: the corners of the footprint, each moved along the way of the shadow by its part of the
 *  length of the footprint in that way (the corner behind not moved, the one in front by the whole way): a quad around
 *  the shadow of the box, continuous when the object turns */
static void                         jo_3d_box_shadow_place_soft(jo_3d_box_shadow * const shadow, const jo_pos3D_fixed * const position,
                                                                const jo_fixed * const cx, const jo_fixed * const cz,
                                                                const jo_fixed vx, const jo_fixed vz)
{
    jo_fixed                        along[JO_3D_BOX_SHADOW_CORNERS];
    jo_fixed                        least;
    jo_fixed                        span;
    jo_fixed                        t;
    int                             k;

    least = JO_FIXED_MAX;
    span = JO_FIXED_MIN;
    for (k = 0; k < JO_3D_BOX_SHADOW_CORNERS; ++k)
    {
        along[k] = jo_fixed_mult(cx[k], vx) + jo_fixed_mult(cz[k], vz);
        least = JO_MIN(least, along[k]);
        span = JO_MAX(span, along[k]);
    }
    span -= least;
    for (k = 0; k < JO_3D_BOX_SHADOW_CORNERS; ++k)
    {
        t = span > JO_FIXED_0 ? jo_fixed_div(along[k] - least, span) : JO_FIXED_0;
        shadow->quad[k].x = position->x + cx[k] + jo_fixed_mult(vx, t);
        shadow->quad[k].y = position->y;
        shadow->quad[k].z = position->z + cz[k] + jo_fixed_mult(vz, t);
    }
}

void                                jo_3d_box_shadow_place(jo_3d_box_shadow * const shadow, const jo_pos3D_fixed * const position,
                                                           const jo_angle heading, const jo_vector_fixed * const direction)
{
    jo_pos3D_fixed                  *out;
    jo_fixed                        cx[JO_3D_BOX_SHADOW_CORNERS];
    jo_fixed                        cz[JO_3D_BOX_SHADOW_CORNERS];
    jo_fixed                        side[JO_3D_BOX_SHADOW_CORNERS];
    jo_fixed                        vx;
    jo_fixed                        vz;
    jo_fixed                        s;
    jo_fixed                        c;
    jo_fixed                        lx;
    jo_fixed                        lz;
    bool                            first_swept;
    bool                            inside_first;
    int                             most;
    int                             least;
    int                             inner;
    int                             n;
    int                             k;
    int                             i;

    jo_sincos_angle(heading, &s, &c);
    vx = jo_fixed_mult(direction->x, shadow->height);
    vz = jo_fixed_mult(direction->z, shadow->height);
    JO_ZERO(most);
    JO_ZERO(least);
    for (k = 0; k < JO_3D_BOX_SHADOW_CORNERS; ++k)
    {
        lx = __jo_box_shadow_signs[k][0] * shadow->half_width;
        lz = __jo_box_shadow_signs[k][1] * shadow->half_length;
        cx[k] = jo_fixed_mult(lx, c) + jo_fixed_mult(lz, s);
        cz[k] = jo_fixed_mult(lz, c) - jo_fixed_mult(lx, s);
        side[k] = jo_fixed_mult(vx, cz[k]) - jo_fixed_mult(vz, cx[k]);
        if (side[k] > side[most])
            most = k;
        if (side[k] < side[least])
            least = k;
    }
    if (shadow->sprite >= 0)
    {
        jo_3d_box_shadow_place_soft(shadow, position, cx, cz, vx, vz);
        return;
    }
    if (most == least)
        least = (most + JO_3D_BOX_SHADOW_CORNERS / 2) % JO_3D_BOX_SHADOW_CORNERS;
    // (the corners the most on each side of the way of the shadow split the footprint in 2 chains: the one on the side of
    // the way is swept by it, the other one stays; a corner between the 2 ends tells which chain is which)
    n = (least - most + JO_3D_BOX_SHADOW_CORNERS) % JO_3D_BOX_SHADOW_CORNERS;
    inside_first = n > 1;
    inner = ((inside_first ? most : least) + 1) % JO_3D_BOX_SHADOW_CORNERS;
    lx = cx[least] - cx[most];
    lz = cz[least] - cz[most];
    first_swept = ((jo_fixed_mult(lx, cz[inner] - cz[most]) - jo_fixed_mult(lz, cx[inner] - cx[most]) > 0) ==
                   (jo_fixed_mult(lx, vz) - jo_fixed_mult(lz, vx) > 0)) == inside_first;
    out = shadow->mesh->data.points;
    for (k = 0; k < JO_3D_BOX_SHADOW_POINTS; ++k)
    {
        i = (k <= n ? most + k : least + k - n - 1) % JO_3D_BOX_SHADOW_CORNERS;
        out[k].x = cx[i];
        out[k].y = position->y;
        out[k].z = cz[i];
        if ((k <= n) == first_swept)
        {
            out[k].x += vx;
            out[k].z += vz;
        }
    }
    for (k = 0; k < JO_3D_BOX_SHADOW_POINTS; ++k)
    {
        out[k].x += position->x;
        out[k].z += position->z;
    }
}

/** @brief A vector on the screen: more across than down (its x the larger, the axis the VDP1 steps one pixel at a time) */
static  __jo_force_inline bool      jo_3d_box_shadow_x_major(const jo_pos2D_fixed * const v)
{
    return (JO_ABS(v->x) >= JO_ABS(v->y));
}

/** @brief The soft shadow drawn as a parallelogram the VDP1 draws without any pixel twice (see jo_3d_box_shadow_draw())
 *  @param middle Its middle (pixels)
 *  @param a Half its edge along its lines (pixels)
 *  @param b Half its edge across them (pixels)
 *  @param corners Output: its corners, A to D */
static void                         jo_3d_box_shadow_parallelogram(const jo_pos2D_fixed * const middle, jo_pos2D_fixed a,
                                                                   jo_pos2D_fixed b, jo_pos2D_fixed * const corners)
{
    jo_pos2D_fixed                  sheared;
    jo_fixed                        best;
    jo_fixed                        across;
    jo_fixed                        along;
    jo_fixed                        t;
    int                             sign;

    // (the lines of the VDP1 go from the edge A-D to the edge B-C, a pixel apart along the larger axis of A-D: when a
    // (the lines) and b (A-D) have the same larger axis, the lines are less than a pixel apart across them and they
    // overlap. b sheared along a by the least amount that turns its larger axis: the same area, the same lines)
    if (jo_3d_box_shadow_x_major(&a) == jo_3d_box_shadow_x_major(&b))
    {
        best = JO_FIXED_MAX;
        for (sign = -1; sign <= 1; sign += 2)
        {
            across = jo_3d_box_shadow_x_major(&a) ? a.y - sign * a.x : a.x - sign * a.y;
            along = jo_3d_box_shadow_x_major(&a) ? b.y - sign * b.x : b.x - sign * b.y;
            if (across == JO_FIXED_0)
                continue;
            t = jo_fixed_div(along, across);
            if (JO_ABS(t) < JO_ABS(best))
                best = t;
        }
        if (best != JO_FIXED_MAX)
        {
            sheared.x = b.x - jo_fixed_mult(best, a.x);
            sheared.y = b.y - jo_fixed_mult(best, a.y);
            b = sheared;
        }
    }
    a.x = jo_int2fixed(jo_fixed2int(a.x + JO_FIXED_1_DIV_2));
    a.y = jo_int2fixed(jo_fixed2int(a.y + JO_FIXED_1_DIV_2));
    b.x = jo_int2fixed(jo_fixed2int(b.x + JO_FIXED_1_DIV_2));
    b.y = jo_int2fixed(jo_fixed2int(b.y + JO_FIXED_1_DIV_2));
    // (rounded to whole pixels at 45 degrees: one pixel more across)
    if (jo_3d_box_shadow_x_major(&a) == jo_3d_box_shadow_x_major(&b))
    {
        if (jo_3d_box_shadow_x_major(&a))
            b.y += b.y >= JO_FIXED_0 ? JO_FIXED_1 : -JO_FIXED_1;
        else
            b.x += b.x >= JO_FIXED_0 ? JO_FIXED_1 : -JO_FIXED_1;
    }
    corners[0].x = middle->x - a.x - b.x;
    corners[0].y = middle->y - a.y - b.y;
    corners[1].x = middle->x + a.x - b.x;
    corners[1].y = middle->y + a.y - b.y;
    corners[2].x = middle->x + a.x + b.x;
    corners[2].y = middle->y + a.y + b.y;
    corners[3].x = middle->x - a.x + b.x;
    corners[3].y = middle->y - a.y + b.y;
}

void                                jo_3d_box_shadow_draw(const jo_3d_box_shadow * const shadow)
{
    jo_pos3D_fixed                  view;
    jo_pos2D_fixed                  screen[JO_3D_BOX_SHADOW_CORNERS];
    jo_pos2D_fixed                  middle;
    jo_pos2D_fixed                  half_ac;
    jo_pos2D_fixed                  half_bd;
    jo_pos2D_fixed                  edge[2];
    jo_fixed                        depth;
    jo_fixed                        k;
    int                             i;

#ifdef JO_PC
    jo_3d_box_shadow_give_sun();
#endif
    if (shadow->sprite < 0)
    {
        jo_3d_mesh_draw(shadow->mesh);
        return;
    }
    JO_ZERO(depth);
    middle.x = JO_FIXED_0;
    middle.y = JO_FIXED_0;
    for (i = 0; i < JO_3D_BOX_SHADOW_CORNERS; ++i)
    {
        jo_3d_transform_point(&shadow->quad[i], &view);
        if (view.z < JO_3D_BOX_SHADOW_NEAREST)
            return;
        k = jo_fixed_div(jo_3d_get_projection_distance(), view.z);
        screen[i].x = jo_fixed_mult(view.x, k);
        screen[i].y = jo_fixed_mult(view.y, k);
        middle.x += screen[i].x >> 2;
        middle.y += screen[i].y >> 2;
        depth += view.z >> 2;
    }
    // (half transparent, a pixel drawn twice is darkened twice: one quad (2 polygons draw their shared edge twice: a
    // line), a parallelogram on the screen (the middle and the half diagonals of the projected quad: its opposite edges
    // as long, the lines of the VDP1 never pile up at one end), not sheared along its lines (see
    // jo_3d_box_shadow_parallelogram()). The texture the same when turned or flipped: any corner can be A)
    middle.x = jo_int2fixed(jo_fixed2int(middle.x + JO_FIXED_1_DIV_2));
    middle.y = jo_int2fixed(jo_fixed2int(middle.y + JO_FIXED_1_DIV_2));
    half_ac.x = (screen[2].x - screen[0].x) >> 1;
    half_ac.y = (screen[2].y - screen[0].y) >> 1;
    half_bd.x = (screen[3].x - screen[1].x) >> 1;
    half_bd.y = (screen[3].y - screen[1].y) >> 1;
    edge[0].x = (half_ac.x - half_bd.x) >> 1;
    edge[0].y = (half_ac.y - half_bd.y) >> 1;
    edge[1].x = (half_ac.x + half_bd.x) >> 1;
    edge[1].y = (half_ac.y + half_bd.y) >> 1;
    i = JO_MAX(JO_ABS(edge[0].x), JO_ABS(edge[0].y)) >= JO_MAX(JO_ABS(edge[1].x), JO_ABS(edge[1].y)) ? 0 : 1;
    jo_3d_box_shadow_parallelogram(&middle, edge[i], edge[1 - i], screen);
    if (shadow->screen_doors)
    {
        jo_sprite_enable_screen_doors_filter();
        jo_sprite_draw_4p_fixed(shadow->sprite, screen, depth, true);
        jo_sprite_disable_screen_doors_filter();
        return;
    }
    jo_sprite_enable_half_transparency();
    jo_sprite_draw_4p_fixed(shadow->sprite, screen, depth, true);
    jo_sprite_disable_half_transparency();
}

#endif /* JO_COMPILE_WITH_3D_SUPPORT */

/*
** END OF FILE
*/
