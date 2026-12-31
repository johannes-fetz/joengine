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
** Environment mapping: a liquid metal reflects the sky and the floor of marble around it. It turns from a shape into another
** one and a wave runs on it: the reflection flows with the surface.
**
** - jo_3d_set_mesh_environment(): each polygon shows the part of the picture of a mirror ball (cd/CHROME.TGA...) that its
**   normal reflects. The material is only the picture: gold costs the same as chrome
** - jo_3d_set_mesh_environment_smooth(): the colors of the picture at the points, no facets but less detail
** - jo_3d_mix_mesh_shapes(): the shapes of cd/LIQUID.JOM (models/make_liquid.py) mixed at each frame, the normals too
**
** A: next shape, B: wave, C: next material, X: smooth on / off, START: demonstration on / off, D-pad: turn, L / R: zoom
*/

#include <jo/jo.h>

#define ENVIRONMENT_TILES   (12)
#define SHAPE_COUNT         (3)
#define WAVE_SHAPES         (2)
#define MATERIAL_COUNT      (4)
#define MIXED_COUNT         (2 + WAVE_SHAPES)
#define CHANGE_TICKS        (100)
#define CHANGE_SWING        (JO_ANGLE_TURN + JO_ANGLE_TURN / 4)
#define WAVE_TICKS          (180)
#define WAVE_SPEED          (JO_DEG_TO_ANGLE(7))
#define DEMO_TICKS          (360)
#define DEMO_WAVE_TICK      (200)
#define SWAY_SPEED          (JO_DEG_TO_ANGLE(0.6))
#define SWAY                (JO_DEG_TO_ANGLE(35))
#define TURN_SPEED          (JO_DEG_TO_ANGLE(1.5))
#define ZOOM_SPEED          (2)
#define START_DISTANCE      (165)
#define MIN_DISTANCE        (120)
#define MAX_DISTANCE        (400)
#define BACK_HEIGHT         (256)

static const char           *shape_names[SHAPE_COUNT] = {"ball", "star", "vase"};
static const char           *wave_names[WAVE_SHAPES] = {"wave0", "wave1"};
static const char           *material_files[MATERIAL_COUNT] = {"CHROME.TGA", "GOLD.TGA", "COPPER.TGA", "GLASS.TGA"};
static const char           *material_names[MATERIAL_COUNT] = {"chrome", "gold  ", "copper", "glass "};
static jo_3d_mesh_shape     *shapes[SHAPE_COUNT];
static jo_3d_mesh_shape     *waves[WAVE_SHAPES];
static int                  materials[MATERIAL_COUNT];
static jo_3d_mesh           *liquid;
static jo_camera            camera;
static int                  distance = START_DISTANCE;
static jo_angle             turn_x = 0;
static jo_angle             turn_y = 0;
static jo_angle             sway = 0;
static jo_angle             wave_phase = 0;
static int                  shape = 0;
static int                  last_shape = 0;
static int                  material = 0;
static int                  change_time = CHANGE_TICKS;
static int                  wave_time = WAVE_TICKS;
static int                  demo_time = 0;
static bool                 smooth = false;
static bool                 demo = true;

static void                 next_shape(void)
{
    if (change_time < CHANGE_TICKS)
        return;
    last_shape = shape;
    shape = (shape + 1) % SHAPE_COUNT;
    change_time = 0;
}

static void                 start_wave(void)
{
    wave_time = 0;
    wave_phase = 0;
}

static bool                 set_material(const int index)
{
    jo_3d_set_mesh_environment_smooth(liquid, false);
    if (!jo_3d_set_mesh_environment(liquid, materials[index], ENVIRONMENT_TILES) || !jo_3d_set_mesh_all_polygons_environment(liquid))
        return (false);
    if (smooth)
        smooth = jo_3d_set_mesh_environment_smooth(liquid, true);
    material = index;
    return (true);
}

static void                 read_pad(const int ticks)
{
    if (jo_is_pad1_key_down(JO_KEY_A))
        next_shape();
    if (jo_is_pad1_key_down(JO_KEY_B))
        start_wave();
    if (jo_is_pad1_key_down(JO_KEY_C))
        set_material((material + 1) % MATERIAL_COUNT);
    if (jo_is_pad1_key_down(JO_KEY_X))
        smooth = jo_3d_set_mesh_environment_smooth(liquid, !smooth) && !smooth;
    if (jo_is_pad1_key_down(JO_KEY_START))
        demo = !demo;
    if (jo_is_pad1_key_pressed(JO_KEY_LEFT))
        turn_y -= ticks * TURN_SPEED;
    if (jo_is_pad1_key_pressed(JO_KEY_RIGHT))
        turn_y += ticks * TURN_SPEED;
    if (jo_is_pad1_key_pressed(JO_KEY_UP))
        turn_x += ticks * TURN_SPEED;
    if (jo_is_pad1_key_pressed(JO_KEY_DOWN))
        turn_x -= ticks * TURN_SPEED;
    if (jo_is_pad1_key_pressed(JO_KEY_L))
        distance = JO_MIN(distance + ticks * ZOOM_SPEED, MAX_DISTANCE);
    if (jo_is_pad1_key_pressed(JO_KEY_R))
        distance = JO_MAX(distance - ticks * ZOOM_SPEED, MIN_DISTANCE);
}

