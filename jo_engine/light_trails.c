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
/** @file light_trails.c
 *  @author Johannes Fetz
 *
 *  @brief Light trails: a soft ribbon left behind a moving light (see jo/light_trails.h)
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
#include "jo/math.h"
#include "jo/list.h"
#include "jo/3d.h"
#include "jo/light_trails.h"

/** @brief Vertices across a ribbon: its 2 edges and its center line, + the 2 edges of its core */
# define JO_3D_TRAIL_ROWS                   (3)
# define JO_3D_TRAIL_CORE_ROWS              (5)
/** @brief Gouraud: a component of a table is added to the color of the polygon, this value adds nothing */
# define JO_3D_TRAIL_GOURAUD_NEUTRAL        (16)
# define JO_3D_TRAIL_COMPONENTS             (3)
/** @brief Steps of the fading toward the tail (Q8) */
# define JO_3D_TRAIL_FADE_ONE               (256)
# define JO_3D_TRAIL_FADE_BITS              (8)
/** @brief Default half width at the head (world units) */
# define JO_3D_TRAIL_DEFAULT_HALF_WIDTH     (JO_FIXED_1)
/** @brief Bits dropped from the cross product (32.32 on 64 bits) before it is normalized: a way of 100 units per frame
 *  seen 3000 units away still fits in a jo_fixed, a slow light seen near keeps a direction */
# define JO_3D_TRAIL_CROSS_SHIFT            (24)
/** @brief The segments of a thin trail drawn one by one at most (see jo_3d_trail_ranges()) */
# define JO_3D_TRAIL_MAX_SEGMENTS           (32)
/** @brief A point of the center line nearer than this to the last one kept on the screen (pixels) is skipped: the segments
 *  of a trail seen from behind its car, or far away, piled up on the same pixels (a command each) */
# define JO_3D_TRAIL_MIN_STEP_PIXELS        (JO_FIXED_1 * 2)
/** @brief A trail smaller than this on the screen (pixels, its length and its width) is not drawn: a dot under the lamp */
# define JO_3D_TRAIL_MIN_PIXELS             (JO_FIXED_1 * 3)
/** @brief A ribbon thinner than this on the screen (pixels) draws one quad across per segment: its quads across were all
 *  drawn on the same line of 1 or 2 pixels (a command each) */
# define JO_3D_TRAIL_THIN_PIXELS            (JO_FIXED_1 * 3)
/** @brief The size of a trail on the screen, from jo_3d_trail_build() */
typedef struct
{
    jo_fixed                                along;              // Pixels from its head to its tail
    jo_fixed                                across;             // Pixels across its head
}                                           jo_3d_trail_extent;

/** @brief Color of a vertex of a ribbon (5 bits per component) */
typedef struct
{
    unsigned char                           c[JO_3D_TRAIL_COMPONENTS];
}                                           jo_3d_trail_color;

/** @brief Transform of a point to the view (the master CPU or the slave CPU) */
typedef void                                (*jo_3d_trail_transform)(const jo_pos3D_fixed * const in, jo_pos3D_fixed *out);

static  __jo_force_inline int               jo_3d_trail_length(const jo_3d_trail * const trail)
{
    return ((trail->capacity - 1) * trail->steps);
}

static  __jo_force_inline void              jo_3d_trail_unpack(const jo_color color, jo_3d_trail_color * const out)
{
    out->c[0] = (unsigned char)JO_COLOR_SATURN_GET_R(color);
    out->c[1] = (unsigned char)JO_COLOR_SATURN_GET_G(color);
    out->c[2] = (unsigned char)JO_COLOR_SATURN_GET_B(color);
}

/** @brief Color of a vertex: the color of its row at the head mixed toward the background along the ribbon
 *  @param along Vertex along the ribbon (0: the head, jo_3d_trail_length(): the tail)
 */
