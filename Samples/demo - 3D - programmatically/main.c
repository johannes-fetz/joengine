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

#include <jo/jo.h>

/*
** A corner of a cube made of 2 faces (yellow and cyan) seen from both sides. Each face is 2 quads back to back, drawn on
** their front side only. The VDP1 has no depth buffer: the polygons are drawn from the farthest to the nearest (painter's
** algorithm), each with one depth. With these 2 rules, the order is always right while the corner turns:
**   - the vertices of a quad are clockwise seen from its front side, the back side is not drawn (single plane);
**   - an outside quad is sorted on its nearest vertex, an inside quad on its farthest (they share an edge: an outside quad
**     that covers an inside one is always drawn after it).
*/

#define HALF_SIZE               (50)
#define FACE_COUNT              (2)
#define QUADS_PER_FACE          (2)
#define QUAD_COUNT              (FACE_COUNT * QUADS_PER_FACE)
#define VERTICES_PER_QUAD       (4)

jo_camera                       cam;
jo_3d_mesh                      *mesh;

static const jo_vertice         corner[QUAD_COUNT * VERTICES_PER_QUAD] =
{
    // Yellow face (z = -HALF_SIZE), outside then inside: the same vertices in reverse order
    {-HALF_SIZE, -HALF_SIZE, -HALF_SIZE}, {HALF_SIZE, -HALF_SIZE, -HALF_SIZE}, {HALF_SIZE, HALF_SIZE, -HALF_SIZE}, {-HALF_SIZE, HALF_SIZE, -HALF_SIZE},
    {-HALF_SIZE, HALF_SIZE, -HALF_SIZE}, {HALF_SIZE, HALF_SIZE, -HALF_SIZE}, {HALF_SIZE, -HALF_SIZE, -HALF_SIZE}, {-HALF_SIZE, -HALF_SIZE, -HALF_SIZE},
    // Cyan face (x = -HALF_SIZE), outside then inside
    {-HALF_SIZE, -HALF_SIZE, HALF_SIZE}, {-HALF_SIZE, -HALF_SIZE, -HALF_SIZE}, {-HALF_SIZE, HALF_SIZE, -HALF_SIZE}, {-HALF_SIZE, HALF_SIZE, HALF_SIZE},
    {-HALF_SIZE, HALF_SIZE, HALF_SIZE}, {-HALF_SIZE, HALF_SIZE, -HALF_SIZE}, {-HALF_SIZE, -HALF_SIZE, -HALF_SIZE}, {-HALF_SIZE, -HALF_SIZE, HALF_SIZE},
};

static const jo_color           face_colors[FACE_COUNT] = { JO_COLOR_Yellow, JO_COLOR_Cyan };

void			    my_draw(void)
{
    static short    rx, ry, rz;

    jo_printf(12, 1, "*Custom 3D demo*");

    jo_3d_camera_look_at(&cam);
    jo_3d_push_matrix();
    {
        jo_3d_rotate_matrix(rx, ry, rz);
        rx += 3;
        ry += 2;
        rz += 1;
        jo_3d_mesh_draw(mesh);
    }
    jo_3d_pop_matrix();

    jo_printf(0, 28, "Polygon count: %d  ", jo_3d_get_polygon_count());
}

void                create_corner(void)
{
    unsigned int    i;
    bool            inside;

    // We create programmatically a mesh of 4 quads (16 vertices, 4 per quad)
    // Note : There is also jo_3d_create_mesh_from_vertices() and jo_3d_create_mesh_from_vertices_and_normals()
    mesh = jo_3d_create_mesh(QUAD_COUNT);
    for (i = 0; i < QUAD_COUNT * VERTICES_PER_QUAD; ++i)
        jo_3d_set_mesh_vertice(mesh, jo_int2fixed(corner[i].x), jo_int2fixed(corner[i].y), jo_int2fixed(corner[i].z), i);
    // Note: If the coordinates of the two last vertices in a quad are identical, this will produce a triangle
    for (i = 0; i < QUAD_COUNT; ++i)
    {
        inside = (i % QUADS_PER_FACE) != 0;
        // The color first: it sets the sort of the quad back to JO_3D_SORT_CENTER
        jo_3d_set_mesh_polygon_color(mesh, face_colors[i / QUADS_PER_FACE], i);
        jo_3d_set_mesh_polygon_single_plane(mesh, true, i);
        jo_3d_set_mesh_polygon_sort(mesh, inside ? JO_3D_SORT_MAX : JO_3D_SORT_MIN, i);
    }
    // Note: of course, you can also use other methods like jo_3d_set_mesh_polygon_transparency(), jo_3d_set_mesh_polygon_texture(), etc
}

void			jo_main(void)
{
	jo_core_init(JO_COLOR_Black);
    jo_3d_camera_init(&cam);
    create_corner();
	jo_core_add_callback(my_draw);
	jo_core_run();
}

/*
** END OF FILE
*/
