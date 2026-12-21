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
** This demo shows:
**  - jo_3d_create_sphere() to create a sphere programmatically (with normals for the lighting)
**  - A camera turning around a target (jo_3d_orbit_camera)
**
** L / R        : Turn the camera around the target
** UP / DOWN    : Move the camera closer / farther
** A / B        : Move the camera up / down
*/

# define SPHERE_COUNT       (6)
# define SPHERE_DISTANCE    (90)
# define MIN_DISTANCE       (80)
# define MAX_DISTANCE       (400)
/* The camera around the target (0, 0, 0) when the demo starts */
# define START_DISTANCE     (220)
# define START_HEIGHT       (60)
# define DEGREES_PER_TURN   (360)
# define ANGLE_SHIFT        (16)

static jo_3d_orbit_camera   cam;
static jo_3d_mesh           *sphere;
static jo_3d_mesh           *small_sphere;
void			            my_draw(void)
{
    static short            spin = 0;
    int                     i;

    jo_printf(10, 1, "*Camera & sphere demo*");
    jo_printf(1, 25, "L/R: turn  UP/DOWN: zoom  A/B: height");

    jo_3d_orbit_camera_look_at(&cam);
    // Light going down (Y goes down) and toward the back: call it after jo_3d_camera_look_at() so it stays in world space
    jo_3d_light(0, 1, 0);

    // Big sphere in the center
    jo_3d_push_matrix();
    {
        jo_3d_rotate_matrix_y(spin);
        jo_3d_mesh_draw(sphere);
    }
    jo_3d_pop_matrix();

    // Small spheres around
    for (i = 0; i < SPHERE_COUNT; ++i)
    {
        jo_3d_push_matrix();
        {
            jo_3d_translate_matrix(jo_sin_mult(SPHERE_DISTANCE, i * (360 / SPHERE_COUNT)), 0, jo_cos_mult(SPHERE_DISTANCE, i * (360 / SPHERE_COUNT)));
            jo_3d_mesh_draw(small_sphere);
        }
        jo_3d_pop_matrix();
    }
    ++spin;

    jo_printf(1, 27, "Angle:%3d  Distance:%3d  Height:%4d ", ((int)(unsigned short)-cam.yaw * DEGREES_PER_TURN) >> ANGLE_SHIFT,
              jo_fixed2int(cam.distance), jo_fixed2int(cam.height));
    jo_printf(1, 28, "Polygons: %d / %d  ", jo_3d_get_displayed_polygon_count(), jo_3d_get_polygon_count());
}

void			            my_gamepad(void)
{
    if (!jo_is_pad1_available())
        return ;
    jo_3d_orbit_camera_move(&cam, jo_input_keys_axis(JO_INPUT_PORT1_FIRST_DEVICE, JO_KEY_R, JO_KEY_L),
                            jo_input_keys_axis(JO_INPUT_PORT1_FIRST_DEVICE, JO_KEY_UP, JO_KEY_DOWN),
                            jo_input_keys_axis(JO_INPUT_PORT1_FIRST_DEVICE, JO_KEY_A, JO_KEY_B));
}

void			            jo_main(void)
{
    int                     i;

    jo_core_init(JO_COLOR_Black);
    jo_3d_orbit_camera_init(&cam, jo_int2fixed(START_DISTANCE), jo_int2fixed(START_HEIGHT));
    cam.distance_min = jo_int2fixed(MIN_DISTANCE);
    cam.distance_max = jo_int2fixed(MAX_DISTANCE);

    // 12 slices x 8 stacks = 96 polygons
    sphere = jo_3d_create_sphere(40, 12, 8);
    // Lighter spheres for the small ones: 8 x 6 = 48 polygons
    small_sphere = jo_3d_create_sphere(15, 8, 6);
    if (sphere == JO_NULL || small_sphere == JO_NULL)
        return ;
    jo_3d_set_mesh_color(sphere, JO_COLOR_Red);
    jo_3d_set_mesh_light(sphere, true);
    // The polygons of a mesh can have different colors
    for (i = 0; i < 8 * 6; ++i)
        jo_3d_set_mesh_polygon_color(small_sphere, (i & 1) ? JO_COLOR_Yellow : JO_COLOR_Green, i);
    jo_3d_set_mesh_light(small_sphere, true);

    jo_core_add_callback(my_gamepad);
    jo_core_add_callback(my_draw);
    jo_core_run();
}

/*
** END OF FILE
*/