static void                                 jo_3d_trail_vertex_color(const jo_3d_trail * const trail, const int along,
                                                                     const int row, const jo_3d_trail_color * const profile,
                                                                     const jo_3d_trail_color * const background,
                                                                     jo_3d_trail_color * const out)
{
    int                                     fade;
    int                                     k;
    int                                     from;

    fade = (along * JO_3D_TRAIL_FADE_ONE) / jo_3d_trail_length(trail);
    for (JO_ZERO(k); k < JO_3D_TRAIL_COMPONENTS; ++k)
    {
        from = profile[row].c[k];
        out->c[k] = (unsigned char)(from + ((background->c[k] - from) * fade + JO_3D_TRAIL_FADE_ONE / 2) / JO_3D_TRAIL_FADE_ONE);
    }
}

void                                        jo_3d_trail_set_colors(jo_3d_trail * const trail, const jo_color center,
                                                                   const jo_color glow, const jo_color background)
{
    jo_3d_trail_color                       profile[JO_3D_TRAIL_CORE_ROWS];
    jo_3d_trail_color                       back;
    jo_3d_trail_color                       v[JO_3D_QUAD_VERTEX_COUNT];
    volatile unsigned short                 *table;
    unsigned char                           base[JO_3D_TRAIL_COMPONENTS];
    int                                     lo;
    int                                     hi;
    int                                     polygon;
    int                                     along;
    int                                     row;
    int                                     k;
    int                                     j;

#ifdef JO_DEBUG
    if (trail == JO_NULL)
    {
        jo_core_error("trail is null");
        return;
    }
#endif
    jo_3d_trail_unpack(background, &back);
    profile[0] = back;
    profile[trail->rows - 1] = back;
    jo_3d_trail_unpack(center, &profile[trail->rows / 2]);
    if (trail->rows == JO_3D_TRAIL_CORE_ROWS)
    {
        jo_3d_trail_unpack(glow, &profile[1]);
        profile[3] = profile[1];
    }
    table = (volatile unsigned short *)(JO_VDP1_VRAM + JO_MULT_BY_8(trail->gouraud));
    JO_ZERO(polygon);
    for (JO_ZERO(along); along < jo_3d_trail_length(trail); ++along)
    {
        for (JO_ZERO(row); row < trail->rows - 1; ++row)
        {
            jo_3d_trail_vertex_color(trail, along, row, profile, &back, &v[0]);
            jo_3d_trail_vertex_color(trail, along + 1, row, profile, &back, &v[1]);
            jo_3d_trail_vertex_color(trail, along + 1, row + 1, profile, &back, &v[2]);
            jo_3d_trail_vertex_color(trail, along, row + 1, profile, &back, &v[3]);
            // The color of the polygon: the middle of its vertices (each one within -16 / +15 of it)
            for (JO_ZERO(k); k < JO_3D_TRAIL_COMPONENTS; ++k)
            {
                lo = v[0].c[k];
                hi = v[0].c[k];
                for (j = 1; j < JO_3D_QUAD_VERTEX_COUNT; ++j)
                {
                    lo = JO_MIN(lo, v[j].c[k]);
                    hi = JO_MAX(hi, v[j].c[k]);
                }
                base[k] = (unsigned char)((lo + hi + 1) >> 1);
            }
            trail->colors[polygon] = JO_COLOR_SATURN_RGB(base[0], base[1], base[2]);
            trail->mesh->data.attributes[polygon].color = trail->colors[polygon];
            for (JO_ZERO(j); j < JO_3D_QUAD_VERTEX_COUNT; ++j)
                *table++ = JO_COLOR_SATURN_RGB(JO_3D_TRAIL_GOURAUD_NEUTRAL + v[j].c[0] - base[0],
                                               JO_3D_TRAIL_GOURAUD_NEUTRAL + v[j].c[1] - base[1],
                                               JO_3D_TRAIL_GOURAUD_NEUTRAL + v[j].c[2] - base[2]);
            ++polygon;
        }
    }
}

void                                        jo_3d_free_trail(jo_3d_trail * const trail)
{
    if (trail == JO_NULL)
        return;
    if (trail->gouraud != 0)
        jo_3d_free_gouraud_tables(trail->gouraud, trail->mesh->data.polygon_count);
    if (trail->mesh != JO_NULL)
        jo_3d_free_mesh(trail->mesh);
    if (trail->weights != JO_NULL)
        jo_free(trail->weights);
    if (trail->kept != JO_NULL)
        jo_free(trail->kept);
    if (trail->colors != JO_NULL)
        jo_free(trail->colors);
    if (trail->history != JO_NULL)
        jo_free(trail->history);
    if (trail->world != JO_NULL)
        jo_free(trail->world);
    jo_free(trail);
}

