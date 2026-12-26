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
** 3D lights: a hall of stone lit by 7 warm and cold lights that move, pulse and flicker (jo/light.h), their
** halos (jo/glow.h), a polished marble floor that reflects the hall. The hall is a level (cd/HALL.JOL, made by
** tools/make_hall.py with its models, see Documentation/level_format.md) that the engine loads and draws (the scene of a
** level, jo/scene.h); the demo moves 3 of its lamps and the camera.
**
** - The lights: the lamps of the level (LGHT, none baked: the point lights of the engine on the meshes of the models, in
**   world coordinates: the colors of their corners are the light without the lamps). The hall is made of cells of 1 m: the
**   lamps light their corners, the polygons are never cut for a light that comes by (their texture stays where it is). The
**   pillars cast the shadows of all the lights (MBOX.occluder, jo_3d_scene_set_moving_shadows()). The lights are computed
**   while the slave CPU draws; the 3 lamps that move are computed in turns, one of them at each frame
** - The halos: a glow for each lamp and for its reflection in the floor, added to the image by the VDP2 through the
**   transparency layer (JO_3D_GLOW_LAYER: each one placed in the layer, the pillars drawn again in it as masks, INST.mask,
**   hide the halos behind them pixel by pixel)
** - The reflection: the walls and the pillars (INST.reflected) drawn a second time through the plane of the floor
**   (INST.mirror), behind everything, then the floor drawn over it one pixel out of two
** - The 2 CPUs: the pieces of the hall and their reflection are shared between the slave CPU and the master CPU from the
**   time each one waited for the other in the last frame
**
** The textures: the TGA files of textures/, made by tools/make_textures.py, with their smaller copies (the walls far away and
** the edges of the pillars seen from the side: much less VDP1 time)
**
** The light, C (jo_3d_point_lights_set_per_pixel(), its tables: cd/HALL.JPX, made by Compiler/COMMON/jo_pixel_light.py):
** - PER PIXEL: a light that multiplies the textures. A pixel holds the logarithms of its red and of its blue, the gouraud
**   shading adds the ones of the lamps, a palette of 1024 colors makes the color. Warm and cold lamps: no green nor purple one
** - GOURAUD: the light added to the textures, the usual way
** The lamps, their shadows and their light on the corners are the same in the 2 ways
**
** Up / down: walk, left / right: turn, L / R: step aside, X / Y: look up / down, A: the lights stop or move,
** B: the reflection on / off, C: the way the light is drawn, Z: the camera tours the hall (any move stops it), START: the text
*/

#include <jo/jo.h>

/* Lengths in centimeters (CM: world units, CM_FIXED: Q16.16) */
#define UNITS_PER_METER         (40)
#define CM(X)                   ((X) * UNITS_PER_METER / 100)
#define CM_FIXED(X)             (CM(X) * JO_FIXED_1)
/* The hall (tools/make_hall.py): its level, the distance of its pillars */
#define LEVEL_FILE              "HALL.JOL"
#define PIXEL_LIGHT_FILE        "HALL.JPX"
#define PILLAR_DISTANCE         CM(200)

/* The camera */
#define EYE_HEIGHT              CM(170)
#define EYE_MARGIN              CM(40)
/* The near plane (see jo_3d_display_level()): nearer than the camera can come to a pillar or a wall */
#define NEAR_LEVEL              (4)
/* The speed of the camera with the pad for each tick of 1/60 s: about 5 meters per second (see jo_3d_free_camera) */
#define WALK_SPEED              CM_FIXED(8)
#define METER_FRAMES            (30)
/* The tour: a circle around the boxes of the pillars and their eye margin (pushed out of them, the camera jumped) */
#define TOUR_RADIUS             CM(450)
#define TOUR_SPEED              JO_DEG_TO_ANGLE(0.4)
#define TOUR_LOW                CM(130)
#define TOUR_HIGH               CM(320)
#define TOUR_HEIGHT_SPEED       (3)
#define TOUR_TURN               JO_DEG_TO_ANGLE(25)
#define TOUR_PITCH              JO_DEG_TO_ANGLE(18)
#define TOUR_PITCH_SPEED        (2)
#define TOUR_PITCH_UP           JO_DEG_TO_ANGLE(6)

