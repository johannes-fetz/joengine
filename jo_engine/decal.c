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
/** @file decal.c
 *  @author Johannes Fetz
 *
 *  @brief Marks flat on the walls of the cells (see jo/decal.h)
 */

#include <stdbool.h>
#include "jo/conf.h"

#if defined(JO_COMPILE_WITH_FS_SUPPORT) && defined(JO_COMPILE_WITH_3D_SUPPORT)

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
#include "jo/light.h"
#include "jo/level.h"
#include "jo/cell.h"
#include "jo/decal.h"

/** @brief A mark: its place, turned flat on the surface (a sprite faces -Z, turned around Y then around X), its cell */
typedef struct
{
    jo_pos3D_fixed                          position;
    short                                   yaw;        // Flat on the wall hit (degrees)
    short                                   pitch;      // 0 on a wall, -90 / 90 on a floor or a ceiling
    short                                   cell;       // Its cell (jo_cells_object_cell(): found once, the mark doesn't move), -1: none
    bool                                    used;
}                                           jo_decal;

/** @brief The marks in one mesh (a quad each, in the world: their corners are set when they are made) */
static jo_3d_mesh                           *__jo_decals_mesh = JO_NULL;
static jo_decal                             *__jo_decals = JO_NULL;
static jo_3d_polygon_range                  *__jo_decals_ranges = JO_NULL;
static bool                                 *__jo_decals_drawn = JO_NULL;
static int                                  __jo_decals_count = 0;
static int                                  __jo_decals_next = 0;
static jo_fixed                             __jo_decals_size;

void                                        jo_decals_free(void)
{
    if (__jo_decals_mesh != JO_NULL)
        jo_3d_free_mesh(__jo_decals_mesh);
    if (__jo_decals != JO_NULL)
        jo_free(__jo_decals);
    if (__jo_decals_ranges != JO_NULL)
        jo_free(__jo_decals_ranges);
    if (__jo_decals_drawn != JO_NULL)
        jo_free(__jo_decals_drawn);
    __jo_decals_mesh = JO_NULL;
    __jo_decals = JO_NULL;
    __jo_decals_ranges = JO_NULL;
    __jo_decals_drawn = JO_NULL;
    __jo_decals_count = 0;
}

void                                        jo_decals_clear(void)
{
    int                                     k;

    for (k = 0; k < __jo_decals_count; ++k)
        __jo_decals[k].used = false;
    __jo_decals_next = 0;
}

bool                                        jo_decals_create(const int sprite_id, const jo_fixed size, const int count,
                                                             const unsigned short gouraud_table)
{
    int                                     k;

    jo_decals_free();
    if (count <= 0 ||
        (__jo_decals_mesh = jo_3d_create_indexed_mesh((unsigned int)(count * 4), (unsigned int)count)) == JO_NULL ||
        (__jo_decals = (jo_decal *)jo_malloc((unsigned int)count * sizeof(jo_decal))) == JO_NULL ||
        (__jo_decals_ranges = (jo_3d_polygon_range *)jo_malloc((unsigned int)count * sizeof(jo_3d_polygon_range))) == JO_NULL ||
        (__jo_decals_drawn = (bool *)jo_malloc((unsigned int)count * sizeof(bool))) == JO_NULL)
    {
        jo_decals_free();
        return (false);
    }
    __jo_decals_count = count;
    __jo_decals_size = size;
    for (k = 0; k < count; ++k)
    {
        __jo_decals_mesh->data.polygons[k].vertices[0] = (unsigned short)(k * 4);
        __jo_decals_mesh->data.polygons[k].vertices[1] = (unsigned short)(k * 4 + 1);
        __jo_decals_mesh->data.polygons[k].vertices[2] = (unsigned short)(k * 4 + 2);
        __jo_decals_mesh->data.polygons[k].vertices[3] = (unsigned short)(k * 4 + 3);
    }
    jo_3d_set_mesh_texture(__jo_decals_mesh, sprite_id);
    jo_3d_set_mesh_light(__jo_decals_mesh, false);
    jo_3d_set_mesh_screen_doors(__jo_decals_mesh, false);
    // (seen from both sides, like a sprite: a mark on a thin wall is seen from the other side too)
    for (k = 0; k < count; ++k)
    {
        __jo_decals_mesh->data.attributes[k].plane = JO_3D_DUAL_PLANE;
        if (gouraud_table != 0)
        {
            __jo_decals_mesh->data.attributes[k].draw_mode |= JO_VDP1_COLOR_CALC_GOURAUD;
            __jo_decals_mesh->data.attributes[k].gouraud_table = gouraud_table;
        }
    }
    jo_decals_clear();
    return (true);
}