/** @brief The weights of the 4 positions around each step of a part of the curve (Catmull-Rom: through the 2 positions
 *  in the middle, its direction there given by their neighbors) */
static void                                 jo_3d_trail_set_weights(jo_3d_trail * const trail)
{
    jo_fixed                                t;
    jo_fixed                                t2;
    jo_fixed                                t3;
    int                                     j;

    for (JO_ZERO(j); j < trail->steps; ++j)
    {
        t = jo_fixed_div(jo_int2fixed(j), jo_int2fixed(trail->steps));
        t2 = jo_fixed_mult(t, t);
        t3 = jo_fixed_mult(t2, t);
        trail->weights[j][0] = JO_DIV_BY_2(-t3 + 2 * t2 - t);
        trail->weights[j][1] = JO_DIV_BY_2(3 * t3 - 5 * t2 + 2 * JO_FIXED_1);
        trail->weights[j][2] = JO_DIV_BY_2(-3 * t3 + 4 * t2 + t);
        trail->weights[j][3] = JO_DIV_BY_2(t3 - t2);
    }
}

jo_3d_trail                                 *jo_3d_create_trail(const unsigned int point_count, const unsigned int steps,
                                                                const jo_fixed core)
{
    jo_3d_trail                             *trail;
    jo_3d_polygon                           *p;
    unsigned int                            polygons;
    unsigned int                            along;
    unsigned int                            length;
    unsigned int                            row;
    unsigned int                            i;
    unsigned int                            rows;

    if (point_count < JO_3D_TRAIL_MIN_POINTS || steps < 1 || steps > JO_3D_TRAIL_MAX_STEPS ||
        (trail = (jo_3d_trail *)jo_malloc(sizeof(*trail))) == JO_NULL)
        return (JO_NULL);
    jo_memset(trail, 0, sizeof(*trail));
    rows = core > JO_FIXED_0 ? JO_3D_TRAIL_CORE_ROWS : JO_3D_TRAIL_ROWS;
    length = (point_count - 1) * steps;
    polygons = (rows - 1) * length;
    trail->capacity = (unsigned short)point_count;
    trail->steps = (unsigned short)steps;
    trail->rows = (unsigned short)rows;
    trail->core = core;
    trail->head_half_width = JO_3D_TRAIL_DEFAULT_HALF_WIDTH;
    trail->tail_half_width = JO_FIXED_0;
    if ((trail->history = (jo_pos3D_fixed *)jo_malloc(point_count * sizeof(*trail->history))) == JO_NULL ||
        (trail->world = (jo_pos3D_fixed *)jo_malloc(point_count * sizeof(*trail->world))) == JO_NULL ||
        (trail->weights = (jo_fixed (*)[JO_3D_TRAIL_CURVE_POINTS])jo_malloc(steps * sizeof(*trail->weights))) == JO_NULL ||
        (trail->kept = (unsigned short *)jo_malloc((length + 1) * sizeof(*trail->kept))) == JO_NULL ||
        (trail->colors = (jo_color *)jo_malloc(polygons * sizeof(*trail->colors))) == JO_NULL ||
        (trail->mesh = jo_3d_create_indexed_mesh((length + 1) * rows, polygons)) == JO_NULL ||
        (trail->gouraud = jo_3d_add_gouraud_tables(JO_NULL, polygons)) == 0)
    {
        jo_3d_free_trail(trail);
        return (JO_NULL);
    }
    jo_3d_trail_set_weights(trail);
    JO_ZERO(i);
    for (JO_ZERO(along); along < length; ++along)
    {
        for (JO_ZERO(row); row < rows - 1; ++row)
        {
            p = &trail->mesh->data.polygons[i];
            p->vertices[0] = (unsigned short)(along * rows + row);
            p->vertices[1] = (unsigned short)((along + 1) * rows + row);
            p->vertices[2] = (unsigned short)((along + 1) * rows + row + 1);
            p->vertices[3] = (unsigned short)(along * rows + row + 1);
            jo_3d_set_mesh_polygon_color(trail->mesh, JO_COLOR_White, i);
            trail->mesh->data.attributes[i].plane = JO_3D_DUAL_PLANE;
            jo_3d_set_attribute_sort(&trail->mesh->data.attributes[i], JO_3D_SORT_MIN);
            jo_3d_set_mesh_polygon_transparency(trail->mesh, true, i);
            jo_3d_set_mesh_polygon_gouraud(trail->mesh, (unsigned short)(trail->gouraud + i), i);
            ++i;
        }
    }
    jo_3d_trail_set_colors(trail, JO_COLOR_White, JO_COLOR_White, JO_COLOR_Black);
    return (trail);
}

