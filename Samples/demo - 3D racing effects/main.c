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
/* The loop of the car, the cameras of the replay, the lamps: made by make_scene.py */
#include "track_path.h"

/*
** Light trails at night: a car drives by itself on a loop (a figure of eight) on a square of asphalt lit by lamps,
** filmed like a replay (fixed cameras around the square, turned toward the car, the nearest one), the rear lights of the
** car leave ribbons of light behind them (jo/light_trails.h).
** B: light trails on / off, A: the way of the lights (the default) / trails seen by the camera (a photo with a long
** exposure: the camera turns, the trails stretch),
** C: the trails added to the image in the transparency layer (the default: the ground seen through them, no ground color
** to know; the pixels of the layer are wider than the ones of the screen and the master CPU draws them) / opaque,
** up / down: speed
*/

/* The scenery made by make_scene.py: the square of asphalt, the grass around it, the lamps */
#define SCENE_FILE              "SCENE.JOM"
/* The night: the scenery darker in the gouraud of its corners (make_scene.py: night_shade()), the car of the rally game
** (day colors) by CAR_NIGHT_TINT added to its gouraud (jo_3d_set_tint(), gouraud units: -8 of 16, half its light).
** No color offset of the VDP2 over the image: it capped the lights, the trails and the halos at 255 - its darkness */
#define CAR_NIGHT_TINT          (-8)
/* The sky at night: from its top to the horizon (the line colors of the back screen) */
#define SKY_COLOR               JO_COLOR_RGB(4, 6, 20)
#define SKY_HORIZON_COLOR       JO_COLOR_RGB(18, 24, 50)
#define SKY_LINES               (JO_TV_HEIGHT)
#define SKY_HORIZON             (JO_TV_HEIGHT / 2)

/* The car of the rally game (Projects/demo - rally: cd/SPECTR.CAR, 10 units per meter) */
#define CAR_BODY_FILE           "SPECTR.JOZ"
#define CAR_WHEEL_FILE          "SPECTRW.JOM"
#define CAR_SHADOW_FILE         "SPECTRS.JOM"
#define CAR_LIGHTS_FILE         "SPECTRL.JOM"
#define CAR_WHEEL_RADIUS        JO_FLOAT_TO_FIXED(3.3f)
#define CAR_FRONT_AXLE          JO_FLOAT_TO_FIXED(14.0f)
#define CAR_REAR_AXLE           JO_FLOAT_TO_FIXED(-14.5f)
#define CAR_FRONT_HALF_TRACK    JO_FLOAT_TO_FIXED(8.3f)
#define CAR_REAR_HALF_TRACK     JO_FLOAT_TO_FIXED(8.5f)
#define CAR_LIGHT_X             JO_FLOAT_TO_FIXED(6.7f)
#define CAR_LIGHT_Y             JO_FLOAT_TO_FIXED(-6.2f)
#define CAR_LIGHT_Z             JO_FLOAT_TO_FIXED(-23.9f)
#define CAR_WHEEL_POLYGONS      (8)
#define CAR_TAIL_LAMPS          (8)
#define CAR_BRAKE_MATERIAL      JO_3D_MATERIAL_USER(2)
#define CAR_TAIL_COLOR          JO_COLOR_RGB(255, 50, 36)
#define CAR_DEPTH_BIAS          (-30)
#define HALF_TURN               (0x8000)
/* jo_angle per frame for 1 unit per frame: 65536 / (2 pi x the radius) */
#define WHEEL_SPIN_PER_SPEED    (3160)

/* Units per frame (30 frames per second): 8 is 24 m/s */
#define START_SPEED             (8)
#define MAX_SPEED               (16)
/* The car turns a little more than its way in the turns (it slides): a light drift, the figure of eight stays clean (with
** 6 and 6000, about 33 degrees, the car went sideways around the loops) */
#define DRIFT_GAIN              (1)
#define DRIFT_MAX               (1500)
#define DRIFT_SMOOTH_SHIFT      (3)
/* A Catmull-Rom curve through the points of the loop as a Bezier curve: its handles 1 / 6 of the way between the neighbors */
#define CURVE_HANDLE            JO_FLOAT_TO_FIXED(1.0f / 6.0f)
/* Frames driven before the first image: the car on its way */
#define WARM_UP_FRAMES          (24)