static void                 play_demo(const int ticks)
{
    const int               before = demo_time;

    demo_time += ticks;
    sway += ticks * SWAY_SPEED;
    if (before < DEMO_WAVE_TICK && demo_time >= DEMO_WAVE_TICK)
        start_wave();
    if (demo_time < DEMO_TICKS)
        return;
    demo_time = 0;
    next_shape();
}

/* What is left of a movement, 1 to 0, slower and slower */
static jo_fixed             fading(const int time, const int length)
{
    const jo_fixed          left = JO_FIXED_1 - jo_int_div(JO_INT_TO_FIXED(time), length);

    return (jo_fixed_mult(jo_fixed_mult(left, left), left));
}

/* The new shape goes too far then comes back, like a drop. The wave: 2 shapes a quarter of a turn apart */
static void                 move_liquid(const int ticks)
{
    const jo_3d_mesh_shape  *mixed[MIXED_COUNT] = {shapes[last_shape], shapes[shape], waves[0], waves[1]};
    jo_fixed                weights[MIXED_COUNT] = {0, JO_FIXED_1, 0, 0};
    jo_fixed                height;

    if (change_time == CHANGE_TICKS && wave_time == WAVE_TICKS)
        return;
    change_time = JO_MIN(change_time + ticks, CHANGE_TICKS);
    wave_time = JO_MIN(wave_time + ticks, WAVE_TICKS);
    wave_phase += ticks * WAVE_SPEED;
    if (change_time < CHANGE_TICKS)
    {
        weights[0] = jo_fixed_mult(fading(change_time, CHANGE_TICKS), jo_cos_angle((jo_angle)jo_int_div(CHANGE_SWING * change_time, CHANGE_TICKS)));
        weights[1] = JO_FIXED_1 - weights[0];
    }
    if (wave_time < WAVE_TICKS)
    {
        height = fading(wave_time, WAVE_TICKS);
        weights[2] = jo_fixed_mult(height, jo_cos_angle(wave_phase));
        weights[3] = jo_fixed_mult(height, jo_sin_angle(wave_phase));
    }
    jo_3d_mix_mesh_shapes(liquid, mixed, weights, JO_COUNT_OF(mixed));
}

static void                 my_draw(void)
{
    const int               ticks = jo_core_get_frame_ticks();

    read_pad(ticks);
    if (demo)
        play_demo(ticks);
    move_liquid(ticks);
    jo_3d_camera_set_viewpoint(&camera, 0, 0, -distance);
    jo_3d_camera_look_at(&camera);
    jo_3d_push_matrix();
    {
        jo_3d_rotate_matrix_angle_x(turn_x);
        jo_3d_rotate_matrix_angle_y((jo_angle)(turn_y + jo_fixed2int(SWAY * jo_sin_angle(sway))));
        jo_3d_mesh_draw(liquid);
    }
    jo_3d_pop_matrix();
    jo_printf(9, 1, "*Environment mapping*");
    jo_printf(1, 25, "A: shape  B: wave  C: %s", material_names[material]);
    jo_printf(1, 26, "X: smooth %s  START: demo %s", smooth ? "on " : "off", demo ? "on " : "off");
}

static bool                 load_liquid(void)
{
    jo_3d_model             *model;
    int                     i;

    model = jo_3d_load_model("LIQUID.JOM");
    if (model == JO_NULL)
        return (false);
    liquid = model->mesh;
    for (i = 0; i < SHAPE_COUNT; ++i)
        if ((shapes[i] = jo_3d_model_create_shape(model, jo_3d_model_find_morph(model, shape_names[i]), 0)) == JO_NULL)
            return (false);
    for (i = 0; i < WAVE_SHAPES; ++i)
        if ((waves[i] = jo_3d_model_create_shape(model, jo_3d_model_find_morph(model, wave_names[i]), 0)) == JO_NULL || !jo_3d_make_mesh_shape_difference(waves[i], shapes[0]))
            return (false);
    for (i = 0; i < MATERIAL_COUNT; ++i)
        if ((materials[i] = jo_sprite_add_tga(JO_ROOT_DIR, material_files[i], JO_COLOR_Transparent)) < 0)
            return (false);
    return (set_material(0));
}

void                        jo_main(void)
{
    jo_core_init(JO_COLOR_Black);
    jo_3d_camera_init(&camera);
    jo_set_background_tga(JO_ROOT_DIR, "BACK.TGA", JO_COLOR_Transparent);
    jo_vdp2_move_nbg1(0, JO_DIV_BY_2(BACK_HEIGHT - JO_TV_HEIGHT));
    if (load_liquid())
        jo_core_add_callback(my_draw);
    else
        jo_printf(1, 1, "LIQUID.JOM or a picture not loaded");
    jo_core_run();
}

/*
** END OF FILE
*/
