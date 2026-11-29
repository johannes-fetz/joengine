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
** Cel shading: the head of a cat drawn as a cartoon, the light in a few flat bands (jo_3d_set_light_bands()) and
** black outlines on its silhouette (jo_3d_create_outline(), jo_3d_draw_outline()), the light at its vertices
** (jo_3d_model_set_smooth_light(): the edges of the bands blended by the gouraud shading instead of steps). Needs
** JO_COMPILE_WITH_3D_CEL_SHADING_MODULE = 1 and JO_COMPILE_WITH_3D_SMOOTH_LIGHT_MODULE = 1 in the makefile.
**
** The head: models/cat.obj and models/cat.mtl (made by models/make_cat.py: ellipsoids, flat colors lit by the light of
** the engine), converted by the converter of the Jo Engine:
**
**     python3 models/make_cat.py
**     python3 ../../Compiler/COMMON/jo_model.py models/cat.obj -o cd/CAT.JOM --scale 28
**
** The lines of the outline and the polygons share the commands of the VDP1 (JO_VDP1_MAX_COMMANDS): the outline stops
** where they run out.
**
** A: bands of the light (2, 3, 4, none), B: outline on / off, C: thickness of the outline (1 or 2 pixels),
** X: light at the vertices (smooth) or one level per polygon,
** left / right: turn the head, up / down: tilt it, START: the head turns by itself or not
*/

#include <jo/jo.h>

#define BACKGROUND_COLOR    JO_COLOR_RGB(176, 216, 240)
#define OUTLINE_COLOR       JO_COLOR_Black
/* The light from the top left, in front of the cat */
#define LIGHT_X             (-1)
#define LIGHT_Y             (-1)
#define LIGHT_Z             (-1)
/* Distance of the camera to the center of the head */
#define CAMERA_DISTANCE     (48)
#define START_TILT          (10)
#define MAX_TILT            (60)
/* Degrees per frame */
#define TURN_STEP           (1)
#define PAD_STEP            (2)
#define TEXT_X              (1)
#define TEXT_TOP            (1)
#define TEXT_BOTTOM         (26)
#define BAND_CHOICES        (4)

static jo_camera            camera;
static jo_3d_model          *cat;
static jo_3d_outline        *outline;
static const int            band_choices[BAND_CHOICES] = {2, 3, 4, 0};
static int                  band_choice = 1;
static bool                 outlined = true;
static int                  thickness = 1;
static bool                 turning = true;
static bool                 smooth = true;
static int                  angle = 0;
static int                  tilt = START_TILT;
static int                  lines = 0;

static void                 read_pad(void)
{
    if (jo_is_pad1_key_down(JO_KEY_A))
    {
        band_choice = (band_choice + 1) % BAND_CHOICES;
        jo_3d_set_light_bands(band_choices[band_choice]);
    }
    if (jo_is_pad1_key_down(JO_KEY_B))
        outlined = !outlined;
    if (jo_is_pad1_key_down(JO_KEY_C))
        thickness = thickness == 1 ? 2 : 1;
    if (jo_is_pad1_key_down(JO_KEY_X))
    {
        smooth = !smooth;
        jo_3d_model_set_smooth_light(cat, smooth);
    }
    if (jo_is_pad1_key_down(JO_KEY_START))
        turning = !turning;
    if (jo_is_pad1_key_pressed(JO_KEY_LEFT))
        angle -= PAD_STEP;
    if (jo_is_pad1_key_pressed(JO_KEY_RIGHT))
        angle += PAD_STEP;
    if (jo_is_pad1_key_pressed(JO_KEY_UP) && tilt < MAX_TILT)
        tilt += PAD_STEP;
    if (jo_is_pad1_key_pressed(JO_KEY_DOWN) && tilt > -MAX_TILT)
        tilt -= PAD_STEP;
}

static void                 draw(void)
{
    read_pad();
    if (turning)
        angle += TURN_STEP;
    jo_3d_camera_look_at(&camera);
    jo_3d_light(LIGHT_X, LIGHT_Y, LIGHT_Z);
    jo_3d_push_matrix();
    {
        jo_3d_rotate_matrix_x(tilt);
        jo_3d_rotate_matrix_y(angle);
        jo_3d_model_draw(cat);
        // (right after the head: the positions of its vertices on the screen)
        lines = outlined ? jo_3d_draw_outline(outline, OUTLINE_COLOR, thickness) : 0;
    }
    jo_3d_pop_matrix();
    if (band_choices[band_choice] > 0)
        jo_printf(TEXT_X, TEXT_TOP, "Bands of the light (A): %d   ", band_choices[band_choice]);
    else
        jo_printf(TEXT_X, TEXT_TOP, "Bands of the light (A): none");
    jo_printf(TEXT_X, TEXT_TOP + 1, "Outline (B): %s  Thickness (C): %d", outlined ? "on " : "off", thickness);
    jo_printf(TEXT_X, TEXT_TOP + 2, "Light (X): %s", smooth ? "smooth     " : "per polygon");
    jo_printf(TEXT_X, TEXT_BOTTOM, "Polygons: %d  Lines: %d   ", jo_3d_get_displayed_polygon_count(), lines);
}

void                        jo_main(void)
{
    jo_core_init(BACKGROUND_COLOR);
    jo_3d_camera_init(&camera);
    jo_3d_camera_set_viewpoint(&camera, 0, 0, -CAMERA_DISTANCE);
    cat = jo_3d_load_model("CAT.JOM");
    // The edges of the head, found once (about 17 bytes per polygon)
    outline = jo_3d_create_outline(&cat->mesh->data);
    jo_3d_set_light_bands(band_choices[band_choice]);
    jo_3d_model_set_smooth_light(cat, smooth);
    jo_core_add_callback(draw);
    jo_core_run();
}

/*
** END OF FILE
*/