/* The trails of the rear lights: positions kept (one per frame: the trail is as long as the way of the last frames, short
** when the car is slow), parts of the curve between 2 of them, their width at MAX_SPEED (seen 8 to 40 m away: 1 m is 7
** to 35 pixels; thinner as the car slows down: the width goes with the speed), to a point at the tail: wide and bright
** behind the lamp, a fine line at the end. A bright core (TRAIL_CORE of the width), red at the head fading into the
** asphalt.
** TRAIL_GROUND_*: the color of the asphalt behind the car on the screen (measured 13/12/2026: a warm gray, 29 to 57 by
** the light of the lamps; a bluish gray made the tail a dark blue band) */
#define TRAIL_GROUND_RED        (45)
#define TRAIL_GROUND_GREEN      (41)
#define TRAIL_GROUND_BLUE       (35)
/* The trails move with the car along its heading (see add_trail_points()): all its way in a straight line (no trail),
** TRAIL_TURN_KEEP of it left behind when it turns TRAIL_YAW_FULL per frame or more (a turn of the loop: about 3 degrees;
** the trail 5 to 6 m long behind the car: kept whole, it was a short arc beside the rear) */
#define TRAIL_YAW_FULL          JO_DEG_TO_ANGLE(3)
#define TRAIL_TURN_KEEP         JO_FLOAT_TO_FIXED(0.6f)
#define TRAIL_POINTS            (12)
#define TRAIL_STEPS             (2)
#define TRAIL_HEAD_HALF_WIDTH   JO_FLOAT_TO_FIXED(5.0f)
#define TRAIL_TAIL_HALF_WIDTH   JO_FIXED_0
#define TRAIL_CORE              JO_FLOAT_TO_FIXED(0.3f)
#define TRAIL_CENTER            JO_COLOR_RGB(255, 150, 110)
#define TRAIL_GLOW              JO_COLOR_RGB(255, 40, 24)
#define TRAIL_BACKGROUND        JO_COLOR_RGB(TRAIL_GROUND_RED, TRAIL_GROUND_GREEN, TRAIL_GROUND_BLUE)
/* The trails in the transparency layer: added to the image (less light: the sum saturates), fading to nothing (black),
** thinner (the pixels of the layer are wider than those of the screen) */
#define TRAIL_LAYER_HALF_WIDTH  JO_FLOAT_TO_FIXED(3.5f)
#define TRAIL_LAYER_CENTER      JO_COLOR_RGB(200, 96, 64)
#define TRAIL_LAYER_GLOW        JO_COLOR_RGB(150, 22, 12)
#define TRAIL_LAYER_BACKGROUND  JO_COLOR_RGB(0, 0, 0)
#define REAR_LIGHTS             (2)

/* The halos of the lamps (cd/LAMP2.TGA, made by make_halos.py): drawn by the VDP1 in the transparency layer of the
** engine (jo/transparency.h), added to the image by the VDP2, the car drawn there as a mask (cd/CARMASK.JOM, made by
** make_scene.py: a halo behind the car is hidden by it); their size (units), sorted a little in front of their lamp */
#define LAMP_HALO_FILE          "LAMP2.TGA"
#define CAR_MASK_FILE           "CARMASK.JOM"
#define LAMP_HALO_SIZE          (84)
/* The halos of the rear lights (cd/TAIL0.TGA to TAIL2.TGA, make_halos.py: 3 levels of brightness, a texture each: the
** gouraud doesn't saturate), on each lamp: dim seen from the side (TAIL_HALO_SIDE), brightest when the rear faces the
** camera, none when the front does (the car hides them) */
#define TAIL_HALO_FILE          "TAIL%d.TGA"
#define TAIL_HALO_FILE_NAME     (16)
#define TAIL_HALO_SIZE          (12)
#define HALO_LEVELS             (3)
#define HALO_FULL               (256)
#define HALO_FULL_SHIFT         (8)
#define TAIL_HALO_SIDE          (64)
/* The headlights: their halos (cd/HEAD0.TGA to HEAD2.TGA: a small white core with thin rays, made by make_halos.py), as
** the rear lights but brightest when the front faces the camera; their place on the car (local: x to the right, y down,
** z forward) */
#define HEAD_HALO_FILE          "HEAD%d.TGA"
#define HEAD_HALO_SIZE          (24)
#define HEADLIGHT_X             JO_FLOAT_TO_FIXED(6.7f)
#define HEADLIGHT_Y             JO_FLOAT_TO_FIXED(-5.0f)
#define HEADLIGHT_Z             JO_FLOAT_TO_FIXED(22.0f)
/* The light of the headlights and of the lamps on the scenery: point lights (jo/light.h) in the gouraud of the corners
** of the polygons (make_scene.py: cells of 4 m, the corners of the asphalt 6 m apart at most, half the radius of the
** smallest light). The headlights: one spot between them, a little down (HEADLIGHT_LEVEL = sqrt(1 - HEADLIGHT_DIP^2)),
** the cold white of xenon lamps, a narrow cone whose light fades from its axis to its edge (HEADLIGHT_FADE, see
** jo_3d_point_light_set_spot_fade(): faded in its outer quarter, 100 degrees made a hard line on the ground at a row of
** cells); they graze the ground (their lamps 50 cm high): the ground takes all their light
** (HEADLIGHT_GRAZING) as the road lit far ahead of the car. Moved at each frame: no shadow, not sampled */
#define HEADLIGHT_DIP           JO_FLOAT_TO_FIXED(0.12f)
#define HEADLIGHT_LEVEL         JO_FLOAT_TO_FIXED(0.9928f)
#define HEADLIGHT_ANGLE         (70)
#define HEADLIGHT_FADE          (256)
/* The spot of the headlights from the middle of the car (local z), HEADLIGHT_Z behind them: the light is in the corners
** of the ground, 4 m apart. From the headlights, the corner just in front of the car was often still beside or behind
** them, out of the cone: the quad between it and the lit corners faded to it, a dark wedge in front of the car */
#define HEADLIGHT_SOURCE_Z      JO_FIXED_0
/* The light of the headlights on the scenery is the cost of the frame (computed again on the polygons in its cone each
** time it moves): moved every HEADLIGHT_FRAMES frames, computed in one frame (jo_3d_point_lights_prepare()) and put on the
** polygons in the next one (jo_3d_point_lights_update()). No light in detail on the scenery (the corners of the asphalt
** are LIGHT_SPACING apart in make_scene.py for the light of the corners) */
#define HEADLIGHT_FRAMES        (2)
/* The scenery is drawn by both CPUs: SCENE_PARTS parts of its polygons, the first ones by the slave CPU, their number
** moved from the balance of the CPUs (one balance for each frame of the HEADLIGHT_FRAMES: the master CPU has not the same
** work in them) */
#define SCENE_PARTS             (16)
#define HEADLIGHT_RADIUS        (220)
#define HEADLIGHT_STRENGTH      (280)
#define HEADLIGHT_GRAZING       (256)
#define HEADLIGHT_RED           (200)
#define HEADLIGHT_GREEN         (215)
#define HEADLIGHT_BLUE          (235)
/* The lamps: a warm light all around their glass, computed once */
#define LAMP_LIGHT_RADIUS       (170)
#define LAMP_LIGHT_STRENGTH     (480)
#define LAMP_LIGHT_RED          (255)
#define LAMP_LIGHT_GREEN        (205)
#define LAMP_LIGHT_BLUE         (140)
#define HALO_BIAS               (-24)

