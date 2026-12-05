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
** A vertical shoot them up: the TV on its side (TATE), the screen of the game 240 x 320
**
** The engine turns everything for the TV on its side (jo_tate_set(), JO_COMPILE_WITH_TATE_MODULE = 1 in the makefile): the
** game draws its sprites, its text and its maps of tiles on the screen as the player sees it, the pad as it is. C turns
** the picture for a TV turned to the left or to the right. Without the pad for a few seconds, the ship flies by itself.
**
** The sea and its islands (NBG1) and the clouds (NBG2, a little transparent) are maps made with the Tiled editor (https://www.mapeditor.org),
** in the folder "tiled", converted by Compiler/COMMON/jo_tiled.py; the sprites are a sprite pack
** (Compiler/COMMON/jo_sprite_pack.py, the frames in tiled/sprites):
**
**     python3 ../../Compiler/COMMON/jo_tiled.py tiled/sea.tmx cd/SEA.JTM
**     python3 ../../Compiler/COMMON/jo_tiled.py tiled/clouds.tmx cd/CLOUDS.JTM
**     (cd tiled/sprites; python3 ../../../../Compiler/COMMON/jo_sprite_pack.py build ../../cd/SHMUP.SPR jet_left.png
**      jet.png jet_right.png flame0.png flame1.png fighter0.png fighter1.png gunship0.png gunship1.png shot.png bullet.png
**      boom0.png boom1.png boom2.png boom3.png boom4.png boom5.png boom6.png --anchor center)
**
** The shadows of the clouds on the sea (NBG3) are the map of the clouds again, in a dark palette, half transparent.
**
** Pad: the arrows move the ship, A or B fire, C turns the picture (the TV turned to the left or to the right)
*/

/* The sprites of SHMUP.SPR (from the first one) */
#define SPRITE_JET_LEFT             (0)
#define SPRITE_JET                  (1)
#define SPRITE_JET_RIGHT            (2)
#define SPRITE_FLAME                (3)
#define SPRITE_FIGHTER              (5)
#define SPRITE_GUNSHIP              (7)
#define SPRITE_SHOT                 (9)
#define SPRITE_BULLET               (10)
#define SPRITE_BOOM                 (11)
#define BOOM_FRAMES                 (7)
#define BOOM_FRAME_TICKS            (5)
#define PROPELLER_TICKS             (2)
#define FLAME_TICKS                 (3)

/* Depths: the explosions over the planes, the bullets over everything */
#define Z_BULLET                    (100)
#define Z_SHOT                      (110)
#define Z_BOOM                      (120)
#define Z_SHIP                      (130)
#define Z_ENEMY                     (140)

#define MAX_SHOTS                   (24)
#define MAX_ENEMIES                 (16)
#define MAX_BULLETS                 (48)
#define MAX_BOOMS                   (16)

/* Speeds (pixels per tick, 16.16) and times (ticks, 1/60 s) */
#define SHIP_SPEED                  (JO_FIXED_1 * 2)
#define SHIP_MARGIN                 (16)
#define SHIP_START_Y                (120)
#define SHIP_LIVES                  (3)
#define SHIP_SAFE_TICKS             (120)
#define SHIP_BLINK_TICKS            (4)
#define SHIP_HIT_SIZE               (6)
#define SHOT_SPEED                  (JO_FIXED_1 * 7)
#define SHOT_SPREAD                 (6)
#define FIRE_TICKS                  (6)
#define FIGHTER_SPEED               (JO_FIXED_1 * 3 / 2)
#define FIGHTER_WEAVE               (48)
#define FIGHTER_WEAVE_SPEED         (JO_DEG_TO_ANGLE(3))
#define FIGHTER_GAP                 (28)
#define FIGHTER_COUNT               (5)
#define FIGHTER_SCORE               (100)
#define GUNSHIP_SPEED               (JO_FIXED_1 / 2)
#define GUNSHIP_STOP_Y              (-80)
#define GUNSHIP_LIFE                (24)
#define GUNSHIP_FIRE_TICKS          (40)
#define GUNSHIP_TURRET_X            (16)
#define GUNSHIP_SCORE               (1000)
#define GUNSHIP_LEAVE_TICKS         (600)
#define BULLET_SPEED                (JO_FIXED_1 * 2)
#define WAVE_TICKS                  (150)
#define GUNSHIP_WAVES               (3)
#define GAME_OVER_TICKS             (240)
#define AUTOPILOT_TICKS             (300)
#define AUTOPILOT_FOLLOW            (JO_FIXED_1 * 3 / 2)
#define AUTOPILOT_FIRE_Y            (-100)

/* The scroll of the maps (pixels per tick, 16.16): the clouds nearer, faster */
#define SEA_SPEED                   (JO_FIXED_1 / 2)
#define CLOUD_SPEED                 (JO_FIXED_1 * 3 / 2)

/* The transparency of the clouds and of their shadows (0 opaque to 31), the shadows lower right of the clouds (the sun
   top left) */
#define CLOUD_BLEND                 (11)
#define SHADOW_BLEND                (16)
#define SHADOW_COLOR                JO_COLOR_RGB(4, 16, 40)
#define SHADOW_OFFSET_X             (-24)
#define SHADOW_OFFSET_Y             (-40)

#define SCORE_DIGITS_MAX            (999999)

typedef enum
{
    FIGHTER,
    GUNSHIP
}                                   enemy_kind;

typedef struct
{
    jo_fixed                        x;
    jo_fixed                        y;
    jo_fixed                        vx;
    jo_fixed                        vy;
    bool                            alive;
}                                   mobile;

typedef struct
{
    mobile                          m;
    enemy_kind                      kind;
    jo_fixed                        lane;               /* The weave of a fighter around it */
    int                             age;
    int                             life;
}                                   enemy;

typedef struct
{
    int                             x;
    int                             y;
    int                             age;
    bool                            alive;
}                                   boom;

static int                          sprites;
static jo_tilemap                   sea;
static jo_tilemap                   clouds;
static jo_tilemap_layer             sea_view;
static jo_tilemap_layer             cloud_view;
static jo_tilemap                   shadows;
static jo_tilemap_layer             shadow_view;
static jo_fixed                     scroll;             /* The distance flown */
static mobile                       ship;
static int                          ship_safe;          /* Ticks left without the hits */
static int                          lives;
static int                          fire_wait;
static int                          bank;               /* -1 left, 0, 1 right */
static int                          idle;               /* Ticks without the pad */
static unsigned int                 score;
static unsigned int                 high_score;
static int                          game_over;
static int                          wave_wait;
static int                          wave;
static int                          ticks;              /* Since the start */
static mobile                       shots[MAX_SHOTS];
static enemy                        enemies[MAX_ENEMIES];
static mobile                       bullets[MAX_BULLETS];
static boom                         booms[MAX_BOOMS];

static void                         explode(const jo_fixed x, const jo_fixed y)
{
    register int                    k;

    for (JO_ZERO(k); k < MAX_BOOMS && booms[k].alive; ++k)
        ;
    if (k == MAX_BOOMS)
        return;
    booms[k].x = jo_fixed2int(x);
    booms[k].y = jo_fixed2int(y);
    JO_ZERO(booms[k].age);
    booms[k].alive = true;
}

static void                         spawn_wave(void)
{
    const int                       half_width = jo_tate_get_screen_width() / 2;
    const int                       top = -jo_tate_get_screen_height() / 2;
    int                             n;
    register int                    k;

    ++wave;
    JO_ZERO(n);
    for (JO_ZERO(k); k < MAX_ENEMIES && n < (wave % GUNSHIP_WAVES == 0 ? 1 : FIGHTER_COUNT); ++k)
    {
        if (enemies[k].m.alive)
            continue;
        enemies[k].m.alive = true;
        JO_ZERO(enemies[k].age);
        if (wave % GUNSHIP_WAVES == 0)
        {
            enemies[k].kind = GUNSHIP;
            enemies[k].life = GUNSHIP_LIFE;
            enemies[k].m.x = 0;
            enemies[k].m.y = jo_int2fixed(top - jo_sprite_get_height(sprites + SPRITE_GUNSHIP));
            enemies[k].m.vy = GUNSHIP_SPEED;
        }
        else
        {
            // (a line of fighters, one behind the other, on a side of the screen or the other)
            enemies[k].kind = FIGHTER;
            enemies[k].life = 1;
            enemies[k].lane = jo_int2fixed((jo_random(half_width) - half_width / 2) * ((wave & 1) ? 1 : -1));
            enemies[k].m.y = jo_int2fixed(top - FIGHTER_GAP * (n + 1));
            enemies[k].m.vy = FIGHTER_SPEED;
            enemies[k].age = -n * FIGHTER_GAP;
        }
        ++n;
    }
}

static void                         fire_bullet(const jo_fixed x, const jo_fixed y)
{
    jo_angle                        aim;
    register int                    k;

    for (JO_ZERO(k); k < MAX_BULLETS && bullets[k].alive; ++k)
        ;
    if (k == MAX_BULLETS)
        return;
    aim = jo_atan2_fixed(ship.y - y, ship.x - x);
    bullets[k].x = x;
    bullets[k].y = y;
    bullets[k].vx = jo_fixed_mult(BULLET_SPEED, jo_cos_angle(aim));
    bullets[k].vy = jo_fixed_mult(BULLET_SPEED, jo_sin_angle(aim));
    bullets[k].alive = true;
}

static void                         start_game(void)
{
    ship.x = 0;
    ship.y = jo_int2fixed(SHIP_START_Y);
    ship.alive = true;
    ship_safe = SHIP_SAFE_TICKS;
    lives = SHIP_LIVES;
    score = 0;
    JO_ZERO(game_over);
    JO_ZERO(wave);
    wave_wait = WAVE_TICKS;
}

/* The pad, or the autopilot: it follows the lowest enemy and fires */
static void                         steer(void)
{
    const jo_fixed                  half_width = jo_int2fixed(jo_tate_get_screen_width() / 2 - SHIP_MARGIN);
    const jo_fixed                  half_height = jo_int2fixed(jo_tate_get_screen_height() / 2 - SHIP_MARGIN);
    jo_fixed                        target;
    jo_fixed                        lowest;
    bool                            firing;
    int                             side;
    register int                    k;

    ship.vx = 0;
    ship.vy = 0;
    if (jo_is_pad1_key_pressed(JO_KEY_LEFT))
        ship.vx = -SHIP_SPEED;
    if (jo_is_pad1_key_pressed(JO_KEY_RIGHT))
        ship.vx = SHIP_SPEED;
    if (jo_is_pad1_key_pressed(JO_KEY_UP))
        ship.vy = -SHIP_SPEED;
    if (jo_is_pad1_key_pressed(JO_KEY_DOWN))
        ship.vy = SHIP_SPEED;
    firing = jo_is_pad1_key_pressed(JO_KEY_A) || jo_is_pad1_key_pressed(JO_KEY_B);
    idle = (ship.vx | ship.vy) != 0 || firing ? 0 : idle + 1;
    if (idle >= AUTOPILOT_TICKS)
    {
        target = 0;
        lowest = -JO_FIXED_MAX;
        for (JO_ZERO(k); k < MAX_ENEMIES; ++k)
            if (enemies[k].m.alive && enemies[k].m.y > lowest && enemies[k].m.y < ship.y)
            {
                lowest = enemies[k].m.y;
                target = enemies[k].m.x;
            }
        ship.vx = JO_CLAMP(target - ship.x, -AUTOPILOT_FOLLOW, AUTOPILOT_FOLLOW);
        ship.vy = jo_int2fixed(SHIP_START_Y) > ship.y ? JO_FIXED_1 : 0;
        // (it waits for the enemies to come down the screen)
        firing = lowest > jo_int2fixed(AUTOPILOT_FIRE_Y);
    }
    bank = ship.vx < 0 ? -1 : ship.vx > 0 ? 1 : 0;
    ship.x = JO_CLAMP(ship.x + ship.vx, -half_width, half_width);
    ship.y = JO_CLAMP(ship.y + ship.vy, -half_height, half_height);
    if (fire_wait > 0)
        --fire_wait;
    if (!firing || fire_wait > 0)
        return;
    fire_wait = FIRE_TICKS;
    // (2 shots side by side: on the left, then on the right)
    side = -SHOT_SPREAD;
    for (JO_ZERO(k); k < MAX_SHOTS && side <= SHOT_SPREAD; ++k)
        if (!shots[k].alive)
        {
            shots[k].alive = true;
            shots[k].x = ship.x + jo_int2fixed(side);
            shots[k].y = ship.y;
            side += 2 * SHOT_SPREAD;
        }
}

static void                         update_enemies(void)
{
    const int                       bottom = jo_tate_get_screen_height() / 2;
    enemy                           *e;
    register int                    k;
    register int                    s;

    for (JO_ZERO(k); k < MAX_ENEMIES; ++k)
    {
        e = &enemies[k];
        if (!e->m.alive)
            continue;
        ++e->age;
        e->m.y += e->m.vy;
        if (e->kind == FIGHTER)
            e->m.x = e->lane + FIGHTER_WEAVE * jo_sin_angle((jo_angle)(e->age * FIGHTER_WEAVE_SPEED));
        else
        {
            // (the gunship stops at the top of the screen, fires its 2 turrets, leaves)
            e->m.vy = e->m.y >= jo_int2fixed(GUNSHIP_STOP_Y) && e->age < GUNSHIP_LEAVE_TICKS ? 0 : GUNSHIP_SPEED;
            if (e->age % GUNSHIP_FIRE_TICKS == 0 && game_over == 0)
            {
                fire_bullet(e->m.x - jo_int2fixed(GUNSHIP_TURRET_X), e->m.y);
                fire_bullet(e->m.x + jo_int2fixed(GUNSHIP_TURRET_X), e->m.y);
            }
        }
        if (e->m.y > jo_int2fixed(bottom + jo_sprite_get_height(sprites + SPRITE_GUNSHIP)))
        {
            e->m.alive = false;
            continue;
        }
        for (JO_ZERO(s); s < MAX_SHOTS; ++s)
            if (shots[s].alive &&
                jo_hitbox_detection(sprites + SPRITE_SHOT, jo_fixed2int(shots[s].x), jo_fixed2int(shots[s].y),
                                    sprites + (e->kind == GUNSHIP ? SPRITE_GUNSHIP : SPRITE_FIGHTER),
                                    jo_fixed2int(e->m.x), jo_fixed2int(e->m.y)))
            {
                shots[s].alive = false;
                if (--e->life > 0)
                    continue;
                e->m.alive = false;
                score = JO_MIN(SCORE_DIGITS_MAX, score + (e->kind == GUNSHIP ? GUNSHIP_SCORE : FIGHTER_SCORE));
                explode(e->m.x, e->m.y);
                if (e->kind == GUNSHIP)
                {
                    explode(e->m.x - jo_int2fixed(GUNSHIP_TURRET_X), e->m.y);
                    explode(e->m.x + jo_int2fixed(GUNSHIP_TURRET_X), e->m.y);
                }
                break;
            }
    }
}

static void                         update_bullets(void)
{
    const jo_fixed                  half_width = jo_int2fixed(jo_tate_get_screen_width() / 2);
    const jo_fixed                  half_height = jo_int2fixed(jo_tate_get_screen_height() / 2);
    register int                    k;

    for (JO_ZERO(k); k < MAX_SHOTS; ++k)
        if (shots[k].alive && (shots[k].y -= SHOT_SPEED) < -half_height)
            shots[k].alive = false;
    for (JO_ZERO(k); k < MAX_BULLETS; ++k)
    {
        if (!bullets[k].alive)
            continue;
        bullets[k].x += bullets[k].vx;
        bullets[k].y += bullets[k].vy;
        if (JO_ABS(bullets[k].x) > half_width || JO_ABS(bullets[k].y) > half_height)
            bullets[k].alive = false;
        else if (ship.alive && ship_safe == 0 &&
                 jo_hitbox_detection_custom_boundaries(sprites + SPRITE_BULLET, jo_fixed2int(bullets[k].x),
                                                       jo_fixed2int(bullets[k].y), jo_fixed2int(ship.x),
                                                       jo_fixed2int(ship.y), SHIP_HIT_SIZE, SHIP_HIT_SIZE))
        {
            bullets[k].alive = false;
            explode(ship.x, ship.y);
            ship_safe = SHIP_SAFE_TICKS;
            if (--lives <= 0)
            {
                ship.alive = false;
                game_over = GAME_OVER_TICKS;
            }
        }
    }
    for (JO_ZERO(k); k < MAX_BOOMS; ++k)
        if (booms[k].alive && ++booms[k].age >= BOOM_FRAMES * BOOM_FRAME_TICKS)
            booms[k].alive = false;
}

static void                         tick(void)
{
    ++ticks;
    scroll += SEA_SPEED;
    if (ship.alive)
        steer();
    if (ship_safe > 0)
        --ship_safe;
    if (--wave_wait <= 0)
    {
        wave_wait = WAVE_TICKS;
        spawn_wave();
    }
    update_enemies();
    update_bullets();
    if (game_over > 0 && --game_over == 0)
        start_game();
    high_score = JO_MAX(high_score, score);
}

static void                         draw(void)
{
    const int                       margin_x = sea.width * sea.tile_size - jo_tate_get_screen_width();
    const int                       x = jo_fixed2int(ship.x) + jo_tate_get_screen_width() / 2;
    register int                    k;

    // The maps scroll up (the ship flies), and a little to the side with the ship (the clouds more)
    jo_tilemap_move_layer(&sea_view, margin_x * x / jo_tate_get_screen_width(), -jo_fixed2int(scroll));
    jo_tilemap_move_layer(&cloud_view, margin_x * x / jo_tate_get_screen_width() * 2 - margin_x / 2,
                          -jo_fixed2int(jo_fixed_mult(scroll, CLOUD_SPEED)) * 2);
    jo_tilemap_move_layer(&shadow_view, cloud_view.x + SHADOW_OFFSET_X, cloud_view.y + SHADOW_OFFSET_Y);
    for (JO_ZERO(k); k < MAX_ENEMIES; ++k)
        if (enemies[k].m.alive)
            jo_sprite_draw3D(sprites + (enemies[k].kind == GUNSHIP ? SPRITE_GUNSHIP + (ticks / FLAME_TICKS & 1) :
                                        SPRITE_FIGHTER + (ticks / PROPELLER_TICKS & 1)),
                             jo_fixed2int(enemies[k].m.x), jo_fixed2int(enemies[k].m.y), Z_ENEMY);
    if (ship.alive && (ship_safe / SHIP_BLINK_TICKS & 1) == 0)
    {
        jo_sprite_draw3D(sprites + SPRITE_JET + bank, jo_fixed2int(ship.x), jo_fixed2int(ship.y), Z_SHIP);
        jo_sprite_draw3D(sprites + SPRITE_FLAME + (ticks / FLAME_TICKS & 1), jo_fixed2int(ship.x),
                         jo_fixed2int(ship.y) + jo_sprite_get_height(sprites + SPRITE_JET) / 2, Z_SHIP);
    }
    for (JO_ZERO(k); k < MAX_SHOTS; ++k)
        if (shots[k].alive)
            jo_sprite_draw3D(sprites + SPRITE_SHOT, jo_fixed2int(shots[k].x), jo_fixed2int(shots[k].y), Z_SHOT);
    for (JO_ZERO(k); k < MAX_BULLETS; ++k)
        if (bullets[k].alive)
            jo_sprite_draw3D(sprites + SPRITE_BULLET, jo_fixed2int(bullets[k].x), jo_fixed2int(bullets[k].y), Z_BULLET);
    for (JO_ZERO(k); k < MAX_BOOMS; ++k)
        if (booms[k].alive)
            jo_sprite_draw3D(sprites + SPRITE_BOOM + booms[k].age / BOOM_FRAME_TICKS, booms[k].x, booms[k].y, Z_BOOM);
    jo_printf(1, 1, "SCORE %06d", score);
    jo_printf(17, 1, "HI %06d", high_score);
    jo_printf(1, 3, "SHIPS %d", lives);
    jo_printf(9, 20, game_over > 0 ? "GAME  OVER" : "          ");
    jo_printf(1, JO_DIV_BY_8(jo_tate_get_screen_height()) - 2, idle >= AUTOPILOT_TICKS ? "DEMO   C: TURN THE TV" : "                     ");
}

static void                         show_maps(void)
{
    jo_tilemap_show_layer(&sea, 0, JO_NBG1_SCREEN, true, &sea_view);
    jo_tilemap_show_layer(&clouds, 0, JO_NBG2_SCREEN, true, &cloud_view);
    jo_tilemap_show_layer(&shadows, 0, JO_NBG3_SCREEN, true, &shadow_view);
}

static void                         my_frame(void)
{
    register int                    k;

    // (the TV on its other side: the maps shown again, their tiles turned the other way)
    if (jo_is_pad1_key_down(JO_KEY_C))
    {
        jo_tate_set(jo_tate_get() == JO_TATE_LEFT ? JO_TATE_RIGHT : JO_TATE_LEFT);
        show_maps();
    }
    for (k = jo_core_get_frame_ticks(); k > 0; --k)
        tick();
    draw();
}

void                                jo_main(void)
{
    register int                    k;

    jo_core_init(JO_COLOR_Black);
    jo_tate_set(JO_TATE_LEFT);
    sprites = jo_sprite_add_pack("SHMUP.SPR");
    if (sprites < 0 || !jo_tilemap_load("SEA.JTM", &sea) || !jo_tilemap_load("CLOUDS.JTM", &clouds))
    {
        jo_core_run();
        return;
    }
    // (the shadows: the tiles of the clouds, in a palette of their own)
    shadows = clouds;
    jo_create_palette(&shadows.palette);
    for (k = 0; k < JO_PALETTE_MAX_COLORS; ++k)
        shadows.palette.data[k] = SHADOW_COLOR;
    show_maps();
    jo_core_set_screens_order(JO_NBG0_SCREEN, JO_SPRITE_SCREEN, JO_NBG2_SCREEN, JO_NBG3_SCREEN, JO_NBG1_SCREEN);
    jo_vdp2_enable_blend(JO_NBG2_SCREEN, CLOUD_BLEND);
    jo_vdp2_enable_blend(JO_NBG3_SCREEN, SHADOW_BLEND);
    start_game();
    jo_core_add_callback(my_frame);
    jo_core_run();
}

/*
** END OF FILE
*/
