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

/*
** Stereoscopy for anaglyph glasses (red and cyan at the start, red on the left eye): crates come from the depth, cross the plane of the screen
** and come out of it, in front of far stars. The 3D is drawn once per eye by jo_3d_stereo_draw(), the HUD once.
**
** Left / right: distance between the eyes (the depth), up / down: distance of the screen plane,
** A: stereoscopy on / off, B: colors (color, half color, gray), X: glasses (red / cyan, cyan / red, green / magenta,
** magenta / green, amber / blue, blue / amber, red / green, green / red), C: motion on / off
*/

#include <jo/jo.h>

#define CUBE_SIZE           (18)
#define CUBE_FACES          (6)
#define CUBE_COUNT          (14)
#define CUBE_NEAREST        (-105)
#define CUBE_DEPTH          (640)
#define CUBE_SPREAD_X       (130)
#define CUBE_SPREAD_Y       (80)
#define CUBE_SPEED          (JO_FLOAT_TO_FIXED(1.25))
#define STAR_COUNT          (48)
#define STAR_NEAREST        (560)
#define STAR_DEPTH          (600)
#define STAR_SPREAD         (4)
#define STAR_SIZE           (2)
#define CAMERA_DISTANCE     (150)
#define CAMERA_SWING        (JO_INT_TO_FIXED(40))
#define CAMERA_SPEED        (JO_DEG_TO_ANGLE(0.4))
#define SPIN_SPEED          (JO_DEG_TO_ANGLE(0.8))
#define EYE_DEFAULT         (8)
#define EYE_STEP            (1)
#define EYE_MAX             (30)
#define SCREEN_DEFAULT      (150)
#define SCREEN_STEP         (10)
#define SCREEN_MIN          (40)
#define SCREEN_MAX          (600)
#define COLOR_MODES         (3)
#define GLASSES_COUNT       (8)
#define SEED                (1234)
#define LIGHT_X             (-1)
#define LIGHT_Y             (-1)
#define LIGHT_Z             (-2)

enum
{
    TEXTURE_CRATE = 0,
    TEXTURE_AMMO,
    TEXTURE_CHEST,
    TEXTURE_COUNT
};

typedef struct
{
    int                     x;
    int                     y;
    jo_fixed                z;
    int                     texture;
    int                     spin;
}                           cube;

static const char           *color_names[COLOR_MODES] = {"color     ", "half color", "gray      "};
static const char           *glasses_names[GLASSES_COUNT] =
{
    "red / cyan     ", "cyan / red     ", "green / magenta", "magenta / green", "amber / blue   ", "blue / amber   ",
    "red / green    ", "green / red    "
};
static jo_vertice           cube_vertices[] = JO_3D_CUBE_VERTICES(CUBE_SIZE);
static jo_3d_mesh           *meshes[TEXTURE_COUNT];
static cube                 cubes[CUBE_COUNT];
static jo_pos3D             stars[STAR_COUNT];
static jo_camera            camera;
static unsigned int         seed = SEED;
static int                  star_sprite;
static jo_angle             spin = 0;
static jo_angle             camera_angle = 0;
static bool                 moving = true;
static int                  eye_distance = EYE_DEFAULT;
static int                  screen_distance = SCREEN_DEFAULT;
static int                  colors = JO_3D_STEREO_HALF_COLOR;
static int                  glasses = JO_3D_STEREO_RED_CYAN;

static void                 place_cube(cube * const c, const int depth)
{
    c->x = jo_random_seeded_range(&seed, -CUBE_SPREAD_X, CUBE_SPREAD_X);
    c->y = jo_random_seeded_range(&seed, -CUBE_SPREAD_Y, CUBE_SPREAD_Y);
    c->z = depth * JO_FIXED_1;
    c->texture = jo_random_seeded_range(&seed, 0, TEXTURE_COUNT - 1);
    c->spin = jo_random_seeded_range(&seed, -TEXTURE_COUNT, TEXTURE_COUNT) | 1;
}

static void                 draw_scene(void)
{
    int                     i;

    jo_3d_camera_look_at(&camera);
    jo_3d_push_matrix();
    {
        jo_3d_set_scale(STAR_SIZE, STAR_SIZE, STAR_SIZE);
        for (i = 0; i < STAR_COUNT; ++i)
            jo_3d_draw_billboard(star_sprite, stars[i].x / STAR_SIZE, stars[i].y / STAR_SIZE, stars[i].z / STAR_SIZE);
    }
    jo_3d_pop_matrix();
    for (i = 0; i < CUBE_COUNT; ++i)
    {
        jo_3d_push_matrix();
        {
            jo_3d_translate_matrix_fixed(cubes[i].x * JO_FIXED_1, cubes[i].y * JO_FIXED_1, cubes[i].z);
            jo_3d_rotate_matrix_angle_y((jo_angle)(spin * cubes[i].spin));
            jo_3d_rotate_matrix_angle_x((jo_angle)(spin * (cubes[i].spin + i)));
            jo_3d_mesh_draw(meshes[cubes[i].texture]);
        }
        jo_3d_pop_matrix();
    }
}