#define LIGHT_X                 (1)
#define LIGHT_Y                 (2)
#define LIGHT_Z                 (1)
#define TEXT_X                  (1)
#define TEXT_TOP                (1)
#define TEXT_BOTTOM             (26)

typedef struct
{
    int                     point;
    jo_fixed                fraction;
}                           track_place;

/** @brief The car: where it is on the loop, its position and its heading, the trails of its rear lights (moved with the
 *  car from trail_origin and trail_heading, its position and its heading at their last point) */
typedef struct
{
    track_place             place;
    jo_pos3D_fixed          position;
    jo_angle                heading;
    int                     drift;
    jo_3d_trail             *trails[REAR_LIGHTS];
    jo_pos3D_fixed          trail_origin;
    jo_angle                trail_heading;
}                           car_state;

static jo_camera            camera;
static jo_3d_model          *scene;
static jo_3d_model          *car_body;
static jo_3d_model          *car_wheel;
static jo_3d_model          *car_shadow;
static jo_3d_model          *car_lights;
static jo_3d_model          *car_mask;
static int                  halo_sprite;
static int                  tail_halo_sprites[HALO_LEVELS];
static int                  head_halo_sprites[HALO_LEVELS];
static int                  headlight;
static jo_pos3D_fixed       lamp_heads[SCENE_LAMPS];
static jo_color             sky[SKY_LINES];
static car_state            car;
static jo_pos3D_fixed       centers[TRACK_POINTS];
static jo_angle             headings[TRACK_POINTS];
static jo_fixed             inverse_lengths[TRACK_POINTS];
static jo_angle             wheel_spin = 0;
static int                  speed = START_SPEED;
static bool                 trails_on = true;
static bool                 trails_seen = false;
static bool                 trails_in_layer = true;
static bool                 scene_seen;
static jo_core_balance      scene_balance[HEADLIGHT_FRAMES];
static jo_3d_polygon_range  slave_range;
static jo_3d_polygon_range  master_range;
static int                  headlight_frame = 0;

static  __jo_force_inline int next_point(const int i)
{
    return (i + 1 < TRACK_POINTS ? i + 1 : 0);
}

static void                 make_track_points(void)
{
    jo_vector_fixed         along;
    int                     i;
    int                     prev;
    int                     next;

    for (i = 0; i < TRACK_POINTS; ++i)
    {
        centers[i].x = track_points[i][0];
        centers[i].y = JO_FIXED_0;
        centers[i].z = track_points[i][1];
    }
    for (i = 0; i < TRACK_POINTS; ++i)
    {
        prev = (i > 0 ? i - 1 : TRACK_POINTS - 1);
        next = next_point(i);
        headings[i] = jo_atan2_fixed(centers[next].x - centers[prev].x, centers[next].z - centers[prev].z);
        along.x = centers[next].x - centers[i].x;
        along.y = JO_FIXED_0;
        along.z = centers[next].z - centers[i].z;
        inverse_lengths[i] = jo_fixed_div(JO_FIXED_1, jo_vector_fixed_length(&along));
    }
}

