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
** The water of the engine (jo/water.h): a sea with waves around the camera, crates that fall in it and float on the
** waves (jo_water_float()). The camera turns around them (pad: left and right to turn, up and down to go up and down,
** A: drop the crates again, B: another look of the water, C: another swell).
*/

#include <jo/jo.h>

/** @brief The crates: half their side, how much they sink in the water (units: 1/16 m) */
# define CRATE_COUNT        (3)
# define CRATE_HALF         (12)
# define CRATE_SINK         (9)
/** @brief Depth bias of the crates: drawn over the water around them (the part under the surface is not hidden) */
# define CRATE_BIAS         (-48)
/* The camera around the crates: its distance, its height over the water, how it turns (at each frame on its own, for each tick of 1/60 s with
   the pad) */
# define CAMERA_DISTANCE     (220)
# define CAMERA_HEIGHT       (60)
# define CAMERA_HEIGHT_MIN   (16)
# define CAMERA_HEIGHT_MAX   (200)
# define CAMERA_START_ANGLE  JO_DEG_TO_ANGLE(180)
# define CAMERA_AUTO_TURN    (20)
# define CAMERA_TURN_SPEED   (100)

static jo_3d_orbit_camera   cam;
static jo_water             *sea;
static jo_3d_quad           crate[6];
static jo_water_floating    crates[CRATE_COUNT];
static jo_angle             crate_heading[CRATE_COUNT];
static int                  look = JO_WATER_LOOK_TROPICAL_TEAL;
static int                  swell = JO_WATER_SWELL_CHOPPY;

/** @brief The crate: a cube (see JO_3D_CUBE_VERTICES(): its 6 faces, the 5th one on top, y down), its textures
 *  (cd/CRATE.TGA, CRATETOP.TGA: tools/make_crate.py), the top in the sun
 *  @return false if a texture is missing */
static bool                 create_crate(void)
{
    static jo_vertice       vertices[] = JO_3D_CUBE_VERTICES(CRATE_HALF);
    int                     side;
    int                     top;
    int                     k;

    if ((side = jo_sprite_add_tga(JO_ROOT_DIR, "CRATE.TGA", JO_COLOR_Transparent)) < 0 ||
        (top = jo_sprite_add_tga(JO_ROOT_DIR, "CRATETOP.TGA", JO_COLOR_Transparent)) < 0)
        return (false);
    jo_3d_create_cube(crate, vertices);
    for (JO_ZERO(k); k < 6; ++k)
        jo_3d_set_texture(&crate[k], k == 4 ? top : side);
    return (true);
}

/** @brief Drop the crates from above the water around the middle */
static void                 drop_crates(void)
{
    int                     k;

    for (JO_ZERO(k); k < CRATE_COUNT; ++k)
    {
        jo_water_floating_init(&crates[k], (k - 1) * 48, (k & 1) * 40, 60 + k * 30, CRATE_HALF, CRATE_SINK);
        crate_heading[k] = (jo_angle)(k * 12000);
    }
}

/** @brief Draw the crates (the master CPU, while the slave CPU draws the water near the camera) */
static void                 draw_crates(void)
{
    int                     k;

    jo_3d_set_depth_bias(CRATE_BIAS);
    for (JO_ZERO(k); k < CRATE_COUNT; ++k)
    {
        jo_3d_push_matrix();
        {
            jo_3d_translate_matrix_fixed(jo_int2fixed(crates[k].x), -crates[k].y, jo_int2fixed(crates[k].z));
            jo_3d_rotate_matrix_angle_x(crates[k].tilt_x);
            jo_3d_rotate_matrix_angle_z(crates[k].tilt_z);
            jo_3d_rotate_matrix_angle_y(crate_heading[k]);
            jo_3d_draw_array(crate, 6);
        }
        jo_3d_pop_matrix();
    }
    jo_3d_set_depth_bias(0);
}

/** @brief A new look or a new swell (the pad) */
static void                 change_water(void)
{
    jo_water_config         config;
    jo_water_wave           waves[JO_WATER_MAX_WAVES];

    config = *jo_water_get_config(sea);
    jo_water_config_look(&config, (jo_water_look_kind)look);
    jo_water_set_look(sea, &config);
    jo_water_set_waves(sea, waves, jo_water_swell(waves, (jo_water_swell_kind)swell));
}

static void                 my_draw(void)
{
    jo_pos3D_fixed          eye;
    int                     k;

    // The pad
    jo_3d_orbit_camera_move(&cam, jo_input_keys_axis(JO_INPUT_PORT1_FIRST_DEVICE, JO_KEY_RIGHT, JO_KEY_LEFT), 0,
                            jo_input_keys_axis(JO_INPUT_PORT1_FIRST_DEVICE, JO_KEY_UP, JO_KEY_DOWN));
    if (jo_is_pad1_key_down(JO_KEY_A))
        drop_crates();
    if (jo_is_pad1_key_down(JO_KEY_B))
    {
        look = (look + 1) % JO_WATER_LOOK_COUNT;
        change_water();
    }
    if (jo_is_pad1_key_down(JO_KEY_C))
    {
        swell = (swell + 1) % JO_WATER_SWELL_COUNT;
        change_water();
    }
    // The camera: around the crates, looking at them
    cam.yaw += CAMERA_AUTO_TURN;
    jo_3d_orbit_camera_get_position(&cam, &eye);
    // The waves at the time of the frame, the crates on them, then the water and the crates drawn
    jo_water_update(sea, (int)jo_core_get_vblank_count(), jo_fixed2int(eye.x), jo_fixed2int(eye.y), jo_fixed2int(eye.z), cam.yaw);
    for (JO_ZERO(k); k < CRATE_COUNT; ++k)
        jo_water_float(sea, &crates[k]);
    jo_3d_orbit_camera_look_at(&cam);
    jo_water_draw_with(sea, draw_crates, JO_NULL);
    jo_printf(1, 1, "Water: arrows, A drop, B look, C swell");
}

void                        jo_main(void)
{
    jo_water_config         config;

    // (the sky: the color of the back screen, behind the water)
    jo_core_init(JO_COLOR_RGB(120, 180, 236));
    jo_3d_orbit_camera_init(&cam, jo_int2fixed(CAMERA_DISTANCE), jo_int2fixed(CAMERA_HEIGHT));
    cam.height_min = jo_int2fixed(CAMERA_HEIGHT_MIN);
    cam.height_max = jo_int2fixed(CAMERA_HEIGHT_MAX);
    cam.rise_speed = JO_FIXED_1_DIV_2;
    cam.turn_speed = CAMERA_TURN_SPEED;
    cam.yaw = CAMERA_START_ANGLE;
    // The water: the default configuration, a look (see jo_water_config_look())
    jo_water_default_config(&config);
    jo_water_config_look(&config, (jo_water_look_kind)look);
    if ((sea = jo_water_create(&config)) == JO_NULL)
        return;
    if (!create_crate())
        return;
    drop_crates();
    jo_core_add_callback(my_draw);
    jo_core_run();
}

/*
** END OF FILE
*/
