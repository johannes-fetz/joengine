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
** A maze in 3D by the VDP2: textured walls, floor and ceiling, with an exact perspective, at the resolution of the screen, without any
** polygon and without any work per pixel
**
** The engine draws it (jo_vdp2_maze_draw(), see jo/maze.h) and walks in it (jo_grid_move_with_pad()). The file is made by tools/make_maze.py
** with Compiler/COMMON/jo_maze.py.
** The VDP1 has only the torches and the text to draw: it is free for the monsters and the objects of a game.
**
** Pad: walk, turn. L, R: walk sideways. A: faster. Start: automatic again
*/

# define EYE_HEIGHT                 (64)
# define FOCAL                      (190)

/** @brief The flame of a torch: its images, their time */
# define TORCH_IMAGES               (4)
# define TORCH_TICKS                (6)
# define TORCH_BOTTOM               (32)

/** @brief The light of the torches at its strongest. It dances: its strengths, in 1 / STRENGTH_ONE, their time */
# define LIGHT_RED                  (150)
# define LIGHT_GREEN                (112)
# define LIGHT_BLUE                 (64)
# define STRENGTH_ONE               (32)
# define FLICKER_TICKS              (4)
/** @brief The palettes of the walls are brighter, then all of it is darker: a contrast that stays in the dark */
# define DARKER                     (-60)

# define TEXT_X                     (8)
# define TEXT_Y                     (12)
# define MEASURE_FRAMES             (32)

static jo_vdp2_maze                 *maze;
static jo_font                      *text;
static jo_grid_walker               player = {.size = 30, .speed = JO_FLOAT_TO_FIXED(1.6f), .turn_speed = 260, .run = 2};
static int                          time = 0;

static void                         draw_torches(void)
{
    static const unsigned char      strengths[] = {32, 30, 31, 28, 31, 29, 32, 27};
    const jo_vdp2_maze_object       *torch;
    int                             strength;
    int                             i;

    for (JO_ZERO(i); i < maze->objects_count; ++i)
    {
        torch = &maze->objects[i];
        jo_vdp2_maze_draw_sprite(maze, maze->first_sprite + (time / TORCH_TICKS + torch->value) % TORCH_IMAGES, torch->x, torch->z, TORCH_BOTTOM, JO_FIXED_1);
    }
    strength = strengths[time / FLICKER_TICKS % JO_COUNT_OF(strengths)];
    jo_vdp2_set_depth_light(LIGHT_RED * strength / STRENGTH_ONE, LIGHT_GREEN * strength / STRENGTH_ONE, LIGHT_BLUE * strength / STRENGTH_ONE);
}

static void                         frame(void)
{
    static jo_time_meter            meter = {0};

    jo_time_meter_begin(&meter);
    time += jo_core_get_frame_ticks();
    jo_grid_move_with_pad(&maze->grid, &player);
    jo_vdp2_maze_draw(maze, player.x, player.z, player.yaw);
    draw_torches();
    jo_time_meter_end(&meter, MEASURE_FRAMES);
    jo_font_printf(text, TEXT_X, TEXT_Y, 1.0f, "VDP2 MAZE  FPS %d  CPU %.2k MS", jo_core_get_fps(), meter.average);
}

void                                jo_main(void)
{
    jo_core_init(JO_COLOR_Black);
    if ((maze = jo_vdp2_load_maze("MAZE.BIN", EYE_HEIGHT, FOCAL)) == JO_NULL)
        return;
    jo_grid_start(&maze->grid, &player, 1, 1);
    text = jo_font_create_printf(JO_COLOR_White);
    jo_core_set_screens_order(JO_SPRITE_SCREEN, JO_RBG0_SCREEN, JO_NBG0_SCREEN);
    jo_effect_tint(JO_RBG0_SCREEN, DARKER, DARKER, DARKER);
    jo_core_add_callback(frame);
    jo_core_run();
}
