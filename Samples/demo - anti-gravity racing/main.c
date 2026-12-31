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
** An anti-gravity race in 352 x 224 up to 60 frames per second (the race steps at 60 Hz whatever the frame rate): 4 ships,
** 3 laps, a loop, a corkscrew, a top hat, speed pads, a head-up display (its fonts drawn by program: HUDBIG.TGA, HUDSML.TGA, HUDCNT.TGA), the
** sounds of the turbine and of the hits (tools/sounds.py).
**
** - Everything is loaded from the CD, built by tools/make_assets.py: the track is a level (TRACK.JOL) of pieces drawn
**   by the scene of the engine on both CPUs, each piece a near model and a far one (jo_3d_scene_set_draw_distance());
**   the path of the track for the game (TRACK.BIN); the ship (SHIP.JOM; SHIPF.JOM far away, faded as the far pieces), its
**   shadow (SHADOW.JOM), the halo of its engine (FLARE.TGA).
** - The light of the track is baked in the gouraud colors of its corners: the sun of the dusk, the neon tubes of the walls
**   on the road, the glow of the pads, the lights of the gantries. The ships are textured and lit by the light of the
**   engine; their central engine has a halo (a billboard in screen doors), bigger with the speed.
** - The far pieces are in the colors of a palette (FAR.PAL): the VDP2 fades them into the sky and the ground
**   (jo_3d_scene_set_fade()), no time of the VDP1 nor of the CPU.
** - The ground and the sky are the 2 planes of the rotating screen of the VDP2: nothing for the VDP1.
** - The ships move in the frame of the track (a distance along it, an offset across): the walls, the pads and the
**   ranking are comparisons of numbers. A cushion of air under each ship: the bends of the road press it or let it fly.
** - The frame rate follows the VDP1 (JO_FRAMERATE_DYNAMIC in the makefile): an image is never shown half drawn.
**
** Pad: A accelerate, B brake, left/right steer, L/R turn harder to the left/right.
** Tests: -DDEMO_START_S=units, -DDEMO_FLYBY=units per frame (the camera along the track, the race stopped)
*/

#define SHIP_COUNT                  (4)             // The player and 3 opponents
#define PLAYER                      (0)
#define LAPS                        (3)
#define PAD_TEXTURES                (7)             // The textures of the pads and their halves (see tools/make_assets.py)
#define PAD_RAMP_FIRST              (2)
#define PAD_RAMP_LENGTH             (8)
#define PAD_RAMP_PERIOD             (3)             // Frames between 2 steps of the colors of the pads

#ifndef NEAR_DISTANCE
#define NEAR_DISTANCE               (700)           // Saturn units (10 cm): the near model of a piece of the track
#endif
#ifndef FADE_DISTANCE
#define FADE_DISTANCE               (1600)          // The far pieces fade into the sky from there (the VDP2)
#endif
#ifndef FAR_DISTANCE
#define FAR_DISTANCE                (2400)
#endif
#define VIEW_LEAST                  (900)           // The view distance is shortened down to this when the frames are
                                                        // heavy (the 3 distances above scaled together)
#define VIEW_POLYGONS_HIGH          (760)           // Polygons of a frame over which the view is shortened (60 images per
                                                    // second up to about 850: a margin)
#define VIEW_POLYGONS_LOW           (640)           // and under which it is lengthened again
#define FADE_RATIO_STEP             (4)             // The blend ratio of each level of the fade (out of 31)
#define LANE_WIDTH                  (60)            // Units: 4 lanes across the road
#define LANES                       (4)

#define SHIP_HALF_WIDTH             (12)            // Units (SHIP.JOM: tools/kite/KITE.obj x SHIP_SCALE of tools/make_assets.py)
#define SHIP_HALF_LENGTH            (25)
#define SHIP_RADIUS                 (30)
#define LIVERY_DARKEST              (8)             // Color levels (0 to 31): a darker color is not a color of the livery
#define GRID_FIRST                  (60)            // Units: the first row of the start behind the line
#define GRID_GAP                    (25)            // Units: 2.5 m between 2 ships of the start, one behind the other
#define GRID_ROW                    (SHIP_HALF_LENGTH * 2 + GRID_GAP)
#define SHIP_RIDE                   (8)             // Units: the center of the model over the road, at rest
#define MOTOR_Z                     (-18)           // The central engine at the back of the ship (units, in its frame)
#define FLARE_Z                     (MOTOR_Z - 3)   // Its halo just behind it: drawn over it
#define FLARE_DEPTH_BIAS            (-40)           // Units: the halo in front of the ship
#define FLARE_SCALE_REST            (JO_FIXED_1 / 6)        // The halo of a ship that stops
#define FLARE_SCALE_TOP             (JO_FIXED_1 * 2 / 5)    // at its top speed (bigger with a boost)
#define FLARE_SCALE_TOP_PLAYER      (FLARE_SCALE_TOP * 4 / 3)   // the halo of the player: the speed seen
#define FLARE_TURN_DEGREES          (1080)          // Degrees of the halo per turn of the lean of the ship: 3 times it
#define SHIP_OVER_SHADOW            (24)            // Units: the ship in front of its shadow (half of its length, see
                                                    // shadow_mesh() of tools/make_assets.py), its polygons sorted
#define SHIP_NEAREST                (40)            // Units: a ship nearer to the camera is not drawn (beside it, cut by the near plane)
#define SHIP_BOB_PHASE              (11)            // Frames between the bobs of 2 ships
#define PITCH_MOST                  (JO_DEG_TO_ANGLE(12))
#define SHIP_DEPTH_BIAS             (-12)           // The ships in front of the road under them (not of the slab of the
                                                    // road in front of them: the loop seen from outside)
#define ACCELERATION                (JO_FIXED_1 / 400)      // Units per step per step, then a part of the speed missing:
#define ACCELERATION_EASE           (170)                   // about 4 s to 3/4 of the top speed, 8 s to the top
#define TOP_SPEED                   (jo_int2fixed(14))      // Units per frame: 84 m/s
#define BOOST_SPEED                 (jo_int2fixed(19))
#define BRAKE                       (JO_FIXED_1 / 12)
#define DRAG                        (JO_FIXED_1 / 400)
#define STEER                       (JO_DEG_TO_ANGLE(0.9))   // The turn of the d-pad per step at rest
#define STEER_FAST                  (JO_DEG_TO_ANGLE(1.8))   // at top speed (a turn of 47 m at 84 m/s: 1.7 degrees per step)
#define STEER_EASE                  (2)             // Steps for the turn of the heading to follow the stick
#define ROLL_PER_TURN               (14)            // The lean: the turn of the heading per step x this
#define ROLL_EASE                   (8)
#define GRAVITY                     (JO_FIXED_1 / 40)   // Units per step per step: about 9 m/s/s at 60 steps per second
#define AIR_DRAG                    (JO_FIXED_1 / 60)
#define CUSHION_SPRING              (JO_FIXED_1 / 14)
#define CUSHION_DAMPING             (JO_FIXED_1 / 4)
#define CREST_HELD                  (JO_FIXED_1 / 300)  // A crest sharper than 30 m (radians per unit: the top of the top hat)
                                                        // holds the ship on the road as the loop does: no flight
