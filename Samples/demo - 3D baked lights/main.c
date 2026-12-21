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
** 3D baked lights: a hall of stone with 7 lamps whose light costs nothing while the demo runs. The demo has nothing of the
** hall in its code: the engine loads its level and draws it (jo/scene.h, jo/lamp.h)
**
** - The level (HALL.JOL): the models of the hall placed by its instances, their collision boxes, its lamps. Made by
**   tools/make_hall.py with the models (JOM files, their textures in them) from the TGA files of textures
**   (tools/make_textures.py)
** - The light of the lamps and the shadows of the pillars are computed when the models are made (the colors of the corners
**   of the polygons). The lamps that flicker, pulse or change color: the polygons they light draw their texture (16
**   colors) with a color lookup table of their own, and the engine adds the color of the lamp to the colors of these
**   tables at each frame (jo_3d_lamps_update()): a few hundred words written, whatever the number of polygons. No lamp
**   moves (its light is in the models)
** - The halos: a glow for each lamp and for its reflection in the floor, added to the image by the VDP2 through the
**   transparency layer (JO_3D_GLOW_LAYER: each one placed in the layer, the pillars drawn again in it as masks hide the
**   halos behind them pixel by pixel)
** - The reflection: the walls and the pillars drawn a second time through the plane of the floor, behind everything, then
**   the floor drawn over it one pixel out of two
** - The 2 CPUs: the pieces of the hall and their reflection are shared between the slave CPU and the master CPU from the
**   time each one waited for the other in the last frame
**
** Up / down: walk, left / right: turn, L / R: step aside, X / Y: look up / down, A: the lamps stop or go on,
** B: the reflection on / off, Z: the camera tours the hall (any move stops it), START: the measures of the frame (with
** JO_COMPILE_WITH_PROFILER_MODULE = 1 in the makefile)
*/

#include <jo/jo.h>

#define TITLE                   "3D BAKED LIGHTS"
#define LEVEL_FILE              "HALL.JOL"

/* Lengths in centimeters (CM: world units, CM_FIXED: Q16.16) */
#define UNITS_PER_METER         (40)
#define CM(X)                   ((X) * UNITS_PER_METER / 100)
#define CM_FIXED(X)             (CM(X) * JO_FIXED_1)

/* The camera */
#define EYE_HEIGHT              CM(170)
#define EYE_MARGIN              CM(40)
/* The near plane (see jo_3d_display_level()): nearer than the camera can come to a pillar or a wall */
#define NEAR_LEVEL              (4)
/* The speed of the camera with the pad for each tick of 1/60 s: about 5 meters per second (see jo_3d_free_camera) */
#define WALK_SPEED              CM_FIXED(8)
/* The tour: around the hall, up and down, looking toward its middle */
#define TOUR_RADIUS             CM(380)
#define TOUR_SPEED              JO_DEG_TO_ANGLE(0.4)
#define TOUR_LOW                CM(130)
#define TOUR_HIGH               CM(320)
#define TOUR_HEIGHT_SPEED       (3)
#define TOUR_TURN               JO_DEG_TO_ANGLE(25)
#define TOUR_PITCH              JO_DEG_TO_ANGLE(18)
#define TOUR_PITCH_SPEED        (2)
#define TOUR_PITCH_UP           JO_DEG_TO_ANGLE(6)

static jo_3d_free_camera        camera;
static bool                     touring = true;
static int                      tour_time = 0;
static int                      light_time = 0;
static bool                     lights_running = true;
static bool                     reflection = true;
static bool                     measures = false;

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
    if (!jo_is_pad1_available())
        return;
    if (jo_3d_free_camera_move_with_pad(&camera, JO_INPUT_PORT1_FIRST_DEVICE) && touring)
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
    if (jo_is_pad1_key_down(JO_KEY_START))
    {
        measures = !measures;
        jo_clear_screen();
        jo_printf(0, 0, TITLE);
    }
}

/*
** The frame
*/

static void                     print_state(void)
{
    if (!measures)
        return;
    jo_printf(0, 1, "%2d FPS LAMPS %s MIRROR %s", jo_core_get_fps(), lights_running ? "ON  " : "STOP", reflection ? "ON " : "OFF");
    jo_profile_print(0, 2);
}

static void                     frame(void)
{
    read_pad();
    if (lights_running)
        jo_3d_lamps_update(++light_time);
    if (touring)
        tour();
    jo_3d_scene_push_out(&camera.position, EYE_MARGIN);
    jo_3d_free_camera_look_at(&camera);
    jo_3d_scene_draw(light_time);
    // (the halos while the slave CPU still draws the hall)
    jo_3d_scene_draw_glows(&camera.position);
    jo_3d_scene_draw_end();
    print_state();
}

void                            jo_main(void)
{
    jo_core_init(JO_COLOR_Black);
    jo_3d_transparency_init(0, JO_NBG1_SCREEN);
    jo_3d_transparency_set_blend(JO_VDP2_BLEND_ADD, 0);
    jo_3d_glows_set_mode(JO_3D_GLOW_LAYER);
    jo_3d_glows_enable(true);
    jo_3d_scene_load(jo_level_load(LEVEL_FILE));
    jo_3d_lamps_update(0);
    jo_3d_free_camera_init(&camera, WALK_SPEED);
    // (the near plane at the projection distance / 16, 25 cm here: nearer than the camera can come to a pillar. At 50 cm,
    // the pillars next to the camera were cut by it in the middle of the screen: seen through, their polygons clipped at
    // each frame for a lot of CPU time)
    jo_3d_display_level(NEAR_LEVEL);
    camera.position.y = -jo_int2fixed(EYE_HEIGHT);
    jo_printf(0, 0, TITLE);
    jo_core_add_callback(frame);
    jo_core_run();
}

/*
** END OF FILE
*/