/** @brief The view of the camera: the axes of the world in the view (the columns of the matrix) and its origin */
static void                                 jo_3d_trail_view(const jo_3d_trail_transform transform,
                                                             jo_pos3D_fixed columns[JO_3D_TRAIL_COMPONENTS],
                                                             jo_pos3D_fixed * const origin)
{
    static const jo_pos3D_fixed             axes[JO_3D_TRAIL_COMPONENTS] =
    {
        {JO_FIXED_1, JO_FIXED_0, JO_FIXED_0}, {JO_FIXED_0, JO_FIXED_1, JO_FIXED_0}, {JO_FIXED_0, JO_FIXED_0, JO_FIXED_1}
    };
    static const jo_pos3D_fixed             zero = {JO_FIXED_0, JO_FIXED_0, JO_FIXED_0};
    int                                     k;

    transform(&zero, origin);
    for (JO_ZERO(k); k < JO_3D_TRAIL_COMPONENTS; ++k)
    {
        transform(&axes[k], &columns[k]);
        columns[k].x -= origin->x;
        columns[k].y -= origin->y;
        columns[k].z -= origin->z;
    }
}

void                                        jo_3d_trail_add_point(jo_3d_trail * const trail, const jo_pos3D_fixed * const position)
{
#ifdef JO_DEBUG
    if (trail == JO_NULL)
    {
        jo_core_error("trail is null");
        return;
    }
#endif
    trail->newest = (unsigned short)(trail->newest + 1 < trail->capacity ? trail->newest + 1 : 0);
    if (trail->seen)
        jo_3d_transform_point(position, &trail->history[trail->newest]);
    else
        trail->history[trail->newest] = *position;
    if (trail->count < trail->capacity)
        ++trail->count;
}

void                                        jo_3d_trail_move(jo_3d_trail * const trail, const jo_pos3D_fixed * const delta)
{
    int                                     k;

#ifdef JO_DEBUG
    if (trail == JO_NULL)
    {
        jo_core_error("trail is null");
        return;
    }
#endif
    for (JO_ZERO(k); k < trail->capacity; ++k)
    {
        trail->history[k].x += delta->x;
        trail->history[k].y += delta->y;
        trail->history[k].z += delta->z;
    }
}

/** @brief The positions seen by the camera put back in the world around the camera of this frame (the view is a rotation
 *  and a translation: the world is the transposed rotation of the view minus the origin) */
static void                                 jo_3d_trail_seen_to_world(jo_3d_trail * const trail,
                                                                      const jo_pos3D_fixed columns[JO_3D_TRAIL_COMPONENTS],
                                                                      const jo_pos3D_fixed * const origin)
{
    jo_vector_fixed                         v;
    int                                     k;
    int                                     i;

    i = trail->newest;
    for (JO_ZERO(k); k < trail->count; ++k)
    {
        v.x = trail->history[i].x - origin->x;
        v.y = trail->history[i].y - origin->y;
        v.z = trail->history[i].z - origin->z;
        trail->world[i].x = jo_vector_fixed_dot(&v, (const jo_vector_fixed *)&columns[0]);
        trail->world[i].y = jo_vector_fixed_dot(&v, (const jo_vector_fixed *)&columns[1]);
        trail->world[i].z = jo_vector_fixed_dot(&v, (const jo_vector_fixed *)&columns[2]);
        i = (i > 0 ? i - 1 : trail->capacity - 1);
    }
}