#define HOVER_DEEPEST               (jo_int2fixed(4))
#define HOVER_HIGHEST               (jo_int2fixed(30))
#define HOVER_BOB                   (JO_FIXED_1 * 3 / 8)    // The idle bob of the cushion (units)
#define HOVER_BOB_SPEED             (JO_DEG_TO_ANGLE(3))    // per frame
#define PITCH_PER_LIFT              (JO_DEG_TO_ANGLE(3))    // The nose up per unit per step of rise
#define CAMERA_WALL_GAP             (SHIP_HALF_WIDTH * 2)   // The camera this far from the walls at least (a wall next to
                                                    // the camera: its quads huge, their textures slide)
#define CAMERA_BEHIND_LEAST         (SHIP_NEAREST + SHIP_HALF_LENGTH)   // Units along the track: the camera never nearer
                                                    // behind the ship (nearer, the ship is not drawn, see place_ship())
#define CAMERA_TURN_EASE            (5)             // Frames for the camera to turn behind the heading of the player
#define STEER_HARD                  (JO_DEG_TO_ANGLE(1.7))   // L, R: the tight turns
#define STEER_HARD_FAST             (JO_DEG_TO_ANGLE(2.8))
#define HEADING_MOST                (JO_DEG_TO_ANGLE(40))
#define HEADING_RETURN              (JO_FIXED_1 * 94 / 100)
#define ANGLE_PER_RADIAN            ((int)JO_RAD_TO_ANGLE(1))
#define CENTRIFUGAL                 (JO_FIXED_1 * 7 / 10)  // The outward push in a turn: speed^2 x curvature x this
#define WALL_SPEED_LOSS             (JO_FIXED_1 * 85 / 100)
#define SOUND_TURBINE_CHANNEL       (0)             // The turbine of the player: a loop (TURBINE.WAV, tools/sounds.py)
#define SOUND_HIT_CHANNEL           (1)             // The player hits a wall or a ship (HIT.WAV)
#define TURBINE_RATE_IDLE           (16000)         // Hz: its pitch at rest
#define TURBINE_RATE_TOP            (36000)         // at the speed of a boost
#define TURBINE_VOLUME_IDLE         (96)            // 0 to JO_MAX_AUDIO_VOLUME (0.75 dB less per step: 96 is -23 dB)
#define TURBINE_VOLUME_TOP          (112)
#define SOUND_HIT_LEAST             (108)           // The volume of a hit at rest, up to JO_MAX_AUDIO_VOLUME at the top speed
#define BOOST_FRAMES                (75)

#define AI_LOOK_AHEAD               (6)             // Samples: the curvature that sets the racing line
#define AI_LINE                     (jo_int2fixed(48))     // Units toward the inside of a turn, per unit of curvature x 1000
#define AI_STEER_GAIN               (JO_DEG_TO_ANGLE(1) / 4)
#define AI_PAD_LOOK                 (12)            // Samples: a pad this near is aimed at
#define AI_RUBBER                   (jo_int2fixed(800))    // A ship this far ahead of the player slows down, behind speeds up
#define AI_RUBBER_AHEAD             (97)            // % of its top speed: a little only, the ships spread in the race
#define AI_RUBBER_BEHIND            (102)
#define AI_TOP_SPEEDS               { 100, 95, 91, 87 }     // % of TOP_SPEED per ship (the player first)

#define CAMERA_BEHIND               (72)            // Units
#define CAMERA_HEIGHT               (22)
#define CAMERA_LOOK_AHEAD           (60)
#define CAMERA_LOOK_HEIGHT          (10)
#define CAMERA_UPRIGHT_LOW          (JO_FIXED_1 / 2)       // The camera follows the up of the track below this upright
#define CAMERA_UPRIGHT_HIGH         (JO_FIXED_1 * 9 / 10)  // and keeps the vertical of the world above it (the banked turns)
#ifndef FOV
#define FOV                         (90)
#endif
#define GROUND_SCALE                (20)            // Units per texel of the ground
#define GROUND_FAR_LIMIT            (8)
#define SKY_HORIZON                 (110)           // The row of the horizon in the sky image
#define SKY_PIXELS_PER_TURN         (4)             // x the width of the screen

#define BACK_COLOR                  JO_COLOR_RGB(196, 128, 96)     // The color behind the sky and the ground
#define LOAD_BAR_WIDTH              (200)           // Pixels: the loading bar in the middle of the screen
#define LOAD_BAR_HEIGHT             (4)
#define LOAD_BAR_Z                  (500)           // Depth of its rectangles (in front of the near clipping of the 3D)
#define LOAD_BAR_BACK               JO_COLOR_RGB(40, 40, 52)
#define LOAD_BAR_FILL               JO_COLOR_RGB(110, 235, 255)
#define LOAD_STEPS_AFTER            (3)             // Steps of the loading after the models of the track: ships, path, VDP2
#define COUNTDOWN_FRAMES            (180)
#define HUD_BIG_GLYPHS              "0123456789/GO!"        // The fonts of tools/hud.py (HUDBIG.TGA, HUDSML.TGA)
#define HUD_SMALL_GLYPHS            " 0123456789ABCDEFGHIJKLMNOPQRSTU\nVWXYZ./!-:"
#define HUD_BIG_W                   (16)
#define HUD_BIG_H                   (16)
#define HUD_SMALL_W                 (8)
#define HUD_SMALL_H                 (10)
#define HUD_BIG_SPACING             (-6)            // Pixels between 2 big glyphs (slanted: they overlap)
#define HUD_SMALL_SPACING           (-1)
#define HUD_Z                       (LOAD_BAR_Z)    // In front of the 3D (its depth bias, see draw_hud())
#define HUD_MARGIN                  (6)             // From the edges of the screen
#define HUD_SLANT                   (6)             // Pixels: the plates are parallelograms
#define HUD_PLATE_COLOR             JO_COLOR_RGB(8, 38, 22)
#define HUD_LINE_COLOR              JO_COLOR_RGB(90, 255, 140)
#define HUD_LINE_HEIGHT             (2)
#define HUD_LABEL_GAP               (4)             // Pixels between a label and its value
#define HUD_CORNER_W                (60)            // The plates of the position and of the lap
#define HUD_CORNER_H                (38)
#define HUD_SPEED_W                 (88)            // The plate of the speed
#define HUD_SPEED_H                 (36)
#define HUD_KMH_MOST                (999)
#define HUD_SPEED_DIGITS            (3)
#define HUD_BAR_SEGMENTS            (16)            // The bar of the speed
#define HUD_BAR_SEGMENT_W           (3)
#define HUD_BAR_GAP                 (1)
#define HUD_BAR_H                   (4)
#define HUD_BAR_OFF                 JO_COLOR_RGB(20, 60, 36)
#define HUD_BAR_LOW                 JO_COLOR_RGB(90, 255, 140)  // The segments from green to yellow
#define HUD_BAR_HIGH                JO_COLOR_RGB(230, 255, 90)
#define HUD_MIX_ONE                 (256)           // The whole of the second color (jo_color_mix())
#define HUD_COUNT_W                 (40)            // The countdown and GO! (HUDCNT.TGA: the big glyphs at their size)
#define HUD_COUNT_H                 (48)
#define HUD_COUNT_SPACING           (-12)
#define HUD_BLINK_FRAMES            (32)
#define HUD_RESULT_LINE             (2 * HUD_SMALL_H)
#define RESULTS_FRAMES              (420)
#define FRAMES_PER_SECOND           (60)
#define STEPS_MOST                  (4)             // Steps of the race in a frame at most (a slow frame: the loading)
#define KMH_PER_UNIT_FRAME          (216)           // x 10: units per frame -> km/h
#define KMH_DIVIDER                 (10)

