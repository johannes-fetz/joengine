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
** Ray tracing by the VDP2: mirrors, gold and glass over an endless floor, without any work per pixel for the CPUs (jo/ray_tracing.h)
**
** The pictures are written in 2 texts: tools/SCENES.TXT and tools/SHAPES.TXT. Change them, drop them on Jo Tools (or: python3
** ../../Compiler/COMMON/jo_ray.py tools/SCENES.TXT cd/SCENES.RAY), and build again.
*/

# define TEXT_LEFT              (8)
# define TEXT_TOP               (8)
# define TEXT_LINE              (10)
# define MEASURE_FRAMES         (32)

/** @brief Any objects, that move. Then an object seen from any side */
static const char               *files[] = {"SCENES.RAY", "SHAPES.RAY"};
/** @brief The first picture of each file: the gold moon, that moves, and the mirror ball */
static const int                first_pictures[] = {1, 0};
static const jo_color           metals[] = {JO_COLOR_SATURN_RGB(30, 26, 16), JO_COLOR_SATURN_RGB(29, 18, 13), JO_COLOR_SATURN_RGB(14, 20, 31), JO_COLOR_SATURN_RGB(16, 29, 16)};
static jo_ray_tracing_view      view;
static jo_font                  *text;
static int                      file = 0;
static int                      metal = 0;
static bool                     stopped = false;
static bool                     help = true;

/** @brief Everything moves by itself, unless it is stopped */
static void                     set_stopped(const bool value)
{
    stopped = value;
    view.manual = stopped;
    jo_ray_tracing_set_pose_frames(!stopped);
}

static void                     read_buttons(void)
{
    if (jo_is_pad1_key_down(JO_KEY_A))
    {
        jo_ray_tracing_show(jo_ray_tracing_get_current() + 1);
        set_stopped(false);
    }
    if (jo_is_pad1_key_down(JO_KEY_B))
    {
        file = !file;
        jo_ray_tracing_change(files[file], first_pictures[file]);
        set_stopped(false);
    }
    if (jo_is_pad1_key_down(JO_KEY_C))
        set_stopped(!stopped);
    if (jo_is_pad1_key_down(JO_KEY_X))
    {
        metal = (metal + 1) % JO_COUNT_OF(metals);
        jo_ray_tracing_set_metal(metals[metal]);
    }
    if (jo_is_pad1_key_down(JO_KEY_Z))
        help = !help;
}

static void                     draw_text(const jo_fixed cpu)
{
    int                         current;

    if (!help)
        return;
    if (!jo_ray_tracing_get_count())
    {
        jo_font_printf(text, TEXT_LEFT, TEXT_TOP, 1.0f, "%s: NOT LOADED", files[file]);
        return;
    }
    current = jo_ray_tracing_get_current();
    if (jo_ray_tracing_is_ready())
        jo_font_printf(text, TEXT_LEFT, TEXT_TOP, 1.0f, "%s %d/%d  %d FPS  %.2k MS", jo_ray_tracing_get_name(current), current + 1,
                       jo_ray_tracing_get_count(), jo_core_get_fps(), cpu);
    else
        jo_font_printf(text, TEXT_LEFT, TEXT_TOP, 1.0f, "LOADING...");
    jo_font_printf(text, TEXT_LEFT, TEXT_TOP + TEXT_LINE, 1.0f, "A: NEXT  B: %s  C: %s", file ? "SCENES" : "SHAPES",
                   stopped ? "MOVE" : "STOP");
    if (file)
        jo_font_printf(text, TEXT_LEFT, TEXT_TOP + 2 * TEXT_LINE, 1.0f, "PAD: MOVE  L, R: TURN  Z: HIDE TEXT");
    else
        jo_font_printf(text, TEXT_LEFT, TEXT_TOP + 2 * TEXT_LINE, 1.0f, "PAD: MOVE  X: METAL  Z: HIDE TEXT");
}

static void                     frame(void)
{
    static jo_time_meter        meter = {0};
    static jo_fixed             cpu = 0;

    jo_time_meter_begin(&meter);
    jo_ray_tracing_draw(&view);
    jo_ray_tracing_move_with_pad(&view);
    // (without the readings of the CD)
    if (jo_ray_tracing_is_ready() && jo_time_meter_end(&meter, MEASURE_FRAMES))
        cpu = meter.average;
    draw_text(cpu);
    read_buttons();
}

void                            jo_main(void)
{
    jo_core_init(JO_COLOR_Black);
    text = jo_font_create_printf(JO_COLOR_SATURN_RGB(2, 4, 14));
    if (jo_ray_tracing_load(files[file]))
        jo_ray_tracing_show(first_pictures[file]);
    jo_core_set_screens_order(JO_SPRITE_SCREEN, JO_NBG0_SCREEN, JO_NBG1_SCREEN, JO_RBG0_SCREEN);
    jo_core_add_callback(frame);
    jo_core_run();
}