/** @brief The sky at night, from its top to the horizon */
static void                 make_night(void)
{
    int                     k;
    jo_fixed                t;

    for (k = 0; k < SKY_LINES; ++k)
    {
        t = JO_MIN(k, SKY_HORIZON) * (JO_FIXED_1 / SKY_HORIZON);
        sky[k] = JO_COLOR_SATURN_RGB(JO_COLOR_SATURN_GET_R(SKY_COLOR) + jo_fixed2int((JO_COLOR_SATURN_GET_R(SKY_HORIZON_COLOR) - JO_COLOR_SATURN_GET_R(SKY_COLOR)) * t),
                                     JO_COLOR_SATURN_GET_G(SKY_COLOR) + jo_fixed2int((JO_COLOR_SATURN_GET_G(SKY_HORIZON_COLOR) - JO_COLOR_SATURN_GET_G(SKY_COLOR)) * t),
                                     JO_COLOR_SATURN_GET_B(SKY_COLOR) + jo_fixed2int((JO_COLOR_SATURN_GET_B(SKY_HORIZON_COLOR) - JO_COLOR_SATURN_GET_B(SKY_COLOR)) * t));
    }
    jo_set_background_line_colors(sky);
}

/** @brief The polygons of the brake lights of a body on (the material of the brakes, see the rally game) */
static void                 light_brakes(jo_3d_model * const body)
{
    int                     k;

    for (k = 0; k < (int)body->mesh->data.polygon_count; ++k)
        if (body->materials[body->polygon_materials[k]].flags & CAR_BRAKE_MATERIAL)
            body->mesh->data.attributes[k].color = CAR_TAIL_COLOR;
}

/** @brief The car of the rally game: its body (compressed), its wheel, its shadow, its lamps; its tail lights on */
static void                 load_car(void)
{
    unsigned char           *packed;
    unsigned char           *data;
    unsigned int            size;
    int                     len;

    packed = (unsigned char *)jo_fs_read_file(CAR_BODY_FILE, &len);
    size = jo_lz_size(packed);
    data = (unsigned char *)jo_malloc(size);
    jo_lz_decompress(packed, data);
    // (their gouraud tables kept: the night is added to them, see CAR_NIGHT_TINT)
    jo_3d_set_uniform_gouraud_skipped(false);
    car_body = jo_3d_create_model_from_memory(data, size);
    jo_free(data);
    jo_free(packed);
    car_wheel = jo_3d_load_model(CAR_WHEEL_FILE);
    car_shadow = jo_3d_load_model(CAR_SHADOW_FILE);
    car_lights = jo_3d_load_model(CAR_LIGHTS_FILE);
    jo_3d_set_uniform_gouraud_skipped(true);
    light_brakes(car_body);
}

/** @brief The colors of the trails: fading into the asphalt, or into nothing in the transparency layer */
static void                 set_trail_colors(void)
{
    int                     i;

    for (i = 0; i < REAR_LIGHTS; ++i)
    {
        if (trails_in_layer)
            jo_3d_trail_set_colors(car.trails[i], TRAIL_LAYER_CENTER, TRAIL_LAYER_GLOW, TRAIL_LAYER_BACKGROUND);
        else
            jo_3d_trail_set_colors(car.trails[i], TRAIL_CENTER, TRAIL_GLOW, TRAIL_BACKGROUND);
    }
}

/** @brief The trails of the rear lights of the car */
static void                 make_trails(void)
{
    int                     i;

    for (i = 0; i < REAR_LIGHTS; ++i)
    {
        car.trails[i] = jo_3d_create_trail(TRAIL_POINTS, TRAIL_STEPS, TRAIL_CORE);
        jo_3d_trail_set_seen(car.trails[i], trails_seen);
        // (the asphalt at night is dark and even: opaque, no line across the ribbon where its polygons meet)
        jo_3d_set_mesh_transparency(car.trails[i]->mesh, false);
    }
    set_trail_colors();
}

static void                 draw_wheel(const jo_fixed x, const jo_fixed z, const bool left)
{
    static const jo_3d_polygon_range wheel_range = {0, CAR_WHEEL_POLYGONS};

    jo_3d_push_matrix();
    {
        jo_3d_translate_matrix_fixed(x, -CAR_WHEEL_RADIUS, z);
        if (left)
            jo_3d_rotate_matrix_angle_y((jo_angle)HALF_TURN);
        jo_3d_rotate_matrix_angle_x((jo_angle)(left ? -wheel_spin : wheel_spin));
        jo_3d_mesh_draw_ranges(car_wheel->mesh, car_wheel->mesh->data.point_count, &wheel_range, 1);
    }
    jo_3d_pop_matrix();
}