typedef struct
{
    unsigned short          sample;
    unsigned char           first_lane;
    unsigned char           last_lane;
    unsigned char           reserved[4];
}                           track_pad;

typedef struct
{
    jo_fixed                s;              // Along the track (units)
    jo_fixed                x;              // Across, from the center line (units, right > 0)
    jo_fixed                speed;          // Units per frame
    jo_angle                heading;        // From the direction of the track (right > 0)
    int                     lap;
    int                     boost;
    jo_fixed                top_speed;
    jo_fixed                line;           // AI: the offset aimed at
    int                     finish_frame;
    int                     place;
    int                     yaw_rate;       // The turn of the heading per step (jo_angle): the steering eases in and out
    jo_fixed                roll;           // The lean of the ship in its turns (jo_angle, 16.16)
    jo_fixed                hover;          // Height over its rest height (units): the cushion of air, the jumps
    jo_fixed                hover_speed;    // Units per step
}                           ship;


static jo_color             *pad_luts[PAD_TEXTURES];
static jo_palette           far_palette;
static jo_pos3D_fixed       camera_eye;
static jo_3d_model          *ship_model;
static jo_3d_model          *shadow_model;
static jo_3d_model          *ship_far_model;        // Beyond the start of the fade: in the colors of the far palette
static int                  flare_sprite;
static jo_font              *hud_big;
static jo_font              *hud_small;
static jo_font              *hud_count;
// (the colors of the ships: the yellow and the orange of the model become the color of each ship, the same textures)
static const jo_color       livery_colors[SHIP_COUNT] = { 0, JO_COLOR_RGB(230, 40, 40), JO_COLOR_RGB(60, 210, 80),
                                                          JO_COLOR_RGB(70, 120, 255) };
static jo_3d_model_livery   liveries[SHIP_COUNT];
static int                  track_models;   // The models of the level of the track (the loading bar)
static jo_palette           vdp2_palette;
static jo_rail              rail;           // The center line of the track (TRACK.BIN)
static const track_pad      *pads;
static int                  pad_count;
static jo_fixed             half_width;
static jo_fixed             *curvature;     // Per sample: the turn (radians per unit, 16.16), right > 0
static jo_fixed             *bend;          // Per sample: the bend of the road up (radians per unit, 16.16): a dip > 0, a crest < 0
static jo_fixed             *crest;         // Per sample: the bend of the road in the vertical (a crest > 0: the forward goes down)
static int                  camera_heading; // The heading of the camera (jo_angle, from the track), following the player softly
static ship                 ships[SHIP_COUNT];
static jo_sound             turbine_sound;
static jo_sound             hit_sound;
static int                  frame_count;
static int                  race_frame;     // Frames since the start (negative: the countdown)
static bool                 started;        // START pressed: the countdown, then the race
static bool                 race_over;
static int                  over_frame;

/*
** The track
*/

static bool                 load_track(void)
{
    unsigned char           *data;
    int                     len;
    int                     i;
    int                     j;

    data = (unsigned char *)jo_fs_read_file("TRACK.BIN", &len);
    if (data == JO_NULL || jo_memcmp(data, "JTRK", 4) != 0)
        return (false);
    jo_rail_init(&rail, (const jo_rail_frame *)(data + 20), (data[6] << 8) | data[7], *(const jo_fixed *)(data + 12));
    pad_count = (data[8] << 8) | data[9];
    half_width = *(const jo_fixed *)(data + 16);
    pads = (const track_pad *)(rail.frames + rail.count);
    curvature = (jo_fixed *)jo_malloc(rail.count * sizeof(jo_fixed));
    bend = (jo_fixed *)jo_malloc(rail.count * sizeof(jo_fixed));
    crest = (jo_fixed *)jo_malloc(rail.count * sizeof(jo_fixed));
    if (curvature == JO_NULL || bend == JO_NULL || crest == JO_NULL)
        return (false);
    // (the turn from a sample to the next one: the forward of the next one on the right of this one, per unit)
    for (JO_ZERO(i); i < rail.count; ++i)
    {
        j = i + 1 >= rail.count ? 0 : i + 1;
        curvature[i] = jo_rail_turn(&rail, i, &rail.frames[i].right);
        bend[i] = jo_rail_turn(&rail, i, &rail.frames[i].up);
        crest[i] = jo_fixed_div(rail.frames[j].fwd.y - rail.frames[i].fwd.y, rail.step);
    }
    return (true);
}

/*
** The ships
*/

static void                 place_ships(void)
{
    static const int        top_speeds[SHIP_COUNT] = AI_TOP_SPEEDS;
    int                     i;

    for (JO_ZERO(i); i < SHIP_COUNT; ++i)
    {
        ships[i].s = jo_rail_wrap(&rail, -jo_int2fixed(GRID_FIRST + (SHIP_COUNT - 1 - i) / 2 * GRID_ROW));
        ships[i].x = (i & 1) ? jo_int2fixed(LANE_WIDTH) : -jo_int2fixed(LANE_WIDTH);
        ships[i].speed = 0;
        ships[i].heading = 0;
        ships[i].lap = -1;
        ships[i].boost = 0;
        ships[i].top_speed = TOP_SPEED * top_speeds[i] / 100;
        ships[i].line = ships[i].x;
        ships[i].finish_frame = 0;
        ships[i].yaw_rate = 0;
        ships[i].roll = 0;
        ships[i].hover = 0;
        ships[i].hover_speed = 0;
        ships[i].place = i + 1;
    }
#ifdef DEMO_START_S
    ships[PLAYER].s = jo_int2fixed(DEMO_START_S);
#endif
    race_frame = -COUNTDOWN_FRAMES;
    started = false;
    race_over = false;
}

static jo_fixed             progress(const ship * const sh)
{
    return (sh->lap * (rail.length >> 8) + (sh->s >> 8));
}

static void                 touch_pads(ship * const sh)
{
    int                     sample;
    int                     lane;
    int                     i;

    sample = jo_rail_sample(&rail, sh->s);
    lane = jo_fixed2int(sh->x + half_width) / LANE_WIDTH;
    for (JO_ZERO(i); i < pad_count; ++i)
    {
        if (sample < pads[i].sample || sample > pads[i].sample + 1 || lane < pads[i].first_lane || lane > pads[i].last_lane)
            continue;
        sh->boost = BOOST_FRAMES;
    }
}

/** @brief The steering of the AI: the racing line, the pads ahead */
static int                  ai_steer(ship * const sh, const int owner)
{
    int                     sample;
    int                     i;
    int                     k;
    jo_fixed                ahead;
    jo_fixed                aim;
    jo_fixed                error;

    sample = jo_rail_sample(&rail, sh->s);
    ahead = 0;
    for (i = 1; i <= AI_LOOK_AHEAD; ++i)
        ahead += curvature[(sample + i) % rail.count];
    aim = -jo_fixed_mult(ahead, AI_LINE) * 1000 / AI_LOOK_AHEAD;
    for (JO_ZERO(i); i < pad_count; ++i)
    {
        k = pads[i].sample - sample;
        if (k < 0)
            k += rail.count;
        if (k > AI_PAD_LOOK)
            continue;
        aim = jo_int2fixed((pads[i].first_lane + pads[i].last_lane + 1) * LANE_WIDTH / 2) - half_width;
        aim += jo_int2fixed(((owner * 7) % 5 - 2) * 2);
        break;
    }
    aim = JO_MIN(JO_MAX(aim, -half_width + jo_int2fixed(SHIP_HALF_WIDTH * 2)), half_width - jo_int2fixed(SHIP_HALF_WIDTH * 2));
    sh->line += (aim - sh->line) / 8;
    error = sh->line - sh->x;
    return (JO_MIN(JO_MAX(jo_fixed2int(error) * AI_STEER_GAIN - (int)sh->heading / 3, -(int)HEADING_MOST), (int)HEADING_MOST));
}