/** @brief A position kept as it was added (0: the head; clamped to the positions kept) */
static  __jo_force_inline const jo_pos3D_fixed *jo_3d_trail_kept(const jo_3d_trail * const trail, int k)
{
    int                                     i;

    k = JO_CLAMP(k, 0, trail->count - 1);
    i = trail->newest - k;
    return (&trail->history[i >= 0 ? i : i + trail->capacity]);
}

/** @brief A position kept in the world (0: the head; clamped to the positions kept) */
static  __jo_force_inline const jo_pos3D_fixed *jo_3d_trail_position(const jo_3d_trail * const trail, int k)
{
    int                                     i;

    k = JO_CLAMP(k, 0, trail->count - 1);
    i = trail->newest - k;
    i = (i >= 0 ? i : i + trail->capacity);
    return (trail->seen ? &trail->world[i] : &trail->history[i]);
}

/** @brief The colors of the segments kept: the segment between 2 points kept takes the gouraud tables of the segment in the
 *  middle of those it covers, the last one those of the last segment it covers (the ribbon fades as far as its tail: with
 *  the tables of the first segment covered and the colors of the first polygons of the mesh, a trail seen small or in the
 *  transparency layer, most of its points skipped, kept the colors of its head and stopped short)
 *  @param trail Trail
 *  @param kept Points kept along the ribbon
 */
static void                                 jo_3d_trail_keep_colors(jo_3d_trail * const trail, const int kept)
{
    jo_3d_polygon_attribute                 *a;
    int                                     along;
    int                                     row;
    int                                     segment;

    a = trail->mesh->data.attributes;
    for (JO_ZERO(along); along < kept - 1; ++along)
    {
        segment = trail->kept[along + 1] - 1;
        if (along < kept - 2)
            segment = JO_DIV_BY_2(trail->kept[along] + segment);
        for (JO_ZERO(row); row < trail->rows - 1; ++row, ++a)
        {
            a->gouraud_table = (unsigned short)(trail->gouraud + segment * (trail->rows - 1) + row);
            a->color = trail->colors[segment * (trail->rows - 1) + row];
        }
    }
}

/** @brief The center line: the curve through the positions kept, until the first point near the camera; the depth of
 *  each point in the z of its first row
 *  @return Vertices along the ribbon
 */
static int                                  jo_3d_trail_center_line(jo_3d_trail * const trail, const jo_fixed (* const view)[4],
                                                                    const jo_fixed near)
{
    const jo_pos3D_fixed                    *q[JO_3D_TRAIL_CURVE_POINTS];
    const jo_fixed                          *w;
    jo_pos3D_fixed                          *out;
    jo_pos3D_fixed                          c;
    jo_fixed                                z;
    jo_fixed                                scale;
    jo_fixed                                x;
    jo_fixed                                y;
    jo_fixed                                last_x;
    jo_fixed                                last_y;
    int                                     along;
    int                                     last;
    int                                     kept;
    int                                     k;
    int                                     j;

    last = (trail->count - 1) * trail->steps;
    out = trail->mesh->data.points + trail->rows / 2;
    JO_ZERO(k);
    JO_ZERO(j);
    JO_ZERO(kept);
    last_x = last_y = JO_FIXED_0;
    for (JO_ZERO(along); along <= last; ++along)
    {
        if (j == 0)
            c = *jo_3d_trail_position(trail, k);
        else
        {
            q[0] = jo_3d_trail_position(trail, k - 1);
            q[1] = jo_3d_trail_position(trail, k);
            q[2] = jo_3d_trail_position(trail, k + 1);
            q[3] = jo_3d_trail_position(trail, k + 2);
            w = trail->weights[j];
            c.x = jo_fixed_mult(w[0], q[0]->x) + jo_fixed_mult(w[1], q[1]->x) + jo_fixed_mult(w[2], q[2]->x) + jo_fixed_mult(w[3], q[3]->x);
            c.y = jo_fixed_mult(w[0], q[0]->y) + jo_fixed_mult(w[1], q[1]->y) + jo_fixed_mult(w[2], q[2]->y) + jo_fixed_mult(w[3], q[3]->y);
            c.z = jo_fixed_mult(w[0], q[0]->z) + jo_fixed_mult(w[1], q[1]->z) + jo_fixed_mult(w[2], q[2]->z) + jo_fixed_mult(w[3], q[3]->z);
        }
        z = jo_fixed_mult(view[2][0], c.x) + jo_fixed_mult(view[2][1], c.y) + jo_fixed_mult(view[2][2], c.z) + view[2][3];
        if (z < near)
            break;
        // (on the screen less than JO_3D_TRAIL_MIN_STEP_PIXELS from the last point kept: skipped, the head and the tail
        // kept)
        scale = jo_fixed_div(jo_3d_get_projection_distance(), z);
        x = jo_fixed_mult(jo_fixed_mult(view[0][0], c.x) + jo_fixed_mult(view[0][1], c.y) + jo_fixed_mult(view[0][2], c.z) + view[0][3], scale);
        y = jo_fixed_mult(jo_fixed_mult(view[1][0], c.x) + jo_fixed_mult(view[1][1], c.y) + jo_fixed_mult(view[1][2], c.z) + view[1][3], scale);
        if (kept == 0 || along == last || JO_ABS(x - last_x) + JO_ABS(y - last_y) >= JO_3D_TRAIL_MIN_STEP_PIXELS)
        {
            *out = c;
            // (its depth kept in the first row, written after: the width of the ribbon follows it)
            out[-trail->rows / 2].z = z;
            out += trail->rows;
            trail->kept[kept++] = (unsigned short)along;
            last_x = x;
            last_y = y;
        }
        if (++j == trail->steps)
        {
            JO_ZERO(j);
            ++k;
        }
    }
    jo_3d_trail_keep_colors(trail, kept);
    return (kept);
}