/** @brief The car: its shadow on the asphalt, its body, its tail lamps and its wheels drawn over the asphalt (a depth
 *  bias) */
static void                 draw_car(void)
{
    static const jo_3d_polygon_range tail_lamps = {0, CAR_TAIL_LAMPS};

    jo_3d_push_matrix();
    {
        jo_3d_translate_matrix_fixed(car.position.x, car.position.y, car.position.z);
        jo_3d_rotate_matrix_angle_y(car.heading);
        jo_3d_mesh_draw(car_shadow->mesh);
        jo_3d_set_depth_bias(CAR_DEPTH_BIAS);
        jo_3d_set_tint(CAR_NIGHT_TINT, CAR_NIGHT_TINT, CAR_NIGHT_TINT);
        jo_3d_mesh_draw(car_body->mesh);
        jo_3d_mesh_draw_ranges(car_lights->mesh, car_lights->mesh->data.point_count, &tail_lamps, 1);
        draw_wheel(CAR_FRONT_HALF_TRACK, CAR_FRONT_AXLE, false);
        draw_wheel(-CAR_FRONT_HALF_TRACK, CAR_FRONT_AXLE, true);
        draw_wheel(CAR_REAR_HALF_TRACK, CAR_REAR_AXLE, false);
        draw_wheel(-CAR_REAR_HALF_TRACK, CAR_REAR_AXLE, true);
        jo_3d_set_tint(0, 0, 0);
        jo_3d_set_depth_bias(0);
    }
    jo_3d_pop_matrix();
}

/** @brief A point of the car in the world (local x to the right, z forward) */
static void                 car_to_world(const jo_fixed x, const jo_fixed y, const jo_fixed z, jo_pos3D_fixed * const out)
{
    jo_fixed                s;
    jo_fixed                c;

    jo_sincos_angle(car.heading, &s, &c);
    out->x = car.position.x + jo_fixed_mult(x, c) + jo_fixed_mult(z, s);
    out->y = car.position.y + y;
    out->z = car.position.z - jo_fixed_mult(x, s) + jo_fixed_mult(z, c);
}

/** @brief A point of the smooth curve through the points of the loop */
static void                 track_curve(const track_place * const at, jo_pos3D_fixed * const out)
{
    jo_vector_fixed         p[4];
    int                     prev;
    int                     next;
    int                     after;

    prev = (at->point > 0 ? at->point - 1 : TRACK_POINTS - 1);
    next = next_point(at->point);
    after = next_point(next);
    p[0] = *(const jo_vector_fixed *)&centers[at->point];
    p[3] = *(const jo_vector_fixed *)&centers[next];
    p[1].x = p[0].x + jo_fixed_mult(centers[next].x - centers[prev].x, CURVE_HANDLE);
    p[1].y = JO_FIXED_0;
    p[1].z = p[0].z + jo_fixed_mult(centers[next].z - centers[prev].z, CURVE_HANDLE);
    p[2].x = p[3].x - jo_fixed_mult(centers[after].x - centers[at->point].x, CURVE_HANDLE);
    p[2].y = JO_FIXED_0;
    p[2].z = p[3].z - jo_fixed_mult(centers[after].z - centers[at->point].z, CURVE_HANDLE);
    jo_vector_fixed_compute_bezier_point(at->fraction, p[0], p[1], p[2], p[3], (jo_vector_fixed *)out);
}

/** @brief A place further along the loop (units) */
static void                 advance(track_place * const at, const int distance)
{
    at->fraction += distance * inverse_lengths[at->point];
    while (at->fraction >= JO_FIXED_1)
    {
        at->fraction -= JO_FIXED_1;
        at->fraction = jo_fixed_mult(jo_fixed_div(at->fraction, inverse_lengths[at->point]), inverse_lengths[next_point(at->point)]);
        at->point = next_point(at->point);
    }
}

/** @brief The car drives on: its place, heading where it goes (a little more into the turns: it slides) */
static void                 drive(void)
{
    jo_pos3D_fixed          previous;
    jo_angle                heading;
    jo_angle                turn;
    int                     n;

    advance(&car.place, speed);
    previous = car.position;
    track_curve(&car.place, &car.position);
    n = next_point(car.place.point);
    heading = (previous.x != car.position.x || previous.z != car.position.z) ?
              jo_atan2_fixed(car.position.x - previous.x, car.position.z - previous.z) : car.heading;
    turn = (jo_angle)(headings[n] - headings[car.place.point]);
    car.drift += (JO_CLAMP(jo_fixed_mult(turn * DRIFT_GAIN * speed, JO_FIXED_1 / START_SPEED), -DRIFT_MAX, DRIFT_MAX) - car.drift) >> DRIFT_SMOOTH_SHIFT;
    car.heading = (jo_angle)(heading + car.drift);
    wheel_spin = (jo_angle)(wheel_spin + speed * WHEEL_SPIN_PER_SPEED);
}