/** @brief A share (16.16, 0 to JO_FIXED_1) of the speed of a boost */
static jo_fixed             speed_share(const ship * const sh)
{
    return (jo_fixed_div(JO_MIN(sh->speed, BOOST_SPEED), BOOST_SPEED));
}

/** @brief The sound of a hit of the player (a ship, a wall) on its channel, louder with the speed, not again while it plays */
static void                 play_hit(const ship * const sh)
{
    if (jo_audio_is_channel_playing(SOUND_HIT_CHANNEL))
        return;
    jo_audio_play_sound_on_channel(&hit_sound, SOUND_HIT_CHANNEL);
    jo_audio_set_channel_volume(SOUND_HIT_CHANNEL, (unsigned char)(SOUND_HIT_LEAST + jo_fixed2int(jo_fixed_mult(speed_share(sh),
                                                                        jo_int2fixed(JO_MAX_AUDIO_VOLUME - SOUND_HIT_LEAST)))));
}

/** @brief The turbine of the player: higher and louder with the speed */
static void                 update_turbine(void)
{
    const jo_fixed          share = speed_share(&ships[PLAYER]);

    jo_audio_set_channel_sample_rate(SOUND_TURBINE_CHANNEL, (unsigned int)(TURBINE_RATE_IDLE +
                                     jo_fixed2int(jo_fixed_mult(share, jo_int2fixed(TURBINE_RATE_TOP - TURBINE_RATE_IDLE)))));
    jo_audio_set_channel_volume(SOUND_TURBINE_CHANNEL, (unsigned char)(TURBINE_VOLUME_IDLE +
                                jo_fixed2int(jo_fixed_mult(share, jo_int2fixed(TURBINE_VOLUME_TOP - TURBINE_VOLUME_IDLE)))));
}

/** @brief A turn of the d-pad per step for the speed of a ship: from at_rest to at_top (top speed) */
static int                  steer_at_speed(const ship * const sh, const int at_rest, const int at_top)
{
    return (at_rest + jo_fixed2int(jo_fixed_mult(jo_fixed_div(JO_MIN(sh->speed, TOP_SPEED), TOP_SPEED), jo_int2fixed(at_top - at_rest))));
}

/** @brief The cushion of air of a ship: a spring under it, the gravity above it, the road that bends under it (a dip presses
 *  it down, a crest lets it fly); its lean in the turns */
static void                 float_ship(ship * const sh, const int sample)
{
    jo_fixed                push;

    // (a dip presses it; a crest lets it fly by the bend of the road in the vertical only, as much as the road is upright:
    // a turn seen from the road on its side (the corkscrew) is not a crest for the ship held on it)
    if (bend[sample] >= 0)
        push = -jo_fixed_mult(jo_fixed_mult(sh->speed, sh->speed), bend[sample]);
    else
        push = crest[sample] > CREST_HELD ? 0 :
               jo_fixed_mult(jo_fixed_mult(jo_fixed_mult(sh->speed, sh->speed), JO_MAX(crest[sample], 0)), JO_MAX(-rail.frames[sample].up.y, 0));
    if (sh->hover > 0)
        push -= GRAVITY + jo_fixed_mult(sh->hover_speed, AIR_DRAG);
    else
        push -= jo_fixed_mult(sh->hover, CUSHION_SPRING) + jo_fixed_mult(sh->hover_speed, CUSHION_DAMPING);
    sh->hover_speed += push;
    sh->hover += sh->hover_speed;
    if (sh->hover < -HOVER_DEEPEST)
    {
        sh->hover = -HOVER_DEEPEST;
        sh->hover_speed = 0;
    }
    else if (sh->hover > HOVER_HIGHEST)
    {
        sh->hover = HOVER_HIGHEST;
        sh->hover_speed = JO_MIN(sh->hover_speed, 0);
    }
    sh->roll += (jo_int2fixed(sh->yaw_rate) * ROLL_PER_TURN - sh->roll) / ROLL_EASE;
}

static void                 drive(ship * const sh, const int owner)
{
    jo_fixed                target;
    jo_fixed                ds;
    jo_fixed                dx;
    jo_fixed                limit;
    int                     steer;
    bool                    thrust;
    bool                    brake;
    int                     wanted;
    int                     sample;

    steer = 0;
    thrust = true;
    brake = false;
    if (owner == PLAYER)
    {
        thrust = jo_is_pad1_key_pressed(JO_KEY_A) || jo_is_pad1_key_pressed(JO_KEY_UP);
        brake = jo_is_pad1_key_pressed(JO_KEY_B) || jo_is_pad1_key_pressed(JO_KEY_DOWN);
        // (the ship keeps its direction in the world: faster, the d-pad turns it faster, as fast as the tightest turn of
        // the track at top speed)
        if (jo_is_pad1_key_pressed(JO_KEY_L) || jo_is_pad1_key_pressed(JO_KEY_R))
            steer = steer_at_speed(sh, STEER_HARD, STEER_HARD_FAST);
        else if (jo_is_pad1_key_pressed(JO_KEY_LEFT) || jo_is_pad1_key_pressed(JO_KEY_RIGHT))
            steer = steer_at_speed(sh, STEER, STEER_FAST);
        if (jo_is_pad1_key_pressed(JO_KEY_L) || (!jo_is_pad1_key_pressed(JO_KEY_R) && jo_is_pad1_key_pressed(JO_KEY_LEFT)))
            steer = -steer;
    }
    else
    {
        wanted = ai_steer(sh, owner);
        steer = JO_MIN(JO_MAX(wanted - (int)sh->heading, -(int)STEER_HARD), (int)STEER_HARD);
    }
    if (race_frame < 0 || sh->finish_frame > 0)
        thrust = sh->finish_frame > 0;
    if (race_frame < 0)
        return;
    target = sh->boost > 0 ? BOOST_SPEED : sh->top_speed;
    if (owner != PLAYER)
    {
        if (progress(sh) > progress(&ships[PLAYER]) + (AI_RUBBER >> 8))
            target = target * AI_RUBBER_AHEAD / 100;
        else if (progress(sh) < progress(&ships[PLAYER]) - (AI_RUBBER >> 8))
            target = target * AI_RUBBER_BEHIND / 100;
    }
    if (thrust && sh->speed < target)
        sh->speed += JO_MIN(ACCELERATION + (target - sh->speed) / ACCELERATION_EASE, target - sh->speed);
    else if (brake)
        sh->speed = JO_MAX(0, sh->speed - BRAKE);
    else
        sh->speed -= jo_fixed_mult(sh->speed, DRAG) + (sh->speed > target ? (sh->speed - target) / 30 : 0);
    if (sh->boost > 0)
        --sh->boost;
    sh->yaw_rate += (steer - sh->yaw_rate) / STEER_EASE;
    sh->heading = (jo_angle)JO_MIN(JO_MAX((int)(short)sh->heading + sh->yaw_rate, -(int)HEADING_MOST), (int)HEADING_MOST);
    ds = jo_fixed_mult(sh->speed, jo_cos_angle(sh->heading));
    dx = jo_fixed_mult(sh->speed, jo_sin_angle(sh->heading));
    sample = jo_rail_sample(&rail, sh->s);
    if (owner == PLAYER)
    {
        // (the ship keeps its direction in the world: the track turns under it, the pad steers it in the turns)
        sh->heading = (jo_angle)JO_MIN(JO_MAX((int)(short)sh->heading - jo_fixed2int(jo_fixed_mult(curvature[sample], ds) * ANGLE_PER_RADIAN),
                                              -(int)HEADING_MOST), (int)HEADING_MOST);
    }
    else
    {
        if (steer == 0)
            sh->heading = (jo_angle)(short)jo_fixed2int(jo_fixed_mult(jo_int2fixed((short)sh->heading), HEADING_RETURN));
        // (the turn pushes outward: a turn to the right pushes to the left)
        dx -= jo_fixed_mult(jo_fixed_mult(jo_fixed_mult(sh->speed, sh->speed), curvature[sample]), CENTRIFUGAL);
    }
    sh->x += dx;
    sh->s += ds;
    if (sh->s >= rail.length)
    {
        sh->s -= rail.length;
        ++sh->lap;
        if (sh->lap >= LAPS && sh->finish_frame == 0)
            sh->finish_frame = race_frame;
    }
    limit = half_width - jo_int2fixed(SHIP_HALF_WIDTH);
    if (sh->x > limit || sh->x < -limit)
    {
        sh->x = sh->x > 0 ? limit : -limit;
        sh->heading = (jo_angle)(-(short)sh->heading / 2);
        if (owner == PLAYER)
            play_hit(sh);
        sh->speed = jo_fixed_mult(sh->speed, WALL_SPEED_LOSS);
    }
    float_ship(sh, sample);
    touch_pads(sh);
}