/** @brief Set the vertices of the ribbon, facing the camera
 *  @return Vertices along the ribbon (fewer than JO_3D_TRAIL_MIN_POINTS: nothing to draw)
 */
static int                                  jo_3d_trail_build(jo_3d_trail * const trail, const jo_pos3D_fixed * const eye,
                                                              const jo_3d_trail_transform transform, jo_3d_trail_extent * const extent)
{
    jo_pos3D_fixed                          *out;
    const jo_pos3D_fixed                    *p;
    const jo_pos3D_fixed                    *before;
    const jo_pos3D_fixed                    *after;
    jo_vector_fixed                         along;
    jo_vector_fixed                         view;
    jo_vector_fixed                         side;
    jo_vector_fixed                         inner;
    jo_pos3D_fixed                          columns[JO_3D_TRAIL_COMPONENTS];
    jo_pos3D_fixed                          origin;
    jo_fixed                                view_rows[JO_3D_TRAIL_COMPONENTS][4];
    jo_fixed                                half_width;
    jo_fixed                                seen;
    jo_fixed                                head_depth;
    jo_fixed                                length;
    jo_fixed                                scale;
    jo_fixed                                step;
    jo_fixed                                tail_depth;
    jo_fixed                                screen[2][2];
    int                                     n;
    int                                     a;
    int                                     mid;
    int                                     end;

    if (trail->count < JO_3D_TRAIL_MIN_POINTS)
        return (0);
    // (a light that moved less than 2 widths of the trail, or a light the camera follows when the trail is seen by it:
    // nothing to draw, nothing computed)
    p = &trail->history[trail->newest];
    before = jo_3d_trail_kept(trail, trail->count - 1);
    if (JO_ABS(p->x - before->x) + JO_ABS(p->y - before->y) + JO_ABS(p->z - before->z) < JO_MULT_BY_4(trail->head_half_width))
        return (0);
    jo_3d_trail_view(transform, columns, &origin);
    if (trail->seen)
        jo_3d_trail_seen_to_world(trail, columns, &origin);
    for (a = 0; a < JO_3D_TRAIL_COMPONENTS; ++a)
    {
        view_rows[a][0] = ((const jo_fixed *)&columns[0])[a];
        view_rows[a][1] = ((const jo_fixed *)&columns[1])[a];
        view_rows[a][2] = ((const jo_fixed *)&columns[2])[a];
        view_rows[a][3] = ((const jo_fixed *)&origin)[a];
    }
    if ((n = jo_3d_trail_center_line(trail, (const jo_fixed (*)[4])view_rows, __jo_vdp1_near_z + JO_MAX(trail->head_half_width, trail->tail_half_width))) <
        JO_3D_TRAIL_MIN_POINTS)
        return (n);
    mid = trail->rows / 2;
    step = jo_fixed_div(trail->tail_half_width - trail->head_half_width, jo_int2fixed(jo_3d_trail_length(trail)));
    side.x = JO_FIXED_0;
    side.y = JO_FIXED_1;
    side.z = JO_FIXED_0;
    out = trail->mesh->data.points;
    // The width as seen from the camera: the width at the depth of the head, thinner on the screen toward the tail even
    // when the tail comes near the camera
    head_depth = jo_fixed_div(JO_FIXED_1, out[0].z);
    // (the size on the screen: the head and the tail projected, the width at the head)
    tail_depth = out[(n - 1) * trail->rows].z;
    for (end = 0; end < 2; ++end)
    {
        p = &out[(end == 0 ? 0 : n - 1) * trail->rows + mid];
        scale = jo_fixed_div(jo_3d_get_projection_distance(), end == 0 ? out[0].z : tail_depth);
        screen[end][0] = jo_fixed_mult(jo_fixed_mult(columns[0].x, p->x) + jo_fixed_mult(columns[1].x, p->y) +
                                       jo_fixed_mult(columns[2].x, p->z) + origin.x, scale);
        screen[end][1] = jo_fixed_mult(jo_fixed_mult(columns[0].y, p->x) + jo_fixed_mult(columns[1].y, p->y) +
                                       jo_fixed_mult(columns[2].y, p->z) + origin.y, scale);
    }
    extent->along = JO_MAX(JO_ABS(screen[1][0] - screen[0][0]), JO_ABS(screen[1][1] - screen[0][1]));
    extent->across = jo_fixed_mult(JO_MULT_BY_2(JO_MAX(trail->head_half_width, trail->tail_half_width)),
                                   jo_fixed_mult(jo_3d_get_projection_distance(), head_depth));
    for (JO_ZERO(a); a < n; ++a)
    {
        p = &out[mid];
        // (the width of the point kept from its place along the trail: the points skipped between 2 points kept narrow
        // the ribbon too, it ends in a point whatever its size on the screen)
        half_width = trail->head_half_width + step * trail->kept[a];
        seen = jo_fixed_mult(half_width, jo_fixed_mult(out[0].z, head_depth));
        before = (a + 1 < n ? p + trail->rows : p);
        after = (a > 0 ? p - trail->rows : p);
        along.x = after->x - before->x;
        along.y = after->y - before->y;
        along.z = after->z - before->z;
        view.x = p->x - eye->x;
        view.y = p->y - eye->y;
        view.z = p->z - eye->z;
        inner.x = (jo_fixed)(((long long)along.y * view.z - (long long)along.z * view.y) >> JO_3D_TRAIL_CROSS_SHIFT);
        inner.y = (jo_fixed)(((long long)along.z * view.x - (long long)along.x * view.z) >> JO_3D_TRAIL_CROSS_SHIFT);
        inner.z = (jo_fixed)(((long long)along.x * view.y - (long long)along.y * view.x) >> JO_3D_TRAIL_CROSS_SHIFT);
        // (the length within 12 % without a square root: the width of the ribbon as much; a light that stops: the
        // previous side is kept)
        length = jo_distance_2d_approx(jo_distance_2d_approx(JO_ABS(inner.x), JO_ABS(inner.y)), JO_ABS(inner.z));
        if (length > 0)
        {
            scale = jo_fixed_div(JO_FIXED_1, length);
            side.x = jo_fixed_mult(inner.x, scale);
            side.y = jo_fixed_mult(inner.y, scale);
            side.z = jo_fixed_mult(inner.z, scale);
        }
        inner.x = jo_fixed_mult(side.x, seen);
        inner.y = jo_fixed_mult(side.y, seen);
        inner.z = jo_fixed_mult(side.z, seen);
        out[0].x = p->x + inner.x;
        out[0].y = p->y + inner.y;
        out[0].z = p->z + inner.z;
        out[trail->rows - 1].x = p->x - inner.x;
        out[trail->rows - 1].y = p->y - inner.y;
        out[trail->rows - 1].z = p->z - inner.z;
        if (trail->rows == JO_3D_TRAIL_CORE_ROWS)
        {
            inner.x = jo_fixed_mult(inner.x, trail->core);
            inner.y = jo_fixed_mult(inner.y, trail->core);
            inner.z = jo_fixed_mult(inner.z, trail->core);
            out[1].x = p->x + inner.x;
            out[1].y = p->y + inner.y;
            out[1].z = p->z + inner.z;
            out[3].x = p->x - inner.x;
            out[3].y = p->y - inner.y;
            out[3].z = p->z - inner.z;
        }
        out += trail->rows;
    }
    return (n);
}

