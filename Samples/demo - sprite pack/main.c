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
** A sprite pack (cd/SPRITES.SPR, made by make_pack.py with Compiler/COMMON/jo_sprite_pack.py): 4 textures of 16 colors,
** each with its anchor, the point drawn at the position given to the anchored draws:
**  - the tower and the tree: their foot (they stand on the ground, whatever their height);
**  - the sails: their hub (they turn around it);
**  - the lantern: its hook (it swings under it).
*/

/* The textures of the pack, in its order */
#define SPR_TOWER                       (0)
#define SPR_SAILS                       (1)
#define SPR_LANTERN                     (2)
#define SPR_TREE                        (3)
#define SPR_COUNT                       (4)

#define SKY_COLOR                       JO_COLOR_RGB(132, 176, 222)
#define GROUND_COLOR                    JO_COLOR_RGB(78, 104, 52)
#define POST_COLOR                      JO_COLOR_RGB(70, 46, 28)

/* The scene (pixels from the top left of the screen) */
#define GROUND_Y                        (196)
#define TOWER_X                         (140)
/* The hub of the sails: its height above the foot of the tower */
#define HUB_HEIGHT                      (74)
#define TREE_X                          (282)
#define SMALL_TREE_X                    (228)
#define POST_X                          (30)
#define POST_WIDTH                      (5)
#define POST_TOP_Y                      (92)
#define ARM_LENGTH                      (28)
#define ARM_HEIGHT                      (4)
#define LANTERN_X                       (POST_X + ARM_LENGTH - 2)

/* Depths: bigger is farther */
#define Z_GROUND                        (600)
#define Z_TOWER                         (500)
#define Z_SAILS                         (490)
#define Z_TREE                          (480)
#define Z_POST                          (475)
#define Z_LANTERN                       (470)

/* The motions: the sails turn, the lantern swings, the tree breathes in the wind */
#define SAILS_STEP                      (JO_DEG_TO_ANGLE(1))
#define SWING_STEP                      (JO_DEG_TO_ANGLE(3))
#define SWING_AMPLITUDE                 (JO_DEG_TO_ANGLE(18))
#define WIND_STEP                       (JO_DEG_TO_ANGLE(2))
#define TREE_SWAY                       (JO_FLOAT_TO_FIXED(0.05f))
#define SMALL_TREE_SCALE                (JO_FLOAT_TO_FIXED(0.6f))

#define TEXT_ROW                        (1)
#define HELP_ROW                        (2)

static int                              first_sprite = -1;
static jo_angle                         sails_angle = 0;
static jo_angle                         swing_phase = 0;
static jo_angle                         wind_phase = 0;
static bool                             tree_flipped = false;

static void                             draw_lantern(void)
{
    jo_angle                            swing;

    jo_sprite_draw_rectangle(POST_X, POST_TOP_Y, POST_WIDTH, GROUND_Y - POST_TOP_Y, POST_COLOR, Z_POST);
    jo_sprite_draw_rectangle(POST_X, POST_TOP_Y, ARM_LENGTH, ARM_HEIGHT, POST_COLOR, Z_POST);
    swing = (jo_angle)jo_fixed_mult(jo_sin_angle(swing_phase), SWING_AMPLITUDE);
    jo_sprite_draw_anchored_turned_fixed(first_sprite + SPR_LANTERN, jo_int2fixed(LANTERN_X),
                                         jo_int2fixed(POST_TOP_Y + ARM_HEIGHT), jo_int2fixed(Z_LANTERN), swing, false);
}

static void                             draw_mill(void)
{
    jo_sprite_draw_anchored(first_sprite + SPR_TOWER, TOWER_X, GROUND_Y, Z_TOWER, false, false);
    jo_sprite_draw_anchored_turned_fixed(first_sprite + SPR_SAILS, jo_int2fixed(TOWER_X), jo_int2fixed(GROUND_Y - HUB_HEIGHT),
                                         jo_int2fixed(Z_SAILS), sails_angle, false);
}

static void                             draw_trees(void)
{
    jo_fixed                            sway;

    sway = jo_fixed_mult(jo_sin_angle(wind_phase), TREE_SWAY);
    jo_sprite_draw_anchored_scaled_fixed(first_sprite + SPR_TREE, jo_int2fixed(TREE_X), jo_int2fixed(GROUND_Y),
                                         jo_int2fixed(Z_TREE), JO_FIXED_1 + sway, JO_FIXED_1 - JO_DIV_BY_2(sway),
                                         tree_flipped, false);
    jo_sprite_draw_anchored_scaled_fixed(first_sprite + SPR_TREE, jo_int2fixed(SMALL_TREE_X), jo_int2fixed(GROUND_Y),
                                         jo_int2fixed(Z_TREE), SMALL_TREE_SCALE, SMALL_TREE_SCALE, !tree_flipped, false);
}

static void                             demo_draw(void)
{
    if (first_sprite < 0)
    {
        jo_printf(TEXT_ROW, TEXT_ROW, "SPRITES.SPR missing");
        return;
    }
    if (jo_is_pad1_key_down(JO_KEY_A))
        tree_flipped = !tree_flipped;
    sails_angle += SAILS_STEP;
    swing_phase += SWING_STEP;
    wind_phase += WIND_STEP;
    jo_sprite_draw_rectangle(0, GROUND_Y, JO_TV_WIDTH, JO_TV_HEIGHT - GROUND_Y, GROUND_COLOR, Z_GROUND);
    draw_mill();
    draw_trees();
    draw_lantern();
    jo_printf(TEXT_ROW, TEXT_ROW, "Sprite pack: %d textures, anchored", SPR_COUNT);
    jo_printf(TEXT_ROW, HELP_ROW, "A: flip the trees");
}

void                                    jo_main(void)
{
    jo_core_init(SKY_COLOR);
    first_sprite = jo_sprite_add_pack("SPRITES.SPR");
    jo_core_add_callback(demo_draw);
    jo_core_run();
}

/*
** END OF FILE
*/
