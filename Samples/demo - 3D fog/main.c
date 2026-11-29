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
** A road between pillars that goes into the fog.
** A: change the curve of the fog, B: fog on / off, C: drop the polygons beyond the fog on / off, up / down: speed
*/

#define FOG_COLOR           JO_COLOR_RGB(168, 184, 200)
#define FOG_START           (120)
#define FOG_END             (640)
#define TILE                (40)
#define TILES_X             (6)
#define TILES_Z             (20)
#define FLOOR_Y             (40)
#define PILLAR_SIZE         (12)
#define PILLAR_ROWS         (10)
#define PILLAR_SPACING      (TILE * TILES_Z / PILLAR_ROWS)
#define PILLAR_X            (TILE * TILES_X / 2 + PILLAR_SIZE)
#define CAMERA_HEIGHT       (8)
#define CAMERA_LOOK_AHEAD   (100)
#define TEXTURE_SIZE        (32)
#define CHECKER_SHIFT       (3)
#define MAX_SPEED           (8)
#define ROAD_DARK           JO_COLOR_RGB(64, 64, 72)
#define ROAD_LIGHT          JO_COLOR_RGB(112, 112, 120)
#define ROAD_LINE           JO_COLOR_RGB(240, 224, 64)
#define PILLAR_RED          JO_COLOR_RGB(176, 64, 40)
#define PILLAR_SAND         JO_COLOR_RGB(224, 200, 160)
#define PILLAR_BLUE         JO_COLOR_RGB(40, 120, 200)
#define LIGHT_X             (1)
#define LIGHT_Y             (1)
#define LIGHT_Z             (0)
#define TEXT_X              (1)
#define TEXT_TOP            (1)
#define TEXT_BOTTOM         (26)
#define CUBE_FACES          (6)

static jo_camera            camera;
static jo_3d_mesh           *road;
static jo_3d_mesh           *textured_pillar;
static jo_3d_mesh           *colored_pillar;
static jo_color             road_pixels[TEXTURE_SIZE * TEXTURE_SIZE];
static jo_color             pillar_pixels[TEXTURE_SIZE * TEXTURE_SIZE];
static int                  camera_z = 0;
static int                  speed = 2;
static int                  curve = JO_3D_FOG_SMOOTH;
static bool                 fog = true;
static bool                 culling = true;

static const char           *curve_names[] = {"linear     ", "smooth     ", "exponential", "squared    "};

static void                 make_textures(void)
{
    int                     x;
    int                     y;
    bool                    dark;

    for (y = 0; y < TEXTURE_SIZE; ++y)
        for (x = 0; x < TEXTURE_SIZE; ++x)
        {
            dark = ((x >> CHECKER_SHIFT) ^ (y >> CHECKER_SHIFT)) & 1;
            road_pixels[y * TEXTURE_SIZE + x] = dark ? ROAD_DARK : ROAD_LIGHT;
            if (x == TEXTURE_SIZE / 2)
                road_pixels[y * TEXTURE_SIZE + x] = ROAD_LINE;
            pillar_pixels[y * TEXTURE_SIZE + x] = (y >> CHECKER_SHIFT) & 1 ? PILLAR_RED : PILLAR_SAND;
        }
}

static jo_3d_mesh           *make_road(const int texture)
{
    jo_vertice              vertices[TILES_X * TILES_Z * JO_3D_QUAD_VERTEX_COUNT];
    jo_vertice              center;
    jo_vertice              right = {TILE / 2, 0, 0};
    jo_vertice              down = {0, 0, -TILE / 2};
    jo_3d_mesh              *mesh;
    int                     x;
    int                     z;

    for (z = 0; z < TILES_Z; ++z)
        for (x = 0; x < TILES_X; ++x)
        {
            center.x = (x - TILES_X / 2) * TILE + TILE / 2;
            center.y = FLOOR_Y;
            center.z = z * TILE + TILE / 2;
            jo_3d_set_quad_vertices(&vertices[(z * TILES_X + x) * JO_3D_QUAD_VERTEX_COUNT], &center, &right, &down);
        }
    mesh = jo_3d_create_mesh_from_vertices(TILES_X * TILES_Z, vertices);
    jo_3d_set_mesh_texture(mesh, texture);
    return (mesh);
}