/** @brief The camera of the replay that films the car where it is (make_scene.py: the nearest one, shots of a few points
 *  of the loop), turned toward the car */
static void                 place_camera(void)
{
    const short             *eye;

    eye = replay_cameras[track_cameras[car.place.point]];
    camera.viewpoint_pos.x = jo_int2fixed(eye[0]);
    camera.viewpoint_pos.y = -jo_int2fixed(eye[2]);
    camera.viewpoint_pos.z = jo_int2fixed(eye[1]);
    camera.target_pos.x = car.position.x;
    camera.target_pos.y = -jo_int2fixed(CAMERA_LOOK_HEIGHT);
    camera.target_pos.z = car.position.z;
    jo_3d_camera_look_at(&camera);
}

/** @brief The halos of the lamps and of the rear lights, the car as a mask, the places of the halos (the glasses of the lamps) */
static void                 load_halos(void)
{
    int                     k;

    char                    filename[TAIL_HALO_FILE_NAME];

    halo_sprite = jo_sprite_add_tga(JO_ROOT_DIR, LAMP_HALO_FILE, JO_COLOR_Black);
    for (k = 0; k < HALO_LEVELS; ++k)
    {
        jo_sprintf(filename, TAIL_HALO_FILE, k);
        tail_halo_sprites[k] = jo_sprite_add_tga(JO_ROOT_DIR, filename, JO_COLOR_Black);
        jo_sprintf(filename, HEAD_HALO_FILE, k);
        head_halo_sprites[k] = jo_sprite_add_tga(JO_ROOT_DIR, filename, JO_COLOR_Black);
    }
    car_mask = jo_3d_load_model(CAR_MASK_FILE);
    for (k = 0; k < SCENE_LAMPS; ++k)
    {
        lamp_heads[k].x = jo_int2fixed(lamp_places[k][0]);
        lamp_heads[k].y = jo_int2fixed(lamp_places[k][1]);
        lamp_heads[k].z = jo_int2fixed(lamp_places[k][2]);
    }
}

/** @brief How much a side of the car faces the camera: 1 (JO_FIXED_1) the rear, -1 the front */
static jo_fixed             rear_facing(void)
{
    jo_vector_fixed         away;
    jo_fixed                s;
    jo_fixed                c;

    jo_sincos_angle(car.heading, &s, &c);
    away.x = car.position.x - camera.viewpoint_pos.x;
    away.y = JO_FIXED_0;
    away.z = car.position.z - camera.viewpoint_pos.z;
    return (jo_fixed_div(jo_fixed_mult(s, away.x) + jo_fixed_mult(c, away.z), jo_vector_fixed_length(&away)));
}

/** @brief The halos of 2 lights of the car (at x on each side, y, z): their level of brightness from the way their side
 *  faces the camera (facing: 0 seen from the side, 1 facing it), none when the other side does */
static void                 draw_light_halos(const int * const sprites, const jo_fixed x, const jo_fixed y, const jo_fixed z,
                                             const int size, const jo_fixed facing)
{
    jo_pos3D_fixed          light;
    int                     brightness;
    int                     i;

    if (facing < JO_FIXED_0)
        return;
    brightness = TAIL_HALO_SIDE + jo_fixed2int(facing * (HALO_FULL - TAIL_HALO_SIDE));
    for (i = 0; i < REAR_LIGHTS; ++i)
    {
        car_to_world(i ? x : -x, y, z, &light);
        light.y += jo_int2fixed(size) >> 1;
        jo_3d_draw_standing_sprite(sprites[JO_MIN((brightness * HALO_LEVELS) >> HALO_FULL_SHIFT, HALO_LEVELS - 1)], &light,
                                   jo_int2fixed(size), jo_int2fixed(size), JO_FIXED_0, false);
    }
}

/** @brief The point lights: the lamps (still) and the headlights, on the scenery */
static void                 make_lights(void)
{
    int                     k;

    jo_3d_point_lights_add_mesh(scene->mesh);
    jo_3d_point_lights_set_mesh_detail(scene->mesh, false);
    for (k = 0; k < SCENE_LAMPS; ++k)
    {
        jo_3d_point_light_add(&lamp_heads[k], LAMP_LIGHT_RED, LAMP_LIGHT_GREEN, LAMP_LIGHT_BLUE, LAMP_LIGHT_RADIUS,
                              LAMP_LIGHT_STRENGTH);
        jo_3d_point_light_set_shadows(k, false);
    }
    headlight = jo_3d_point_light_add(&car.position, HEADLIGHT_RED, HEADLIGHT_GREEN, HEADLIGHT_BLUE, HEADLIGHT_RADIUS,
                                      HEADLIGHT_STRENGTH);
    jo_3d_point_light_set_shadows(headlight, false);
    jo_3d_point_light_set_sampled(headlight, false);
    jo_3d_point_light_set_grazing(headlight, HEADLIGHT_GRAZING, 0);
    jo_3d_point_light_set_spot_fade(headlight, HEADLIGHT_FADE);
}

