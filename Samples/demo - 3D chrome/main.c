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
** Chrome: a torus of polished metal reflects the sky, the sun, the floor of marble and a red and a green cube that turn
** around the scene. The environment map (jo_3d_set_mesh_environment()) is the image of a mirror ball (cd/BALL.TGA, 12 x 12
** tiles); the torus also reflects the cubes in real time (jo_3d_set_mesh_environment_live(), the render to image, the
** cubes behind the camera too), and its reflection can be smooth (jo_3d_set_mesh_environment_smooth(): no facets). The
** ball and the background are made from the same world (textures/).
**
** A: smooth on / off, B: live reflection on / off, C: motion on / off
*/

#include <jo/jo.h>

#define BALL_TILES          (12)
#define TORUS_RADIUS        (44)
#define TORUS_TUBE          (17)
#define TORUS_SEGMENTS      (24)
#define TORUS_SIDES         (12)
#define CUBE_SIZE           (22)
#define CUBE_FACES          (6)
#define CUBE_COUNT          (2)
#define CUBE_ORBIT          (215)
#define TORUS_SPEED_X       (JO_DEG_TO_ANGLE(0.7))
#define TORUS_SPEED_Y       (JO_DEG_TO_ANGLE(0.45))
#define CUBE_SPEED          (JO_DEG_TO_ANGLE(0.4))
#define IMAGE_WIDTH         (128)
#define IMAGE_HEIGHT        (128)

static const char           *cube_files[CUBE_COUNT] = {"RED.TGA", "GREEN.TGA"};
static const short          cube_heights[CUBE_COUNT] = {-15, 20};
static jo_vertice           cube_vertices[] = JO_3D_CUBE_VERTICES(CUBE_SIZE);
static jo_3d_mesh           *torus;
static jo_3d_mesh           *cubes[CUBE_COUNT];
static jo_camera            camera;
static jo_angle             torus_x = 0;
static jo_angle             torus_y = 0;
static jo_angle             cube_orbit = 0;
static bool                 smooth = false;
static bool                 live = true;
static bool                 moving = true;

/* The cubes: drawn on the screen, and in the reflection of the torus */
static void                 draw_cubes(void)
{
    int                     i;

    for (i = 0; i < CUBE_COUNT; ++i)
    {
        const jo_angle      a = (jo_angle)(cube_orbit + (JO_ANGLE_TURN * i) / CUBE_COUNT);

        jo_3d_push_matrix();
        {
            jo_3d_translate_matrix_fixed(CUBE_ORBIT * jo_cos_angle(a), JO_INT_TO_FIXED(cube_heights[i]), CUBE_ORBIT * jo_sin_angle(a));
            jo_3d_rotate_matrix_angle_y((jo_angle)(a * 2));
            jo_3d_rotate_matrix_angle_x((jo_angle)(cube_orbit * (i + 1)));
            jo_3d_mesh_draw(cubes[i]);
        }
        jo_3d_pop_matrix();
    }
}

static void                 draw_reflected(void)
{
    jo_3d_camera_look_at(&camera);
    draw_cubes();
}

static void                 read_pad(void)
{
    if (jo_is_pad1_key_down(JO_KEY_A))
    {
        smooth = !smooth;
        jo_3d_set_mesh_environment_smooth(torus, smooth);
    }
    if (jo_is_pad1_key_down(JO_KEY_B))
        live = jo_3d_set_mesh_environment_live(torus, !live) ? !live : live;
    if (jo_is_pad1_key_down(JO_KEY_C))
        moving = !moving;
}

static void                 my_draw(void)
{
    read_pad();
    if (moving)
    {
        torus_x += 2 * TORUS_SPEED_X;
        torus_y += 2 * TORUS_SPEED_Y;
        cube_orbit += 2 * CUBE_SPEED;
    }
    jo_printf(1, 1, "*Chrome*  environment mapping");
    jo_printf(1, 24, "%2d fps", jo_core_get_fps());
    jo_printf(1, 25, "A: smooth %s  B: live %s ", smooth ? "on " : "off", live ? "on " : "off");
    jo_printf(1, 26, "C: motion");
    jo_3d_camera_look_at(&camera);
    jo_3d_push_matrix();
    {
        jo_3d_rotate_matrix_angle_x(torus_x);
        jo_3d_rotate_matrix_angle_y(torus_y);
        jo_3d_mesh_draw(torus);
    }
    jo_3d_pop_matrix();
    draw_cubes();
    if (live)
        jo_3d_draw_environment_reflection(torus, draw_reflected);
}

void                        jo_main(void)
{
    int                     ball;
    int                     i;

    jo_core_init(JO_COLOR_Black);
    jo_3d_camera_init(&camera);
    jo_set_background_tga(JO_ROOT_DIR, "SKY.TGA", JO_COLOR_Transparent);
    ball = jo_sprite_add_tga(JO_ROOT_DIR, "BALL.TGA", JO_COLOR_Transparent);
    torus = jo_3d_create_torus(TORUS_RADIUS, TORUS_TUBE, TORUS_SEGMENTS, TORUS_SIDES);
    if (torus == JO_NULL || !jo_3d_set_mesh_environment(torus, ball, BALL_TILES) ||
        !jo_3d_set_mesh_all_polygons_environment(torus))
        torus = JO_NULL;
    jo_3d_turn_quads_inside_out(cube_vertices, CUBE_FACES);
    for (i = 0; i < CUBE_COUNT; ++i)
    {
        cubes[i] = jo_3d_create_mesh_from_vertices(CUBE_FACES, cube_vertices);
        jo_3d_set_mesh_texture(cubes[i], jo_sprite_add_tga(JO_ROOT_DIR, cube_files[i], JO_COLOR_Transparent));
    }
    if (ball < 0 || torus == JO_NULL)
    {
        jo_printf(1, 1, "BALL.TGA not loaded");
        return;
    }
    live = jo_3d_render_to_image_init(IMAGE_WIDTH, IMAGE_HEIGHT) && jo_3d_set_mesh_environment_live(torus, true);
    jo_core_add_callback(my_draw);
    jo_core_run();
}

/*
** END OF FILE
*/
