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
** Bump mapping: a block of stones lit by a light that turns around it. The relief of each pixel is lit by its colors:
** each face has a bank of 64 colors, the engine writes them from the light (jo_bump_mesh_light()), the VDP1 draws the
** texture as it is. The material is made from 2 images (textures/):
**
**     python3 ../../Compiler/COMMON/jo_bump.py textures/STONE_color.png textures/STONE_height.png cd/STONE.JBM
**
** A: the relief on / off, B: the light stops / turns
*/

#include <jo/jo.h>

#define CUBE_SIZE           (48)
#define CUBE_FACES          (6)
#define LIGHT_SPEED         (JO_DEG_TO_ANGLE(1.5))
#define LIGHT_SWING         (JO_FLOAT_TO_FIXED(0.9))
#define LIGHT_UP            (JO_FLOAT_TO_FIXED(0.35))
#define LIGHT_FORWARD       (JO_FLOAT_TO_FIXED(0.7))
#define CUBE_SPEED_X        (JO_DEG_TO_ANGLE(0.35))
#define CUBE_SPEED_Y        (JO_DEG_TO_ANGLE(0.6))
#define LIGHT_DISTANCE      (90)
#define AMBIENT             (88)
#define DIFFUSE             (255)
#define SPECULAR            (96)
#define SHININESS           (4)

static jo_camera            camera;
static jo_vertice           cube_vertices[] = JO_3D_CUBE_VERTICES(CUBE_SIZE);
static jo_3d_mesh           *cube;
static jo_bump_material     stone;
static jo_bump_material     stone_flat;
static jo_bump_mesh         bump;
static jo_angle             light_angle = 0;
static bool                 light_turns = true;
static jo_angle             cube_x = 0;
static jo_angle             cube_y = 0;
static int                  light_sprite;
static jo_vector_fixed      light_direction;

static void                 set_light(void)
{
    jo_fixed                s;
    jo_fixed                c;

    // toward the light: in front of the cube, from left to right and from above to below, like a torch moved in front of it
    jo_sincos_angle(light_angle, &s, &c);
    light_direction.x = jo_fixed_mult(s, LIGHT_SWING);
    light_direction.y = -jo_fixed_mult(c, LIGHT_UP);
    light_direction.z = -LIGHT_FORWARD;
    jo_vector_fixed_normalize(&light_direction, &light_direction);
    jo_3d_light_fixed(light_direction.x, light_direction.y, light_direction.z);
}

static void                 draw_light(void)
{
    jo_3d_draw_billboard(light_sprite, jo_fixed2int(light_direction.x * LIGHT_DISTANCE),
                         jo_fixed2int(light_direction.y * LIGHT_DISTANCE), jo_fixed2int(light_direction.z * LIGHT_DISTANCE));
}

static void                 my_draw(void)
{
    if (jo_is_pad1_key_down(JO_KEY_A))
        bump.material = bump.material == &stone ? &stone_flat : &stone;
    if (jo_is_pad1_key_down(JO_KEY_B))
        light_turns = !light_turns;
    jo_printf(12, 1, "*Bump mapping*");
    jo_printf(1, 26, "A: relief %s  B: light %s  ", bump.material == &stone ? "on " : "off", light_turns ? "turns" : "stops");
    jo_3d_camera_look_at(&camera);
    set_light();
    jo_3d_push_matrix();
    {
        jo_3d_rotate_matrix_angle_x(cube_x);
        jo_3d_rotate_matrix_angle_y(cube_y);
        jo_bump_mesh_light(&bump);
        jo_3d_mesh_draw(cube);
    }
    jo_3d_pop_matrix();
    draw_light();
    cube_x += 2 * CUBE_SPEED_X;
    cube_y += 2 * CUBE_SPEED_Y;
    if (light_turns)
        light_angle += LIGHT_SPEED;
}

void                        jo_main(void)
{
    jo_core_init(JO_COLOR_RGB(12, 14, 22));
    jo_3d_camera_init(&camera);
    jo_3d_turn_quads_inside_out(cube_vertices, CUBE_FACES);
    cube = jo_3d_create_mesh_from_vertices(CUBE_FACES, cube_vertices);
    if (!jo_bump_load(&stone, JO_ROOT_DIR, "STONE.JBM") || cube == JO_NULL || !jo_bump_mesh_create(&bump, cube, &stone))
    {
        jo_printf(1, 1, "STONE.JBM not loaded");
        return;
    }
    // The stone joints span most of the screen. Load the tiles before the first rotation.
    if (!jo_3d_set_texture_subdivision(stone.sprite_id))
    {
        jo_printf(1, 1, "Stone tiles not loaded");
        return;
    }
    jo_3d_set_texture_subdivision_error(stone.sprite_id, 1);
    jo_bump_material_flatten(&stone_flat, &stone);
    jo_bump_set_light(AMBIENT, DIFFUSE, SPECULAR, SHININESS);
    light_sprite = jo_sprite_add_tga(JO_ROOT_DIR, "LIGHT.TGA", JO_COLOR_Black);
    jo_core_add_callback(my_draw);
    jo_core_run();
}

/*
** END OF FILE
*/