static jo_3d_mesh           *make_pillar(void)
{
    static const jo_vertice normals[CUBE_FACES] = {{0, 0, 1}, {-1, 0, 0}, {0, 0, -1}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}};
    jo_vertice              cube[] = JO_3D_CUBE_VERTICES(PILLAR_SIZE);
    jo_3d_mesh              *mesh;
    int                     i;

    mesh = jo_3d_create_mesh_from_vertices(CUBE_FACES, cube);
    for (i = 0; i < CUBE_FACES; ++i)
        jo_3d_set_mesh_normal(mesh, jo_int2fixed(normals[i].x), jo_int2fixed(normals[i].y), jo_int2fixed(normals[i].z), i);
    jo_3d_set_mesh_light(mesh, true);
    return (mesh);
}

static void                 draw_pillars(const int first_z)
{
    int                     i;
    int                     z;

    for (i = 0; i < PILLAR_ROWS; ++i)
    {
        z = first_z + i * PILLAR_SPACING;
        jo_3d_push_matrix();
        {
            jo_3d_translate_matrix(-PILLAR_X, FLOOR_Y - PILLAR_SIZE, z);
            jo_3d_mesh_draw(textured_pillar);
        }
        jo_3d_pop_matrix();
        jo_3d_push_matrix();
        {
            jo_3d_translate_matrix(PILLAR_X, FLOOR_Y - PILLAR_SIZE, z);
            jo_3d_mesh_draw(colored_pillar);
        }
        jo_3d_pop_matrix();
    }
}

static void                 apply_fog(void)
{
    if (!fog)
    {
        jo_3d_disable_fog();
        return;
    }
    jo_3d_set_fog_curve((jo_3d_fog_curve)curve);
    jo_3d_set_fog_culling(culling);
    jo_3d_set_fog(FOG_COLOR, jo_int2fixed(FOG_START), jo_int2fixed(FOG_END), JO_3D_FOG_DEFAULT_POLYGONS);
}

static void                 read_pad(void)
{
    if (jo_is_pad1_key_down(JO_KEY_A))
        curve = (curve + 1) % (JO_3D_FOG_SQUARED + 1);
    if (jo_is_pad1_key_down(JO_KEY_B))
        fog = !fog;
    if (jo_is_pad1_key_down(JO_KEY_C))
        culling = !culling;
    if (jo_is_pad1_key_down(JO_KEY_UP) && speed < MAX_SPEED)
        ++speed;
    if (jo_is_pad1_key_down(JO_KEY_DOWN) && speed > 0)
        --speed;
    if (jo_is_pad1_key_down(JO_KEY_A) || jo_is_pad1_key_down(JO_KEY_B) || jo_is_pad1_key_down(JO_KEY_C))
        apply_fog();
}

static void                 draw(void)
{
    int                     offset;

    read_pad();
    camera_z += speed;
    offset = camera_z % PILLAR_SPACING;
    jo_3d_camera_set_viewpoint(&camera, 0, FLOOR_Y - CAMERA_HEIGHT - PILLAR_SIZE, offset);
    jo_3d_camera_set_target(&camera, 0, FLOOR_Y - CAMERA_HEIGHT - PILLAR_SIZE, offset + CAMERA_LOOK_AHEAD);
    jo_3d_camera_look_at(&camera);
    jo_3d_light(LIGHT_X, LIGHT_Y, LIGHT_Z);
    jo_3d_mesh_draw(road);
    draw_pillars(PILLAR_SPACING);
    jo_printf(TEXT_X, TEXT_TOP, "Fog (B): %s   Curve (A): %s", fog ? "on " : "off", curve_names[curve]);
    jo_printf(TEXT_X, TEXT_TOP + 1, "Dropped beyond the fog (C): %s", culling ? "yes" : "no ");
    jo_printf(TEXT_X, TEXT_BOTTOM, "Polygons: %d / %d   ", jo_3d_get_displayed_polygon_count(), jo_3d_get_polygon_count());
    jo_printf(TEXT_X, TEXT_BOTTOM + 1, "In the fog: %d   ", jo_3d_get_fog_polygon_count());
}

void                        jo_main(void)
{
    int                     road_texture;

    jo_core_init(FOG_COLOR);
    jo_3d_camera_init(&camera);
    make_textures();
    road_texture = jo_sprite_add_rgb(road_pixels, TEXTURE_SIZE, TEXTURE_SIZE);
    jo_3d_set_texture_mipmaps(road_texture);
    jo_3d_set_texture_subdivision(road_texture);
    road = make_road(road_texture);
    textured_pillar = make_pillar();
    jo_3d_set_mesh_texture(textured_pillar, jo_sprite_add_rgb(pillar_pixels, TEXTURE_SIZE, TEXTURE_SIZE));
    colored_pillar = make_pillar();
    jo_3d_set_mesh_color(colored_pillar, PILLAR_BLUE);
    apply_fog();
    jo_core_add_callback(draw);
    jo_core_run();
}

/*
** END OF FILE
*/