static void                 collide_ships(void)
{
    int                     a;
    int                     b;
    jo_fixed                ds;
    jo_fixed                dx;
    jo_fixed                push;

    for (JO_ZERO(a); a < SHIP_COUNT; ++a)
        for (b = a + 1; b < SHIP_COUNT; ++b)
        {
            ds = ships[b].s - ships[a].s;
            if (ds > rail.length / 2)
                ds -= rail.length;
            else if (ds < -rail.length / 2)
                ds += rail.length;
            dx = ships[b].x - ships[a].x;
            if (JO_ABS(ds) >= jo_int2fixed(SHIP_HALF_LENGTH * 2) || JO_ABS(dx) >= jo_int2fixed(SHIP_HALF_WIDTH * 2))
                continue;
            push = (jo_int2fixed(SHIP_HALF_WIDTH * 2) - JO_ABS(dx)) / 2;
            if (dx < 0)
                push = -push;
            ships[a].x -= push;
            ships[b].x += push;
            if (a == PLAYER || b == PLAYER)
                play_hit(&ships[PLAYER]);
            if (ds > 0)
                ships[a].speed = ships[a].speed * 97 / 100;
            else
                ships[b].speed = ships[b].speed * 97 / 100;
        }
}

static void                 rank_ships(void)
{
    int                     i;
    int                     k;
    int                     place;

    for (JO_ZERO(i); i < SHIP_COUNT; ++i)
    {
        place = 1;
        for (JO_ZERO(k); k < SHIP_COUNT; ++k)
        {
            if (k == i)
                continue;
            if (ships[k].finish_frame > 0 && ships[i].finish_frame > 0)
            {
                if (ships[k].finish_frame < ships[i].finish_frame)
                    ++place;
            }
            else if (ships[k].finish_frame > 0 || progress(&ships[k]) > progress(&ships[i]))
                ++place;
        }
        ships[i].place = place;
    }
}

/*
** Drawing
*/

/** @brief The frame of a ship: on the track, turned by its heading */
static void                 ship_frame(const ship * const sh, jo_rail_frame * const f)
{
    jo_rail_frame           t;

    jo_rail_frame_at(&rail, sh->s, &t);
    jo_rail_point(&t, sh->x, 0, &f->pos);
    jo_vector_fixed_turn_axes(&t.fwd, &t.right, sh->heading, &f->fwd, &f->right);
    f->up = t.up;
}

/** @brief Place the matrix on a ship over the road and draw its shadow under it (screen doors, sorted on its nearest
 *  corner: in front of the road; the ship drawn next: SHIP_OVER_SHADOW in front of it), its depth in the view, false if
 *  the ship is not seen */
static bool                 place_ship(const int i, jo_fixed * const depth)
{
    jo_rail_frame           f;
    jo_pos3D_fixed          down;
    jo_pos3D_fixed          view;

    ship_frame(&ships[i], &f);
    jo_3d_transform_point(&f.pos, &view);
    if (view.z < jo_int2fixed(SHIP_NEAREST) || !jo_3d_is_sphere_visible(&view, jo_int2fixed(SHIP_RADIUS), jo_int2fixed(jo_3d_scene_get_draw_distance())))
        return (false);
    down.x = -f.up.x;
    down.y = -f.up.y;
    down.z = -f.up.z;
    jo_3d_place_matrix(&f.pos, (const jo_pos3D_fixed *)&f.right, &down, (const jo_pos3D_fixed *)&f.fwd);
    *depth = view.z;
    if (view.z <= jo_int2fixed(jo_3d_scene_get_fade()))
        jo_3d_mesh_draw(shadow_model->mesh);
    jo_3d_translate_matrix_fixed(0, -(jo_int2fixed(SHIP_RIDE) + ships[i].hover + jo_fixed_mult(HOVER_BOB, jo_sin_angle((jo_angle)((frame_count + i * SHIP_BOB_PHASE) * HOVER_BOB_SPEED)))), 0);
    jo_3d_rotate_matrix_angle_z((jo_angle)jo_fixed2int(ships[i].roll));
    jo_3d_rotate_matrix_angle_x((jo_angle)JO_MIN(JO_MAX(jo_fixed2int(ships[i].hover_speed * PITCH_PER_LIFT), -(int)PITCH_MOST), (int)PITCH_MOST));
    return (true);
}

/** @brief A color of the livery of the model: yellow to orange, bright enough */
static bool                 is_livery_color(const jo_color color)
{
    int                     r;
    int                     g;
    int                     b;

    r = JO_COLOR_SATURN_GET_R(color);
    g = JO_COLOR_SATURN_GET_G(color);
    b = JO_COLOR_SATURN_GET_B(color);
    return ((color & JO_COLOR_SATURN_MSB) && r >= LIVERY_DARKEST && r >= g && g >= b && r - b >= r / 2);
}

/** @brief The liveries of the ships (the player: the colors of the model) */
static bool                 make_liveries(void)
{
    int                     i;

    for (i = 1; i < SHIP_COUNT; ++i)
        if (!jo_3d_model_make_livery(ship_model, &liveries[i], livery_colors[i], is_livery_color))
            return (false);
    return (true);
}