/** @brief The headlights follow the car: their place between the lamps, their cone where the car goes */
static void                 place_headlights(void)
{
    jo_pos3D_fixed          lamp;
    jo_pos3D_fixed          beam;
    jo_fixed                s;
    jo_fixed                c;

    car_to_world(JO_FIXED_0, HEADLIGHT_Y, HEADLIGHT_SOURCE_Z, &lamp);
    jo_sincos_angle(car.heading, &s, &c);
    beam.x = jo_fixed_mult(s, HEADLIGHT_LEVEL);
    beam.y = HEADLIGHT_DIP;
    beam.z = jo_fixed_mult(c, HEADLIGHT_LEVEL);
    jo_3d_point_light_set_position(headlight, &lamp);
    jo_3d_point_light_set_spot(headlight, &beam, HEADLIGHT_ANGLE);
}

/** @brief The halos of the lamps (facing the camera, their middle on the glass) and of the rear lights in the
 *  transparency layer, the car as a mask */
static void                 draw_halos(void)
{
    jo_pos3D_fixed          foot;
    jo_fixed                facing;
    int                     k;

    jo_3d_transparency_begin();
    jo_3d_set_depth_bias(HALO_BIAS);
    for (k = 0; k < SCENE_LAMPS; ++k)
    {
        foot = lamp_heads[k];
        foot.y += jo_int2fixed(LAMP_HALO_SIZE) >> 1;
        jo_3d_draw_standing_sprite(halo_sprite, &foot, jo_int2fixed(LAMP_HALO_SIZE), jo_int2fixed(LAMP_HALO_SIZE), JO_FIXED_0, false);
    }
    facing = rear_facing();
    draw_light_halos(tail_halo_sprites, CAR_LIGHT_X, CAR_LIGHT_Y, CAR_LIGHT_Z, TAIL_HALO_SIZE, facing);
    draw_light_halos(head_halo_sprites, HEADLIGHT_X, HEADLIGHT_Y, HEADLIGHT_Z, HEAD_HALO_SIZE, -facing);
    if (trails_on && trails_in_layer)
    {
        jo_3d_set_depth_bias(CAR_DEPTH_BIAS);
        for (k = 0; k < REAR_LIGHTS; ++k)
            jo_3d_trail_draw(car.trails[k], (const jo_pos3D_fixed *)camera.viewpoint);
    }
    jo_3d_set_depth_bias(0);
    jo_3d_push_matrix();
    {
        jo_3d_translate_matrix_fixed(car.position.x, car.position.y, car.position.z);
        jo_3d_rotate_matrix_angle_y(car.heading);
        jo_3d_transparency_mask(car_mask->mesh);
    }
    jo_3d_pop_matrix();
    jo_3d_transparency_end();
}

/** @brief The places of the rear lights at this frame, the width of the trails at this speed (the master CPU: a trail
 *  seen by the camera needs its matrix). The way of the lights across the way of the car: the trails move with the car
 *  along its heading (as a camera that follows the car forward sees them): none in a straight line,
 *  the turns and the slides draw them */
static void                 add_trail_points(void)
{
    jo_pos3D_fixed          light;
    jo_pos3D_fixed          delta;
    jo_fixed                s;
    jo_fixed                c;
    jo_fixed                forward;
    jo_fixed                half_width;
    int                     yaw;
    int                     i;

    yaw = JO_ABS((int)(jo_angle)(car.heading - car.trail_heading));
    car.trail_heading = car.heading;
    jo_sincos_angle(car.heading, &s, &c);
    forward = jo_fixed_mult(car.position.x - car.trail_origin.x, s) + jo_fixed_mult(car.position.z - car.trail_origin.z, c);
    forward -= jo_fixed_mult(forward, TRAIL_TURN_KEEP * JO_MIN(yaw, TRAIL_YAW_FULL) / TRAIL_YAW_FULL);
    delta.x = jo_fixed_mult(forward, s);
    delta.y = car.position.y - car.trail_origin.y;
    delta.z = jo_fixed_mult(forward, c);
    car.trail_origin = car.position;
    half_width = trails_in_layer ? TRAIL_LAYER_HALF_WIDTH : TRAIL_HEAD_HALF_WIDTH;
    for (i = 0; i < REAR_LIGHTS; ++i)
    {
        if (!trails_seen)
            jo_3d_trail_move(car.trails[i], &delta);
        car_to_world(i ? CAR_LIGHT_X : -CAR_LIGHT_X, CAR_LIGHT_Y, CAR_LIGHT_Z, &light);
        jo_3d_trail_add_point(car.trails[i], &light);
        jo_3d_trail_set_width(car.trails[i], half_width * speed / MAX_SPEED, TRAIL_TAIL_HALF_WIDTH);
    }
}