/* The lamps the demo moves: one of the 3 computed again at each frame (see jo_3d_point_lights_set_dynamic_turns()) */
#define MOVING_LAMP_TURNS       (3)
#define EMBER_HEIGHT            CM(180)
#define GOLD_HEIGHT             CM(60)
#define EMBER_RADIUS            CM(380)
#define EMBER_SPEED             JO_DEG_TO_ANGLE(1.2)
#define EMBER_BOB               CM(40)
#define EMBER_BOB_TURNS         (3)
#define BLUE_RADIUS             CM(130)
#define BLUE_SPEED              JO_DEG_TO_ANGLE(2.5)
#define BLUE_LOW                CM(80)
#define BLUE_HIGH               CM(480)
#define BLUE_CLIMB_SPEED        JO_DEG_TO_ANGLE(0.9)
#define GOLD_REACH_X            CM(350)
#define GOLD_REACH_Z            CM(100)
#define GOLD_SPEED_X            JO_DEG_TO_ANGLE(0.8)
#define GOLD_SPEED_Z            JO_DEG_TO_ANGLE(1.9)

/* The lamps of the level (LGHT), in the order of tools/make_hall.py */
typedef enum
{
    LAMP_TORCH_WEST = 0,
    LAMP_TORCH_EAST,
    LAMP_EMBER,
    LAMP_BLUE,
    LAMP_GOLD,
    LAMP_COLD,
    LAMP_WHITE,
    LAMP_COUNT
}                               lamp_id;

static jo_3d_free_camera        camera;
static bool                     touring = true;
static int                      tour_time = 0;
static int                      light_time = 0;
static bool                     lights_running = true;
static bool                     reflection = true;
static bool                     per_pixel = true;
static bool                     text = true;
static jo_time_meter            meter_master;

/*
** The lamps
*/

static void                     move_lamp(const lamp_id id, const jo_fixed x, const jo_fixed y, const jo_fixed z)
{
    jo_pos3D_fixed              position;

    position.x = x;
    position.y = y;
    position.z = z;
    jo_3d_lamp_set_position(id, &position);
}

/** @brief The lamps at a time: what they do (the engine), the ones that fly around */
static void                     animate_lamps(const int t)
{
    jo_angle                    a;

    jo_3d_lamps_update(t);
    a = (jo_angle)(t * EMBER_SPEED);
    move_lamp(LAMP_EMBER, jo_sin_angle(a) * EMBER_RADIUS, -jo_int2fixed(EMBER_HEIGHT) + jo_sin_angle((jo_angle)(a * EMBER_BOB_TURNS)) * EMBER_BOB,
              jo_cos_angle(a) * EMBER_RADIUS);
    a = (jo_angle)(-t * BLUE_SPEED);
    move_lamp(LAMP_BLUE, -jo_int2fixed(PILLAR_DISTANCE) + jo_sin_angle(a) * BLUE_RADIUS,
              -jo_int2fixed(BLUE_LOW) - JO_DIV_BY_2((jo_sin_angle((jo_angle)(t * BLUE_CLIMB_SPEED)) + JO_FIXED_1) * (BLUE_HIGH - BLUE_LOW)),
              -jo_int2fixed(PILLAR_DISTANCE) + jo_cos_angle(a) * BLUE_RADIUS);
    move_lamp(LAMP_GOLD, jo_sin_angle((jo_angle)(t * GOLD_SPEED_X)) * GOLD_REACH_X, -jo_int2fixed(GOLD_HEIGHT),
              jo_sin_angle((jo_angle)(t * GOLD_SPEED_Z)) * GOLD_REACH_Z);
}

/*
** The camera
*/