static void                 move_cubes(void)
{
    int                     i;

    for (i = 0; i < CUBE_COUNT; ++i)
    {
        cubes[i].z -= CUBE_SPEED;
        if (cubes[i].z < CUBE_NEAREST * JO_FIXED_1)
            place_cube(&cubes[i], CUBE_NEAREST + CUBE_DEPTH);
    }
}

static void                 read_pad(void)
{
    if (jo_is_pad1_key_down(JO_KEY_A))
    {
        if (jo_3d_stereo_is_enabled())
            jo_3d_stereo_disable();
        else
            jo_3d_stereo_enable((jo_3d_stereo_colors)colors);
    }
    if (jo_is_pad1_key_down(JO_KEY_B))
    {
        colors = (colors + 1) % COLOR_MODES;
        jo_3d_stereo_set_colors((jo_3d_stereo_colors)colors);
    }
    if (jo_is_pad1_key_down(JO_KEY_X))
    {
        glasses = (glasses + 1) % GLASSES_COUNT;
        jo_3d_stereo_set_glasses((jo_3d_stereo_glasses)glasses);
    }
    if (jo_is_pad1_key_down(JO_KEY_C))
        moving = !moving;
    if (jo_is_pad1_key_down(JO_KEY_LEFT))
        eye_distance = JO_MAX(eye_distance - EYE_STEP, 0);
    if (jo_is_pad1_key_down(JO_KEY_RIGHT))
        eye_distance = JO_MIN(eye_distance + EYE_STEP, EYE_MAX);
    if (jo_is_pad1_key_down(JO_KEY_DOWN))
        screen_distance = JO_MAX(screen_distance - SCREEN_STEP, SCREEN_MIN);
    if (jo_is_pad1_key_down(JO_KEY_UP))
        screen_distance = JO_MIN(screen_distance + SCREEN_STEP, SCREEN_MAX);
    jo_3d_stereo_set_depth(eye_distance, screen_distance);
}

static void                 my_draw(void)
{
    read_pad();
    if (moving)
    {
        spin += SPIN_SPEED;
        camera_angle += CAMERA_SPEED;
        move_cubes();
    }
    jo_3d_camera_set_viewpoint(&camera, jo_fixed2int(jo_fixed_mult(jo_sin_angle(camera_angle), CAMERA_SWING)), 0, -CAMERA_DISTANCE);
    jo_3d_stereo_draw(draw_scene);
    jo_printf(1, 1, "*Stereoscopy*  glasses %s", glasses_names[glasses]);
    jo_printf(1, 23, "Eyes %2d  Screen %3d  %s  %s", eye_distance, screen_distance, color_names[colors],
              jo_3d_stereo_is_enabled() ? "on " : "off");
    jo_printf(1, 24, "%2d fps  %3d VDP1 commands ", jo_core_get_fps(), jo_vdp1_command_count());
    jo_printf(1, 25, "A:on/off B:colors X:glasses C:stop");
    jo_printf(1, 26, "<>:eyes  ^v:screen");
}

static void                 make_scene(void)
{
    int                     i;
    int                     spread;

    for (i = 0; i < CUBE_COUNT; ++i)
        place_cube(&cubes[i], CUBE_NEAREST + (CUBE_DEPTH * (i + 1)) / CUBE_COUNT);
    for (i = 0; i < STAR_COUNT; ++i)
    {
        stars[i].z = jo_random_seeded_range(&seed, STAR_NEAREST, STAR_NEAREST + STAR_DEPTH - 1);
        spread = stars[i].z / STAR_SPREAD;
        stars[i].x = jo_random_seeded_range(&seed, -spread, spread);
        stars[i].y = jo_random_seeded_range(&seed, -spread, spread);
    }
}

void                        jo_main(void)
{
    static const char       *names[TEXTURE_COUNT] = {"CRATE.TGA", "AMMO.TGA", "CHEST.TGA"};
    int                     i;

    jo_core_init(JO_COLOR_Black);
    jo_3d_camera_init(&camera);
    jo_3d_turn_quads_inside_out(cube_vertices, CUBE_FACES);
    for (i = 0; i < TEXTURE_COUNT; ++i)
    {
        meshes[i] = jo_3d_create_mesh_from_vertices(CUBE_FACES, cube_vertices);
        jo_3d_set_mesh_texture(meshes[i], jo_sprite_add_tga(JO_ROOT_DIR, names[i], JO_COLOR_Transparent));
        jo_3d_set_mesh_light(meshes[i], true);
    }
    star_sprite = jo_sprite_add_tga(JO_ROOT_DIR, "STAR.TGA", JO_COLOR_Black);
    make_scene();
    jo_3d_light(LIGHT_X, LIGHT_Y, LIGHT_Z);
    jo_3d_stereo_set_depth(eye_distance, screen_distance);
    if (!jo_3d_stereo_enable((jo_3d_stereo_colors)colors))
        jo_printf(1, 3, "Not enough VRAM for the stereoscopy");
    jo_core_add_callback(my_draw);
    jo_core_run();
}

/*
** END OF FILE
*/
