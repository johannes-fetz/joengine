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
** Smooth camera (jo/smooth_camera.h): the 3D at 30, 20 or 15 images per second, a view that turns at each field of the screen
** (60 per second in NTSC, 50 in PAL)
**
** - The VDP1 draws the hall wider than the screen. At each VBLANK, the VDP2 shows another part of the same image: it slides
**   by the angle turned since the image was made. The next image of the 3D takes its place at the right spot
** - The 3D between jo_3d_smooth_camera_begin() and jo_3d_smooth_camera_end(): nothing else to change in a game
**
** A, the way the view turns:
** - 3D ONLY: with the images of the 3D, as in a usual game
** - SMOOTH: the view goes from an image to the next one, field by field. A small margin
** - DIRECT: the angle of the pad now, the time taken by the 3D is hidden too. A wide margin, more to draw
**
** Left / right: turn, up / down: walk, L / R: step aside, B: 30 / 20 / 15 images per second, Z: the view turns by itself,
** START: the text
*/

#include <jo/jo.h>

#define LEVEL_FILE                  "HALL.JOL"

/* Lengths in centimeters (CM: world units, CM_FIXED: Q16.16) */
#define UNITS_PER_METER             (40)
#define CM(X)                       ((X) * UNITS_PER_METER / 100)
#define CM_FIXED(X)                 (CM(X) * JO_FIXED_1)

#define EYE_HEIGHT                  CM(170)
#define EYE_MARGIN                  CM(40)

#define NEAR_LEVEL                  (4)
#define WALK_SPEED                  CM_FIXED(6)
#define VIEW_ANGLE                  (65)

/* The turn: angles with 8 bits of fraction, per field */
#define ANGLE_SHIFT                 (8)
#define ANGLE_ONE                   (1 << ANGLE_SHIFT)
#define TURN_ANGLE                  JO_DEG_TO_ANGLE(1.8)
#define TURN_SPEED                  ((int)TURN_ANGLE * ANGLE_ONE)
#define TURN_STEP                   (TURN_SPEED / 8)
#define TOUR_SPEED                  JO_DEG_TO_ANGLE(1.2)

/* Images of the 3D between the pad and the screen */
#define IMAGES_LATE                 (3)

#define FASTEST_3D                  (2)
#define SLOWEST_3D                  (4)

typedef enum
{
    VIEW_3D_ONLY,
    VIEW_SMOOTH,
    VIEW_DIRECT,
    VIEW_COUNT
}                                   view_mode;

static const char * const           view_names[VIEW_COUNT] = {"3D ONLY", "SMOOTH ", "DIRECT "};

static jo_3d_free_camera            camera;
static view_mode                    view = VIEW_SMOOTH;
static bool                         text = true;
static volatile bool                touring = true;

/* The turn (DIRECT: written by the VBLANK) */
static volatile unsigned int        yaw_steps = 0;
static int                          turn_speed = 0;
static jo_angle                     tour_angle = 0;

/** @brief The turn of a field */
static jo_angle                     turn_view(void)
{
    int                             wanted;

    if (touring)
    {
        tour_angle += TOUR_SPEED;
        wanted = jo_fixed_mult(jo_sin_angle(tour_angle), TURN_SPEED);
    }
    else
        wanted = jo_input_keys_axis(JO_INPUT_PORT1_FIRST_DEVICE, JO_KEY_RIGHT, JO_KEY_LEFT) * (TURN_SPEED / JO_INPUT_KEYS_AXIS_FULL);
    turn_speed += JO_CLAMP(wanted - turn_speed, -TURN_STEP, TURN_STEP);
    yaw_steps += turn_speed;
    return ((jo_angle)(yaw_steps >> ANGLE_SHIFT));
}

static void                         set_view(const view_mode wanted)
{
    const int                       framerate = jo_core_get_framerate();
    int                             margin = 0;

    if (wanted == VIEW_SMOOTH)
        margin = jo_3d_smooth_camera_get_margin(TURN_ANGLE, framerate - 1);
    else if (wanted == VIEW_DIRECT)
        margin = jo_3d_smooth_camera_get_margin(TURN_ANGLE, IMAGES_LATE * framerate);
    view = wanted;
    jo_3d_smooth_camera_set_input(wanted == VIEW_DIRECT ? turn_view : JO_NULL);
    jo_3d_smooth_camera_enable(margin);
}

static void                         read_pad(void)
{
    if (!jo_is_pad1_available())
        return;
    if (jo_is_pad1_key_down(JO_KEY_A))
        set_view(view == VIEW_DIRECT ? VIEW_3D_ONLY : view + 1);
    if (jo_is_pad1_key_down(JO_KEY_B))
    {
        jo_core_set_framerate(jo_core_get_framerate() == SLOWEST_3D ? FASTEST_3D : jo_core_get_framerate() + 1);
        set_view(view);
    }
    if (jo_is_pad1_key_down(JO_KEY_Z))
        touring = true;
    if (jo_is_pad1_key_pressed(JO_KEY_LEFT) || jo_is_pad1_key_pressed(JO_KEY_RIGHT))
        touring = false;
    if (jo_is_pad1_key_down(JO_KEY_START))
    {
        text = !text;
        jo_clear_screen();
    }
}

static void                         move_camera(void)
{
    int                             i;

    if (view != VIEW_DIRECT)
    {
        for (i = jo_core_get_framerate(); i > 0; --i)
            turn_view();
    }
    jo_3d_free_camera_set_angles(&camera, (jo_angle)(yaw_steps >> ANGLE_SHIFT), 0);
    jo_3d_free_camera_move(&camera, jo_input_keys_axis(JO_INPUT_PORT1_FIRST_DEVICE, JO_KEY_UP, JO_KEY_DOWN),
                           jo_input_keys_axis(JO_INPUT_PORT1_FIRST_DEVICE, JO_KEY_R, JO_KEY_L), 0, 0);
    jo_3d_scene_push_out(&camera.position, EYE_MARGIN);
}

static void                         print_state(void)
{
    if (!text)
        return;
    jo_printf(1, 1, "VIEW %s (A)", view_names[view]);
    jo_printf(1, 2, "3D %2d FPS  SCREEN %d FPS  (B) ", jo_core_get_fps(), jo_core_get_refresh_rate());
    jo_printf(1, 3, "LATE %d ", jo_core_get_late_frame_count());
}

static void                         frame(void)
{
    read_pad();
    move_camera();
    jo_3d_smooth_camera_begin(camera.yaw, camera.pitch);
    jo_3d_free_camera_look_at(&camera);
    jo_3d_scene_draw(0);
    jo_3d_scene_draw_end();
    jo_3d_smooth_camera_end();
    print_state();
}

void                                jo_main(void)
{
    jo_core_init(JO_COLOR_Black);
    jo_3d_perspective_angle(VIEW_ANGLE);
    jo_3d_scene_load(jo_level_load(LEVEL_FILE));
    jo_3d_scene_set_reflection(false);
    jo_3d_lamps_update(0);
    jo_3d_display_level(NEAR_LEVEL);
    jo_3d_free_camera_init(&camera, WALK_SPEED);
    camera.position.y = -jo_int2fixed(EYE_HEIGHT);
    // The hall covers the whole image: nothing to clear
    jo_3d_set_frame_clear(false);
    set_view(VIEW_SMOOTH);
    jo_core_add_callback(frame);
    jo_core_run();
}

/*
** END OF FILE
*/