/** @brief The quad of a mark in the mesh: the corners of the sprite turned by its yaw and its pitch, as the matrix of a 3D
 *  sprite would (turned around Y, then around X)
 */
static void                                 jo_decal_set_quad(const int k)
{
    const jo_decal                          *m;
    const jo_fixed                          half = __jo_decals_size / 2;
    jo_pos3D_fixed                          *p;
    jo_fixed                                sy;
    jo_fixed                                cy;
    jo_fixed                                sp;
    jo_fixed                                cp;
    jo_fixed                                x;
    jo_fixed                                y;
    jo_fixed                                yy;
    jo_fixed                                zz;
    int                                     c;

    m = &__jo_decals[k];
    sy = jo_sin(m->yaw);
    cy = jo_cos(m->yaw);
    sp = jo_sin(m->pitch);
    cp = jo_cos(m->pitch);
    p = __jo_decals_mesh->data.points + k * 4;
    // (the corners of the sprite: (-h, -h), (h, -h), (h, h), (-h, h) in its plane, z = 0)
    for (c = 0; c < 4; ++c)
    {
        x = c == 1 || c == 2 ? half : -half;
        y = c >= 2 ? half : -half;
        // Around X by the pitch (jo_3d_rotate_matrix_x: y' = y cos - z sin, z' = y sin + z cos, z = 0)
        yy = jo_fixed_mult(y, cp);
        zz = jo_fixed_mult(y, sp);
        // Around Y by the yaw (jo_3d_rotate_matrix_y: x' = x cos + z sin, z' = -x sin + z cos)
        p[c].x = m->position.x + jo_fixed_mult(x, cy) + jo_fixed_mult(zz, sy);
        p[c].y = m->position.y + yy;
        p[c].z = m->position.z - jo_fixed_mult(x, sy) + jo_fixed_mult(zz, cy);
    }
}

void                                        jo_decal_add(const jo_pos3D_fixed * const position, const jo_pos3D_fixed * const normal)
{
    jo_decal                                *m;

    if (__jo_decals_count == 0)
        return;
    m = &__jo_decals[__jo_decals_next];
    m->position = *position;
    m->cell = (short)jo_cells_object_cell(position->x, position->y, position->z);
    // Flat on the surface hit: a sprite faces -Z, turned by the yaw it faces (-sin yaw, 0, -cos yaw)
    if (JO_ABS(normal->y) > JO_FIXED_1 / 2)
    {
        m->yaw = 0;
        m->pitch = normal->y < 0 ? -90 : 90;
    }
    else
    {
        m->yaw = (short)jo_atan2_degrees(-normal->x, -normal->z);
        m->pitch = 0;
    }
    jo_decal_set_quad(__jo_decals_next);
    m->used = true;
    __jo_decals_next = (__jo_decals_next + 1) % __jo_decals_count;
}

void                                        jo_decals_draw(const int sort_bias)
{
    const int                               depth_bias = jo_3d_get_depth_bias();
    int                                     range_count;
    int                                     bias;
    int                                     cell;
    int                                     r;
    int                                     g;
    int                                     b;
    int                                     k;
    int                                     j;

    for (k = 0; k < __jo_decals_count; ++k)
        __jo_decals_drawn[k] = !__jo_decals[k].used;
    for (k = 0; k < __jo_decals_count; ++k)
    {
        if (__jo_decals_drawn[k])
            continue;
        cell = __jo_decals[k].cell;
        bias = jo_cells_depth_bias_of(cell);
        range_count = 0;
        for (j = k; j < __jo_decals_count; ++j)
            if (!__jo_decals_drawn[j] && __jo_decals[j].cell == cell)
            {
                __jo_decals_drawn[j] = true;
                jo_3d_add_polygon_range(__jo_decals_ranges, &range_count, j, 1);
            }
        if (bias < 0)
            continue;
        // (the light of the lamps at the first mark of the cell: the red alarm is the same in the whole room)
        jo_3d_point_lights_sample(&__jo_decals[k].position, &r, &g, &b);
        jo_3d_set_tint(r, g, b);
        jo_3d_set_depth_bias(depth_bias + bias - sort_bias);
        // (in a room seen through a door: the far window, clipped to the door)
        jo_3d_select_window(jo_cells_window_of(bias));
        jo_3d_mesh_draw_ranges(__jo_decals_mesh, __jo_decals_mesh->data.point_count, __jo_decals_ranges, range_count);
        jo_3d_select_window(JO_3D_NEAR_WINDOW);
        jo_3d_set_tint(0, 0, 0);
    }
    jo_3d_set_depth_bias(depth_bias);
}

#endif /* !JO_COMPILE_WITH_FS_SUPPORT && JO_COMPILE_WITH_3D_SUPPORT */

/*
** END OF FILE
*/
