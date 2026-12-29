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
** The safe area: the borders of the screen hidden by the TV of the player (overscan).
**
** No TV shows the 320 x 240 pixels of the console: a CRT hides the borders behind its frame, and many flat TVs cut them
** too. The console cannot know how much, so the player sets it once: the green line is moved with the pad until it is
** just visible on the 4 sides, without red around it. The text and the score then stay inside (jo_core_get_safe_left()
** and the functions after it), and the rest of the game is still drawn on the whole screen.
**
** Pad: move the line (hold it to go faster)    A: keep it in the backup memory    B: whole screen
*/

#include <jo/jo.h>

#define SAVE_NAME       "JOSAFEAREA"
/** @brief More than any TV should hide */
#define MAX_BORDER      (32)
/** @brief Thickness of the green line: 1 pixel is hard to see from a sofa */
#define LINE            (2)

/** @brief What is kept in the backup memory */
typedef struct
{
    unsigned char       border_x;
    unsigned char       border_y;
}                       saved_borders;

/** @brief 5% of the screen at the start: what most TVs hide */
static saved_borders    borders = {16, 12};
static const char       *message = "";

static void             load_borders(void)
{
    saved_borders       *saved;
    unsigned int        length;

    if (!jo_backup_mount(JoInternalMemoryBackup))
        return;
    saved = (saved_borders *)jo_backup_load_file_contents(JoInternalMemoryBackup, SAVE_NAME, &length);
    if (saved != JO_NULL)
    {
        if (length == sizeof(*saved) && saved->border_x <= MAX_BORDER && saved->border_y <= MAX_BORDER)
            borders = *saved;
        jo_free(saved);
    }
    // (the backup library of the console takes 24 KB while a device is mounted)
    jo_backup_unmount(JoInternalMemoryBackup);
}

static void             save_borders(void)
{
    bool                saved;

    if (!jo_backup_mount(JoInternalMemoryBackup))
        return;
    saved = jo_backup_save_file_contents(JoInternalMemoryBackup, SAVE_NAME, "SAFE AREA", &borders, sizeof(borders));
    jo_backup_unmount(JoInternalMemoryBackup);
    message = saved ? "Saved" : "Backup memory full";
}

static void             my_gamepad(void)
{
    static int          wait = 0;
    int                 x;
    int                 y;

    if (jo_is_pad1_key_down(JO_KEY_A))
        save_borders();
    x = borders.border_x + jo_is_pad1_key_pressed(JO_KEY_LEFT) - jo_is_pad1_key_pressed(JO_KEY_RIGHT);
    y = borders.border_y + jo_is_pad1_key_pressed(JO_KEY_DOWN) - jo_is_pad1_key_pressed(JO_KEY_UP);
    if (jo_is_pad1_key_down(JO_KEY_B))
        x = y = 0;
    // A pixel at once, then one every 4 frames
    if (x == borders.border_x && y == borders.border_y)
        wait = 0;
    else if (wait > 0 && !jo_is_pad1_key_down(JO_KEY_B))
        --wait;
    else
    {
        wait = 3;
        borders.border_x = (unsigned char)JO_MAX(0, JO_MIN(x, MAX_BORDER));
        borders.border_y = (unsigned char)JO_MAX(0, JO_MIN(y, MAX_BORDER));
        message = "";
        jo_clear_screen();
        jo_core_set_safe_borders(borders.border_x, borders.border_y);
    }
}

static void             my_draw(void)
{
    const int           left = jo_core_get_safe_left();
    const int           top = jo_core_get_safe_top();
    const int           right = jo_core_get_safe_right();
    const int           bottom = jo_core_get_safe_bottom();
    const int           width = right - left + 1;
    const int           height = bottom - top + 1;

    // Around the safe area: nothing of this should be visible on the TV
    if (top > 0)
    {
        jo_sprite_draw_rectangle(0, 0, jo_core_get_screen_width(), top, JO_COLOR_Red, 110);
        jo_sprite_draw_rectangle(0, bottom + 1, jo_core_get_screen_width(), top, JO_COLOR_Red, 110);
    }
    if (left > 0)
    {
        jo_sprite_draw_rectangle(0, top, left, height, JO_COLOR_Red, 110);
        jo_sprite_draw_rectangle(right + 1, top, left, height, JO_COLOR_Red, 110);
    }
    // Its limit: this should be, on the 4 sides
    jo_sprite_draw_rectangle(left, top, width, LINE, JO_COLOR_Green, 100);
    jo_sprite_draw_rectangle(left, bottom - LINE + 1, width, LINE, JO_COLOR_Green, 100);
    jo_sprite_draw_rectangle(left, top, LINE, height, JO_COLOR_Green, 100);
    jo_sprite_draw_rectangle(right - LINE + 1, top, LINE, height, JO_COLOR_Green, 100);

    // What a game shows in the corners, placed in the safe area: a text, and a bar of energy
    jo_printf(jo_core_get_safe_column() + 1, jo_core_get_safe_row() + 1, "SCORE 001200");
    jo_sprite_draw_rectangle(right - 8 - 64, top + 8, 64, 6, JO_COLOR_Yellow, 90);

    jo_printf(9, 12, "GREEN ON THE 4 SIDES,");
    jo_printf(9, 13, "NO RED AROUND IT");
    jo_printf(9, 15, "PAD  %d x %d hidden  ", borders.border_x, borders.border_y);
    jo_printf(9, 16, "A    save");
    jo_printf(9, 17, "B    whole screen");
    jo_printf(9, 19, "%s", message);
}

void                    jo_main(void)
{
    jo_core_init(JO_COLOR_Black);
    load_borders();
    jo_core_set_safe_borders(borders.border_x, borders.border_y);
    jo_core_add_callback(my_gamepad);
    jo_core_add_callback(my_draw);
    jo_core_run();
}

/*
** END OF FILE
*/