/** @brief The polygons of a trail to draw, from its size on the screen: none for a dot, one quad across per segment for a
 *  thin line (the middle quads: the core), else all
 *  @param trail Trail
 *  @param points Vertices along the ribbon (from jo_3d_trail_build())
 *  @param extent Its size on the screen
 *  @param ranges Output: the ranges of polygons (JO_3D_TRAIL_MAX_SEGMENTS at most)
 *  @return Ranges (0: nothing to draw)
 */
static int                                  jo_3d_trail_ranges(const jo_3d_trail * const trail, const int points,
                                                               const jo_3d_trail_extent * const extent,
                                                               jo_3d_polygon_range * const ranges)
{
    int                                     a;

    if (JO_MAX(extent->along, extent->across) < JO_3D_TRAIL_MIN_PIXELS)
        return (0);
    if (extent->across >= JO_3D_TRAIL_THIN_PIXELS || points - 1 > JO_3D_TRAIL_MAX_SEGMENTS)
    {
        JO_ZERO(ranges[0].first);
        ranges[0].count = (unsigned short)((trail->rows - 1) * (points - 1));
        return (1);
    }
    for (JO_ZERO(a); a < points - 1; ++a)
    {
        ranges[a].first = (unsigned short)(a * (trail->rows - 1) + (trail->rows - 1) / 2 - (trail->rows == JO_3D_TRAIL_CORE_ROWS ? 1 : 0));
        ranges[a].count = (unsigned short)(trail->rows == JO_3D_TRAIL_CORE_ROWS ? 2 : 1);
    }
    return (points - 1);
}

