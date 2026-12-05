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
** A rampart at sunset, in parallax: maps made with the Tiled editor (https://www.mapeditor.org), in the folder "tiled"
** (the .tmx files, their tilesets and images), converted by Compiler/COMMON/jo_tiled.py:
**
**     python3 ../../Compiler/COMMON/jo_tiled.py tiled/level.tmx cd/LEVEL.JTM
**     (the same for castle.tmx, forest.tmx and sky.tmx)
**
** From the back to the front:
**   - the back screen: a color per line, the sky of the sunset (jo_color_gradient())
**   - NBG1: the clouds, the sun and the far mountains (tiles of 8 x 8, repeated), each line scrolled at its own speed
**     (jo_vdp2_set_nbg1_line_scroll_bands()): the high clouds slower than the low ones
**   - NBG3: the hills and a castle (tiles of 16 x 16), a quarter of the speed
**   - NBG2: the pine forest, half of the speed
**   - NBG0: the ramparts (the level, 256 tiles wide), loaded in the screen as the camera moves
** NBG0 shows a map only without jo_printf() (JO_COMPILE_WITH_PRINTF_MODULE = 0 in the makefile)
*/

#define CAMERA_SPEED            (2)
#define CAMERA_FAST_SPEED       (6)
#define CASTLE_SHIFT            (2)
#define FOREST_SHIFT            (1)
#define HIGH_CLOUDS_LINES       (44)
#define LOW_CLOUDS_LINES        (74)
#define HIGH_CLOUDS_SPEED       (JO_FIXED_1 / 32)
#define LOW_CLOUDS_SPEED        (JO_FIXED_1 / 16)
#define MOUNTAIN_SPEED          (JO_FIXED_1 / 8)

/** @brief The bands of the sky: the high clouds (1/32 of the speed), speeds growing to 1/16 down the low clouds, then the
 *  sun and the far mountains (1/8) */
static const jo_line_scroll_band sky_bands[] =
{
    {HIGH_CLOUDS_LINES, HIGH_CLOUDS_SPEED, HIGH_CLOUDS_SPEED},
    {LOW_CLOUDS_LINES, HIGH_CLOUDS_SPEED, LOW_CLOUDS_SPEED},
    {JO_TV_HEIGHT, MOUNTAIN_SPEED, MOUNTAIN_SPEED}
};

/** @brief The colors of the sky of the sunset (a line, its color), interpolated between them */
static const jo_color_stop      sky_stops[] =
{
    {0, JO_COLOR_RGB(0x1B, 0x14, 0x36)}, {60, JO_COLOR_RGB(0x3B, 0x28, 0x62)}, {110, JO_COLOR_RGB(0x7B, 0x3F, 0x79)},
    {150, JO_COLOR_RGB(0xCD, 0x61, 0x68)}, {185, JO_COLOR_RGB(0xF4, 0x9B, 0x58)}, {205, JO_COLOR_RGB(0xFF, 0xC4, 0x6C)},
    {240, JO_COLOR_RGB(0xFF, 0xD9, 0x8A)}
};

static jo_tilemap               level;
static jo_tilemap               castle;
static jo_tilemap               forest;
static jo_tilemap               sky;
static jo_tilemap_layer         level_view;
static jo_tilemap_layer         castle_view;
static jo_tilemap_layer         forest_view;
static jo_tilemap_layer         sky_view;
static jo_color                 sky_colors[JO_TV_HEIGHT];
static int                      camera_x = 0;
static int                      camera_dir = 1;
static bool                     manual = false;

void                            my_camera(void)
{
    int                         speed;
    int                         end;

    speed = CAMERA_SPEED;
    if (jo_is_pad1_available())
    {
        if (jo_is_pad1_key_pressed(JO_KEY_B))
            speed = CAMERA_FAST_SPEED;
        if (jo_is_pad1_key_pressed(JO_KEY_LEFT))
        {
            manual = true;
            camera_dir = -1;
        }
        else if (jo_is_pad1_key_pressed(JO_KEY_RIGHT))
        {
            manual = true;
            camera_dir = 1;
        }
        else if (manual)
            speed = 0;
    }
    end = level.width * level.tile_size - JO_TV_WIDTH;
    camera_x += camera_dir * speed;
    if (camera_x <= 0 || camera_x >= end)
    {
        camera_x = JO_MAX(0, JO_MIN(camera_x, end));
        if (!manual)
            camera_dir = -camera_dir;
    }
    jo_tilemap_move_layer(&level_view, camera_x, 0);
    jo_tilemap_move_layer(&forest_view, camera_x >> FOREST_SHIFT, 0);
    jo_tilemap_move_layer(&castle_view, camera_x >> CASTLE_SHIFT, 0);
    jo_vdp2_set_nbg1_line_scroll_bands(sky_bands, sizeof(sky_bands) / sizeof(sky_bands[0]), camera_x, 0);
}

void                            jo_main(void)
{
    jo_core_init(JO_COLOR_Black);
    if (!jo_tilemap_load("SKY.JTM", &sky) || !jo_tilemap_load("CASTLE.JTM", &castle) ||
        !jo_tilemap_load("FOREST.JTM", &forest) || !jo_tilemap_load("LEVEL.JTM", &level))
    {
        jo_core_run();
        return;
    }
    jo_color_gradient(sky_stops, sizeof(sky_stops) / sizeof(sky_stops[0]), sky_colors, JO_TV_HEIGHT);
    jo_set_background_line_colors(sky_colors);
    jo_tilemap_show_layer(&sky, 0, JO_NBG1_SCREEN, true, &sky_view);
    jo_tilemap_show_layer(&castle, 0, JO_NBG3_SCREEN, true, &castle_view);
    jo_tilemap_show_layer(&forest, 0, JO_NBG2_SCREEN, true, &forest_view);
    jo_tilemap_show_layer(&level, 0, JO_NBG0_SCREEN, false, &level_view);
    jo_vdp2_enable_nbg1_line_scroll_xy();
    jo_core_set_screens_order(JO_NBG0_SCREEN, JO_SPRITE_SCREEN, JO_NBG2_SCREEN, JO_NBG3_SCREEN, JO_NBG1_SCREEN);
    jo_core_add_callback(my_camera);
    jo_core_run();
}

/*
** END OF FILE
*/