/** @brief The scenery and the opaque trails, drawn by the slave CPU while the master CPU computes the light of the
 *  headlights and draws the rest (the trails of the transparency layer are drawn by the master CPU: see draw_halos()) */
static void                 draw_on_slave(void)
{
    int                     i;

    if (scene_seen && slave_range.count != 0)
        jo_3d_slave_mesh_draw_ranges(scene->mesh, scene->mesh->data.point_count, &slave_range, 1);
    if (!trails_on || trails_in_layer)
        return;
    // (sorted like the car: a trail is sorted on its nearest point, it starts at the lamp over the body)
    jo_3d_slave_set_depth_bias(CAR_DEPTH_BIAS);
    for (i = 0; i < REAR_LIGHTS; ++i)
        jo_3d_slave_trail_draw(car.trails[i], (const jo_pos3D_fixed *)camera.viewpoint);
}

/** @brief The polygons of the scenery of each CPU in this frame */
static void                 share_scene(void)
{
    int                     count;
    int                     slave_count;

    count = (int)scene->mesh->data.polygon_count;
    slave_count = count * scene_balance[headlight_frame].share / SCENE_PARTS;
    slave_range.first = 0;
    slave_range.count = (unsigned short)slave_count;
    master_range.first = (unsigned short)slave_count;
    master_range.count = (unsigned short)(count - slave_count);
}

static void                 read_pad(void)
{
    int                     i;

    if (jo_is_pad1_key_down(JO_KEY_B))
        trails_on = !trails_on;
    if (jo_is_pad1_key_down(JO_KEY_A))
    {
        trails_seen = !trails_seen;
        for (i = 0; i < REAR_LIGHTS; ++i)
            jo_3d_trail_set_seen(car.trails[i], trails_seen);
    }
    if (jo_is_pad1_key_down(JO_KEY_C))
    {
        trails_in_layer = !trails_in_layer;
        set_trail_colors();
    }
    if (jo_is_pad1_key_down(JO_KEY_UP) && speed < MAX_SPEED)
        ++speed;
    if (jo_is_pad1_key_down(JO_KEY_DOWN) && speed > 1)
        --speed;
}

static void                 draw(void)
{
    read_pad();
    drive();
    if (++headlight_frame >= HEADLIGHT_FRAMES)
        headlight_frame = 0;
    if (headlight_frame == 0)
        place_headlights();
    jo_3d_point_lights_update();
    place_camera();
    jo_3d_light(LIGHT_X, LIGHT_Y, LIGHT_Z);
    add_trail_points();
    scene_seen = jo_3d_model_is_seen(scene);
    share_scene();
    jo_3d_slave_begin();
    jo_core_exec_on_slave(draw_on_slave);
    // (the light of the headlights computed here, while the slave CPU draws, put on the road by the next
    // jo_3d_point_lights_update())
    jo_3d_point_lights_prepare();
    if (scene_seen && master_range.count != 0)
        jo_3d_mesh_draw_ranges(scene->mesh, scene->mesh->data.point_count, &master_range, 1);
    draw_car();
    draw_halos();
    jo_core_wait_for_slave();
    jo_3d_slave_end();
    jo_core_balance_share(&scene_balance[headlight_frame], SCENE_PARTS);
    jo_printf(TEXT_X, TEXT_TOP, "Trails (B): %s  Seen (A): %s ", trails_on ? "on " : "off", trails_seen ? "yes" : "no ");
    jo_printf(TEXT_X, TEXT_TOP + 1, "Speed (up/down): %d  Layer (C): %s ", speed, trails_in_layer ? "yes" : "no ");
    jo_printf(TEXT_X, TEXT_BOTTOM, "Polygons: %d / %d   ", jo_3d_get_displayed_polygon_count(), jo_3d_get_polygon_count());
}

void                        jo_main(void)
{
    int                     k;

    jo_core_init(SKY_COLOR);
    jo_3d_camera_init(&camera);
    make_track_points();
    scene = jo_3d_load_model(SCENE_FILE);
    load_car();
    make_trails();
    for (k = 0; k < HEADLIGHT_FRAMES; ++k)
        scene_balance[k].share = SCENE_PARTS;
    make_night();
    // (the text over everything, the halos added over the 3D: the transparency layer on NBG1)
    jo_core_set_screens_order(JO_NBG0_SCREEN, JO_NBG3_SCREEN, JO_SPRITE_SCREEN, JO_RBG0_SCREEN, JO_NBG1_SCREEN, JO_NBG2_SCREEN);
    load_halos();
    make_lights();
    jo_3d_transparency_init(0, JO_NBG1_SCREEN);
    jo_3d_transparency_set_blend(JO_VDP2_BLEND_ADD, 0);
    for (k = 0; k < WARM_UP_FRAMES; ++k)
        drive();
    jo_core_add_callback(draw);
    jo_core_run();
}

/*
** END OF FILE
*/