/** @brief The ships, their shadows and the halos of their engines (bigger with the speed) */
static void                 draw_ships(void)
{
    jo_fixed                depth;
    int                     i;

    jo_3d_set_depth_bias(SHIP_DEPTH_BIAS);
    for (JO_ZERO(i); i < SHIP_COUNT; ++i)
    {
        JO_ZERO(depth);
        jo_3d_push_matrix();
        if (place_ship(i, &depth) && depth > jo_int2fixed(jo_3d_scene_get_fade()))
        {
            // (faded into the sky by the VDP2 as the far pieces of the track, see jo_3d_scene_set_fade())
            jo_3d_set_mesh_fade_level(ship_far_model->mesh, JO_MIN(1 + (jo_fixed2int(depth) - jo_3d_scene_get_fade()) * JO_3D_FADE_FINE_LEVELS /
                                                                     JO_MAX(jo_3d_scene_get_draw_distance() - jo_3d_scene_get_fade(), 1), JO_3D_FADE_FINE_LEVELS));
            jo_3d_mesh_draw(ship_far_model->mesh);
        }
        else if (depth > 0)
        {
            if (i == PLAYER)
                jo_3d_model_take_off_livery(ship_model, &liveries[PLAYER + 1]);
            else
                jo_3d_model_wear_livery(ship_model, &liveries[i]);
            jo_3d_set_depth_bias(SHIP_DEPTH_BIAS - SHIP_OVER_SHADOW);
            jo_3d_mesh_draw(ship_model->mesh);
            // (in front of the ship)
            jo_3d_set_depth_bias(SHIP_DEPTH_BIAS + FLARE_DEPTH_BIAS);
            jo_sprite_enable_screen_doors_filter();
            jo_sprite_change_sprite_scale_fixed(FLARE_SCALE_REST + jo_fixed_mult(jo_fixed_div(ships[i].speed, TOP_SPEED),
                                                                                 (i == PLAYER ? FLARE_SCALE_TOP_PLAYER : FLARE_SCALE_TOP) - FLARE_SCALE_REST));
            jo_3d_draw_billboard_rotated(flare_sprite, 0, 0, FLARE_Z, jo_fixed2int(ships[i].roll) * FLARE_TURN_DEGREES / JO_ANGLE_TURN);
            jo_sprite_restore_sprite_scale();
            jo_sprite_disable_screen_doors_filter();
            jo_3d_set_depth_bias(SHIP_DEPTH_BIAS);
        }
        jo_3d_pop_matrix();
    }
    jo_3d_model_take_off_livery(ship_model, &liveries[PLAYER + 1]);
    jo_3d_set_depth_bias(0);
}

/** @brief The camera behind the player: the vertical of the world on the track, the up of the track in the loop */
static void                 update_camera(void)
{
    jo_rail_frame           ahead;
    jo_rail_frame           behind;
    jo_pos3D_fixed          target;
    jo_vector_fixed         v;
    jo_vector_fixed         fwd;
    jo_vector_fixed         down;
    jo_vector_fixed         right;
    jo_fixed                upright;
    jo_fixed                t;
    jo_fixed                d;
    jo_angle                yaw;
    jo_fixed                sn;
    jo_fixed                cs;
    jo_fixed                behind_distance;
    jo_fixed                behind_along;
    jo_fixed                across;
    jo_fixed                wall;
    int                     horizon;
    int                     sky_y;

    // (in the axis of the ship, behind it and looking along it: the camera turns with the ship, a little late. Slid
    // inside when the axis meets a wall, never so near behind that the ship is not drawn)
    camera_heading += ((int)(short)ships[PLAYER].heading - camera_heading) / CAMERA_TURN_EASE;
    jo_sincos_angle((jo_angle)camera_heading, &sn, &cs);
    behind_distance = jo_int2fixed(CAMERA_BEHIND);
    behind_along = JO_MAX(jo_fixed_mult(behind_distance, cs), jo_int2fixed(CAMERA_BEHIND_LEAST));
    wall = half_width - jo_int2fixed(CAMERA_WALL_GAP);
    across = JO_MIN(JO_MAX(ships[PLAYER].x - jo_fixed_mult(behind_distance, sn), -wall), wall);
    jo_rail_frame_at(&rail, ships[PLAYER].s - behind_along, &behind);
    jo_rail_frame_at(&rail, ships[PLAYER].s + jo_fixed_mult(jo_int2fixed(CAMERA_LOOK_AHEAD), cs), &ahead);
    jo_rail_point(&behind, across, jo_int2fixed(CAMERA_HEIGHT) + ships[PLAYER].hover / 2, &camera_eye);
    jo_rail_point(&ahead, ships[PLAYER].x + jo_fixed_mult(jo_int2fixed(CAMERA_LOOK_AHEAD), sn), jo_int2fixed(CAMERA_LOOK_HEIGHT), &target);
    v.x = target.x - camera_eye.x;
    v.y = target.y - camera_eye.y;
    v.z = target.z - camera_eye.z;
    jo_vector_fixed_normalize(&v, &fwd);
    // (the down of the camera: the down of the world while the track is near upright, the down of the track beyond)
    upright = -behind.up.y;
    t = JO_MIN(JO_MAX(jo_fixed_div(upright - CAMERA_UPRIGHT_LOW, CAMERA_UPRIGHT_HIGH - CAMERA_UPRIGHT_LOW), 0), JO_FIXED_1);
    v.x = -jo_fixed_mult(behind.up.x, JO_FIXED_1 - t);
    v.y = -jo_fixed_mult(behind.up.y, JO_FIXED_1 - t) + t;
    v.z = -jo_fixed_mult(behind.up.z, JO_FIXED_1 - t);
    d = jo_vector_fixed_dot(&v, &fwd);
    v.x -= jo_fixed_mult(d, fwd.x);
    v.y -= jo_fixed_mult(d, fwd.y);
    v.z -= jo_fixed_mult(d, fwd.z);
    jo_vector_fixed_normalize(&v, &down);
    jo_vector_fixed_cross(&down, &fwd, &right);
    jo_3d_look_from_axes(&camera_eye, (const jo_pos3D_fixed *)&right, (const jo_pos3D_fixed *)&down, (const jo_pos3D_fixed *)&fwd);
    jo_3d_light_fixed(jo_float2fixed(0.52f), jo_float2fixed(0.55f), jo_float2fixed(0.65f));
    yaw = (jo_angle)jo_atan2_fixed(fwd.x, fwd.z);
    horizon = jo_3d_get_horizon_y(&fwd);
    sky_y = jo_fixed2int(jo_fixed_mult(jo_int2fixed(SKY_HORIZON - horizon), t) -
                         jo_fixed_mult(jo_int2fixed(jo_core_get_screen_height()), JO_FIXED_1 - t));
    jo_vdp2_draw_rbg0_plane_b_flat((int)(yaw * jo_core_get_screen_width() * SKY_PIXELS_PER_TURN / JO_ANGLE_TURN), sky_y);
}

static void                 draw_ground(void)
{
    jo_3d_push_matrix();
    {
        jo_3d_rotate_matrix(90, 0, 0);
        jo_3d_set_scale(GROUND_SCALE, GROUND_SCALE, GROUND_SCALE);
        jo_vdp2_draw_rbg0_plane_a(true);
    }
    jo_3d_pop_matrix();
}