static void                     tour(void)
{
    jo_angle                    a;

    a = (jo_angle)(tour_time * TOUR_SPEED);
    camera.position.x = jo_sin_angle(a) * TOUR_RADIUS;
    camera.position.z = jo_cos_angle(a) * TOUR_RADIUS;
    camera.position.y = -jo_int2fixed(TOUR_LOW) - JO_DIV_BY_2((jo_sin_angle((jo_angle)(a * TOUR_HEIGHT_SPEED)) + JO_FIXED_1) * (TOUR_HIGH - TOUR_LOW));
    jo_3d_free_camera_set_angles(&camera, (jo_angle)(a + JO_DEG_TO_ANGLE(180) + TOUR_TURN),
                                 (jo_angle)(TOUR_PITCH_UP + jo_fixed2int(jo_sin_angle((jo_angle)(a * TOUR_PITCH_SPEED)) * TOUR_PITCH)));
    ++tour_time;
}

static void                     read_pad(void)
{
    bool                        moved;

    if (!jo_is_pad1_available())
        return;
    moved = jo_3d_free_camera_move_with_pad(&camera, JO_INPUT_PORT1_FIRST_DEVICE);
    if (moved && touring)
    {
        touring = false;
        camera.position.y = -jo_int2fixed(EYE_HEIGHT);
    }
    if (jo_is_pad1_key_down(JO_KEY_Z))
        touring = true;
    if (jo_is_pad1_key_down(JO_KEY_A))
        lights_running = !lights_running;
    if (jo_is_pad1_key_down(JO_KEY_B))
    {
        reflection = !reflection;
        jo_3d_scene_set_reflection(reflection);
    }
    if (jo_is_pad1_key_down(JO_KEY_C))
    {
        per_pixel = !per_pixel;
        jo_3d_point_lights_set_per_pixel(per_pixel);
    }
    if (jo_is_pad1_key_down(JO_KEY_START))
    {
        text = !text;
        jo_clear_screen();
    }
}

static void                     place_camera(void)
{
    if (touring)
        tour();
    jo_3d_scene_push_out(&camera.position, EYE_MARGIN);
    jo_3d_free_camera_look_at(&camera);
}

/*
** The frame
*/

static void                     print_state(void)
{
    if (!text)
        return;
    jo_printf(0, 0, "%s (C)", per_pixel ? "PER PIXEL" : "GOURAUD  ");
    jo_printf(0, 1, "%2d FPS  CPU %.2k MS  LATE %d  ", jo_core_get_fps(), meter_master.average, jo_core_get_late_frame_count());
}

static void                     frame(void)
{
    read_pad();
    jo_time_meter_begin(&meter_master);
    if (lights_running)
    {
        ++light_time;
        animate_lamps(light_time);
    }
    else if (light_time == 0)
        animate_lamps(0);
    place_camera();
    jo_3d_scene_draw(light_time);
    // (the halos while the slave CPU still draws the hall)
    jo_3d_scene_draw_glows(&camera.position);
    jo_3d_scene_draw_end();
    jo_time_meter_end(&meter_master, METER_FRAMES);
    print_state();
}

void                            jo_main(void)
{
    jo_core_init(JO_COLOR_Black);
    jo_3d_transparency_init(0, JO_NBG1_SCREEN);
    jo_3d_transparency_set_blend(JO_VDP2_BLEND_ADD, 0);
    jo_3d_glows_set_mode(JO_3D_GLOW_LAYER);
    jo_3d_glows_enable(true);
    jo_3d_set_uniform_gouraud_skipped(false);
    jo_3d_scene_load(jo_level_load(LEVEL_FILE));
    per_pixel = jo_3d_point_lights_load_per_pixel(PIXEL_LIGHT_FILE);
    jo_3d_point_lights_set_per_pixel(per_pixel);
    jo_3d_scene_set_light_detail(false);
    jo_3d_point_lights_set_dynamic_turns(MOVING_LAMP_TURNS);
    jo_3d_scene_set_moving_shadows(true);
    jo_3d_free_camera_init(&camera, WALK_SPEED);
    // (the near plane at the projection distance / 16, 25 cm here: nearer than the camera can come to a pillar. At 50 cm,
    // the pillars next to the camera were cut by it in the middle of the screen: seen through, their polygons clipped at
    // each frame for a lot of CPU time)
    jo_3d_display_level(NEAR_LEVEL);
    camera.position.y = -jo_int2fixed(EYE_HEIGHT);
    jo_core_add_callback(frame);
    jo_core_run();
}

/*
** END OF FILE
*/