bool                                        jo_3d_trail_draw(jo_3d_trail * const trail, const jo_pos3D_fixed * const eye)
{
    jo_3d_polygon_range                     ranges[JO_3D_TRAIL_MAX_SEGMENTS];
    jo_3d_trail_extent                      extent;
    int                                     points;
    int                                     count;

#ifdef JO_DEBUG
    if (trail == JO_NULL)
    {
        jo_core_error("trail is null");
        return (false);
    }
#endif
    if ((points = jo_3d_trail_build(trail, eye, jo_3d_transform_point, &extent)) < JO_3D_TRAIL_MIN_POINTS ||
        (count = jo_3d_trail_ranges(trail, points, &extent, ranges)) == 0)
        return (true);
    return (jo_3d_mesh_draw_ranges(trail->mesh, (unsigned int)(points * trail->rows), ranges, (unsigned int)count));
}

#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT

bool                                        jo_3d_slave_trail_draw(jo_3d_trail * const trail, const jo_pos3D_fixed * const eye)
{
    jo_3d_polygon_range                     ranges[JO_3D_TRAIL_MAX_SEGMENTS];
    jo_3d_trail_extent                      extent;
    int                                     points;
    int                                     count;

    if ((points = jo_3d_trail_build(trail, eye, jo_3d_slave_transform_point, &extent)) < JO_3D_TRAIL_MIN_POINTS ||
        (count = jo_3d_trail_ranges(trail, points, &extent, ranges)) == 0)
        return (true);
    return (jo_3d_slave_mesh_draw_ranges(trail->mesh, (unsigned int)(points * trail->rows), ranges, (unsigned int)count));
}

#endif /* !JO_COMPILE_WITH_DUAL_CPU_SUPPORT */

#endif /* !JO_COMPILE_WITH_3D_SUPPORT */

/*
** END OF FILE
*/