static void                 turn_pad_colors(void)
{
    int                     t;

    if (frame_count % PAD_RAMP_PERIOD != 0)
        return;
    // (the ramp turned toward its first color: the first rows of the texture are ahead, the chevrons run forward)
    for (JO_ZERO(t); t < PAD_TEXTURES; ++t)
        if (pad_luts[t] != JO_NULL)
            jo_color_cycle(&pad_luts[t][PAD_RAMP_FIRST], PAD_RAMP_LENGTH);
}

/** @brief A parallelogram of one color (its top edge shifted right by slant), from the top left of the screen */
static void                 hud_quad(const int x, const int y, const int w, const int h, const int slant, const jo_color color)
{
    jo_pos2D_fixed          p[4];

    p[0].x = jo_int2fixed(x + slant);
    p[0].y = jo_int2fixed(y);
    p[1].x = jo_int2fixed(x + w - 1);
    p[1].y = jo_int2fixed(y);
    p[2].x = jo_int2fixed(x + w - 1 - slant);
    p[2].y = jo_int2fixed(y + h - 1);
    p[3].x = jo_int2fixed(x);
    p[3].y = jo_int2fixed(y + h - 1);
    jo_sprite_draw_color_4p_fixed(p, color, jo_int2fixed(HUD_Z), false);
}

/** @brief A plate of the head-up display: dark, see-through (screen doors), a green line at its bottom */
static void                 hud_plate(const int x, const int y, const int w, const int h)
{
    jo_sprite_enable_screen_doors_filter();
    hud_quad(x, y, w, h, HUD_SLANT, HUD_PLATE_COLOR);
    jo_sprite_disable_screen_doors_filter();
    hud_quad(x, y + h - HUD_LINE_HEIGHT, w - HUD_SLANT, HUD_LINE_HEIGHT, 0, HUD_LINE_COLOR);
}

/** @brief A plate with a label and a fraction (the position, the lap) */
static void                 hud_counter(const int x, const char * const label, const int value, const int count)
{
    hud_plate(x, HUD_MARGIN, HUD_CORNER_W, HUD_CORNER_H);
    jo_font_printf(hud_small, x + HUD_SLANT * 2, HUD_MARGIN + HUD_LINE_HEIGHT * 2, 1.0f, "%s", label);
    jo_font_printf(hud_big, x + HUD_SLANT * 2, HUD_MARGIN + HUD_LINE_HEIGHT * 2 + HUD_SMALL_H + HUD_LABEL_GAP, 1.0f, "%d/%d", value, count);
}

/** @brief The head-up display: the position and the lap in the top corners, the speed (digits and a bar) at the bottom
 *  right, the start and the results in the middle; fonts and colored polygons in front of the 3D */
static void                 draw_hud(void)
{
    const ship              *p;
    const int               cx = jo_core_get_screen_width() / 2;
    const int               cy = jo_core_get_screen_height() / 2;
    int                     lit;
    int                     x;
    int                     y;
    int                     k;
    int                     i;

    p = &ships[PLAYER];
    jo_3d_set_depth_bias(-HUD_Z);
    hud_counter(HUD_MARGIN, "POS", p->place, SHIP_COUNT);
    hud_counter(jo_core_get_screen_width() - HUD_MARGIN - HUD_CORNER_W, "LAP", JO_MIN(JO_MAX(p->lap + 1, 1), LAPS), LAPS);
    // (the speed, bottom right: the bar, the digits, the unit)
    x = jo_core_get_screen_width() - HUD_MARGIN - HUD_SPEED_W;
    y = jo_core_get_screen_height() - HUD_MARGIN - HUD_SPEED_H;
    hud_plate(x, y, HUD_SPEED_W, HUD_SPEED_H);
    lit = jo_fixed2int(jo_fixed_mult(jo_fixed_div(JO_MIN(p->speed, BOOST_SPEED), BOOST_SPEED), jo_int2fixed(HUD_BAR_SEGMENTS)));
    for (JO_ZERO(k); k < HUD_BAR_SEGMENTS; ++k)
        hud_quad(x + HUD_SLANT * 2 + k * (HUD_BAR_SEGMENT_W + HUD_BAR_GAP), y + HUD_LINE_HEIGHT * 3,
                 HUD_BAR_SEGMENT_W + HUD_BAR_H / 3, HUD_BAR_H, HUD_BAR_H / 3,
                 k < lit ? jo_color_mix(HUD_BAR_LOW, HUD_BAR_HIGH, k * HUD_MIX_ONE / (HUD_BAR_SEGMENTS - 1)) : HUD_BAR_OFF);
    jo_font_printf(hud_big, x + HUD_SLANT * 2, y + HUD_LINE_HEIGHT * 3 + HUD_BAR_H + HUD_LABEL_GAP, 1.0f, "%3d",
                   JO_MIN(jo_fixed2int(p->speed * KMH_PER_UNIT_FRAME / KMH_DIVIDER), HUD_KMH_MOST));
    jo_font_printf(hud_small, x + HUD_SLANT * 2 + HUD_SPEED_DIGITS * (HUD_BIG_W + HUD_BIG_SPACING) + HUD_SMALL_W,
                   y + HUD_LINE_HEIGHT * 3 + HUD_BAR_H + HUD_LABEL_GAP + HUD_BIG_H - HUD_SMALL_H, 1.0f, "KM/H");
    // (the start, the results)
    if (!started)
    {
        if ((frame_count / HUD_BLINK_FRAMES) & 1)
            jo_font_printf_centered(hud_small, 0, 0, 1.0f, "PRESS START");
    }
    else if (race_frame < 0)
        jo_font_printf_centered(hud_count, 0, 0, 1.0f, "%d", 1 - race_frame / FRAMES_PER_SECOND);
    else if (race_frame < FRAMES_PER_SECOND)
        jo_font_printf_centered(hud_count, 0, 0, 1.0f, "GO!");
    if (race_over)
    {
        y = cy - (SHIP_COUNT + 1) * HUD_SMALL_H;
        hud_plate(cx - HUD_CORNER_W, y - HUD_SMALL_H, HUD_CORNER_W * 2, (SHIP_COUNT + 2) * HUD_RESULT_LINE);
        jo_font_printf_centered(hud_small, 0, y - cy, 1.0f, "RESULTS");
        for (JO_ZERO(i); i < SHIP_COUNT; ++i)
            jo_font_printf_centered(hud_small, 0, y - cy + ships[i].place * HUD_RESULT_LINE, 1.0f, "%d. SHIP %d%s",
                                    ships[i].place, i + 1, i == PLAYER ? " YOU" : "    ");
    }
    jo_3d_set_depth_bias(0);
}

/** @brief One step of the race (1 / 60 s) */
static void                 simulate(void)
{
    int                     i;

    ++frame_count;
    turn_pad_colors();
    if (!started)
    {
        started = jo_is_pad1_key_down(JO_KEY_START);
        return;
    }
    ++race_frame;
    for (JO_ZERO(i); i < SHIP_COUNT; ++i)
        drive(&ships[i], i);
    collide_ships();
    rank_ships();
    if (!race_over && ships[PLAYER].finish_frame > 0)
    {
        race_over = true;
        over_frame = frame_count;
    }
    if (race_over && frame_count - over_frame > RESULTS_FRAMES)
    {
        jo_clear_screen();
        place_ships();
    }
}

static void                 game(void)
{
    int                     steps;
    int                     step;

    // (the race steps at 60 Hz whatever the frame rate: a step per field since the last frame)
    steps = jo_core_get_steps(STEPS_MOST);
#ifdef DEMO_FLYBY
    ships[PLAYER].s = jo_rail_wrap(&rail, ships[PLAYER].s + jo_int2fixed(DEMO_FLYBY));
    ships[PLAYER].x = 0;
    jo_printf(1, 3, "S %5d  ", jo_fixed2int(ships[PLAYER].s));
#else
    for (JO_ZERO(step); step < steps; ++step)
        simulate();
#endif
    update_turbine();
    update_camera();
    draw_ground();
    jo_3d_scene_draw(frame_count);
    draw_ships();
    jo_3d_scene_draw_end();
    draw_hud();
}

/*
** Loading
*/

/** @brief The palette of the images of the VDP2: the same one for the ground and the sky (their TGA files have the same
 *  colors, the planes of the rotating screen share a palette) */
static jo_palette           *vdp2_palette_handling(void)
{
    if (vdp2_palette.data == JO_NULL)
        jo_create_palette(&vdp2_palette);
    return (&vdp2_palette);
}

static const char           *pad_texture_names[PAD_TEXTURES] = { "PADS", "PADSA2", "PADSB2", "PADSA4", "PADSB4", "PADSC4",
                                                                 "PADSD4" };

/** @brief The loading bar alone on a black screen, shown now */
static void                 show_loading(const int done, const int total)
{
    int                     x;
    int                     y;

    x = (jo_core_get_screen_width() - LOAD_BAR_WIDTH) / 2;
    y = (jo_core_get_screen_height() - LOAD_BAR_HEIGHT) / 2;
    jo_sprite_draw_rectangle(0, 0, jo_core_get_screen_width(), jo_core_get_screen_height(), JO_COLOR_Black, LOAD_BAR_Z);
    jo_sprite_draw_rectangle(x, y, LOAD_BAR_WIDTH, LOAD_BAR_HEIGHT, LOAD_BAR_BACK, LOAD_BAR_Z);
    jo_sprite_draw_rectangle(x, y, LOAD_BAR_WIDTH * done / total, LOAD_BAR_HEIGHT, LOAD_BAR_FILL, LOAD_BAR_Z);
    jo_core_run_frame();
}

static void                 track_model_loaded(const int loaded, const int count)
{
    track_models = count;
    show_loading(loaded, count + LOAD_STEPS_AFTER);
}

static bool                 load(void)
{
    jo_img_8bits            ground;
    jo_img_8bits            sky;
    int                     id;
    int                     i;

    show_loading(0, 1);
    if (!jo_palette_load("FAR.PAL", &far_palette))
        return (false);
    jo_3d_set_model_palette(&far_palette);
    jo_3d_scene_set_load_callback(track_model_loaded);
    if (!jo_3d_scene_load(jo_level_load("TRACK.JOL")))
        return (false);
    jo_3d_scene_set_load_callback(JO_NULL);
    ship_far_model = jo_3d_load_model("SHIPF.JOM");
    jo_3d_set_model_palette(JO_NULL);
    if (ship_far_model == JO_NULL)
        return (false);
    jo_3d_scene_set_draw_distance(NEAR_DISTANCE, FAR_DISTANCE);
    jo_3d_scene_set_fade(FADE_DISTANCE);
    jo_3d_scene_set_auto_draw_distance(VIEW_LEAST, VIEW_POLYGONS_HIGH, VIEW_POLYGONS_LOW);
    if ((ship_model = jo_3d_load_model("SHIP.JOM")) == JO_NULL || (shadow_model = jo_3d_load_model("SHADOW.JOM")) == JO_NULL ||
        !make_liveries())
        return (false);
    if ((flare_sprite = jo_sprite_add_tga(JO_ROOT_DIR, "FLARE.TGA", JO_COLOR_Black)) < 0)
        return (false);
    if ((hud_big = jo_font_load(JO_ROOT_DIR, "HUDBIG.TGA", JO_COLOR_Black, HUD_BIG_W, HUD_BIG_H, HUD_BIG_SPACING, HUD_BIG_GLYPHS)) == JO_NULL ||
        (hud_small = jo_font_load(JO_ROOT_DIR, "HUDSML.TGA", JO_COLOR_Black, HUD_SMALL_W, HUD_SMALL_H, HUD_SMALL_SPACING, HUD_SMALL_GLYPHS)) == JO_NULL ||
        (hud_count = jo_font_load(JO_ROOT_DIR, "HUDCNT.TGA", JO_COLOR_Black, HUD_COUNT_W, HUD_COUNT_H, HUD_COUNT_SPACING, HUD_BIG_GLYPHS)) == JO_NULL)
        return (false);
    hud_big->z_index = HUD_Z;
    hud_small->z_index = HUD_Z;
    hud_count->z_index = HUD_Z;
    show_loading(track_models + 1, track_models + LOAD_STEPS_AFTER);
    for (JO_ZERO(i); i < PAD_TEXTURES; ++i)
    {
        id = jo_3d_model_loaded_texture(pad_texture_names[i]);
        pad_luts[i] = id >= 0 ? jo_sprite_get_lut(id) : JO_NULL;
    }
    if (!load_track())
        return (false);
    show_loading(track_models + 2, track_models + LOAD_STEPS_AFTER);
    jo_sprite_enable_high_speed_shrink();
    ground.data = JO_NULL;
    sky.data = JO_NULL;
    jo_set_tga_palette_handling(vdp2_palette_handling);
    jo_tga_8bits_loader(&ground, JO_ROOT_DIR, "GROUND.TGA", 0);
    jo_tga_8bits_loader(&sky, JO_ROOT_DIR, "SKY.TGA", 0);
    jo_set_default_background_color(BACK_COLOR);
    jo_vdp2_enable_rbg0();
    jo_vdp2_set_rbg0_plane_a_8bits_image(&ground, vdp2_palette.id, true, false);
    jo_vdp2_set_rbg0_plane_b_8bits_image(&sky, vdp2_palette.id, true, false);
    jo_vdp2_set_rbg0_far_limit(GROUND_FAR_LIMIT);
    jo_free_img(&ground);
    jo_free_img(&sky);
    jo_vdp2_set_blend_mode(JO_VDP2_BLEND_RATIO);
    jo_vdp2_enable_blend(JO_SPRITE_SCREEN, 0);
    jo_3d_set_fade_levels(JO_3D_FADE_FINE_LEVELS);
    for (i = 1; i <= JO_3D_FADE_FINE_LEVELS; ++i)
        jo_vdp2_set_sprite_blend_ratio(i, (unsigned char)JO_MIN(i * FADE_RATIO_STEP, JO_VDP2_BLEND_RATIO_MAX));
    if (!jo_audio_load_wav("TURBINE.WAV", &turbine_sound) || !jo_audio_load_wav("HIT.WAV", &hit_sound))
        return (false);
    show_loading(track_models + LOAD_STEPS_AFTER, track_models + LOAD_STEPS_AFTER);
    return (true);
}

void                        jo_main(void)
{
    jo_core_init(JO_COLOR_Black);
    jo_3d_perspective_angle(FOV);
    if (!load())
    {
        jo_printf(1, 1, "Load error");
        jo_core_run();
        return;
    }
    place_ships();
    jo_audio_play_sound_loop_on_channel(&turbine_sound, SOUND_TURBINE_CHANNEL);
    jo_core_add_callback(game);
    jo_core_run();
}

/*
** END OF FILE
*/
