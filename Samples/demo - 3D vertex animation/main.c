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
** Vertex animation (morph targets) and skeleton (skinning): the same character who walks, drawn one way or the other
**
** The vertex animation: each frame of the walk has the position of each point, the engine interpolates the
** points between 2 frames (jo_3d_model_draw_morph()). The skeleton: 17 bones turn around their joints and
** the points near the joints follow 2 bones with a weight (jo_3d_model_get_pose(), jo_3d_model_draw_pose()). The
** skin of both bends at the knees, the elbows, the hips and the shoulders. The vertex animation is bigger (the points of
** every frame) and cheap to draw; the skeleton is small (angles) and costs the bones and the points of the skin. The screen
** shows the size of the animation of each one and the time of the master CPU to draw it. The light is baked in the vertex
** colors of the model (smooth gouraud shading).
**
** The character, its walk and the ground are made by models/make_walker.py (Python 3, numpy and Pillow): a mesh skinned
** to a skeleton, written 2 ways: one OBJ per frame (Blender: "Animation" in the OBJ exporter), and a glTF file with the
** bones, the weights of the points and the walk (Blender: File > Export > glTF 2.0). The converter of the Jo Engine reads
** both:
**
**     python3 models/make_walker.py
**     python3 ../../Compiler/COMMON/jo_model.py models/walker.obj -o cd/WALKER.JOM --scale 40 --embed-textures --morph models/walk.json
**     python3 ../../Compiler/COMMON/jo_model.py models/walker.glb -o cd/WALKSKIN.JOM --scale 40 --embed-textures
**     python3 ../../Compiler/COMMON/jo_model.py models/ground.obj -o cd/GROUND.JOM --scale 40 --embed-textures
**
** models/walk.json lists the frames of the animation "walk" (see Compiler/COMMON/jo_model.py). walker.h: the distance walked
** in a cycle, the size of a tile of the ground. The character stays in place, the ground moves under him at the speed of
** the walk (his feet on the ground stay still); the ground repeats itself every tile, so it moves by less than a tile.
**
** Pad: C shows the other one (until it is pressed, they change every few seconds), left and right turn the camera around
** the character, up and down move it nearer or farther, A pauses the walk, B shows the pose of the files (no animation)
*/

#include <jo/jo.h>
#include "walker.h"

/* The camera: its distance to the character, its height, the height it looks at (the chest), its first angle (the
   character seen from the front left) */
#define CAMERA_DISTANCE             (95)
#define CAMERA_DISTANCE_MIN         (60)
#define CAMERA_DISTANCE_MAX         (260)
#define CAMERA_DISTANCE_STEP        (2)
#define CAMERA_HEIGHT               (58)
#define CAMERA_TARGET_HEIGHT        (46)
#define CAMERA_START_ANGLE          (JO_DEG_TO_ANGLE(150))
#define CAMERA_TURN_STEP            (JO_DEG_TO_ANGLE(1))
/* Ticks (1/60 s) between 2 changes of the character, until C is pressed */
#define SHOW_TICKS                  (4 * JO_3D_ANIMATION_TICKS_PER_SECOND)
/* Ticks after a change before the time of the character is read: the averages of the profiler are over JO_PROFILE_FRAMES
   frames (2 ticks each at 30 frames per second) */
#define PROFILE_SETTLE_TICKS        (2 * JO_PROFILE_FRAMES + JO_3D_ANIMATION_TICKS_PER_SECOND / 2)
/* The measure of the profiler: the drawing of the character */
#define PROFILE_DRAW                JO_PROFILE_USER(0)

/* The 2 characters: the vertex animation, the skeleton */
enum
{
    MORPH,
    SKELETON,
    CHARACTER_COUNT
};

static jo_camera                    cam;
static jo_3d_model                  *characters[CHARACTER_COUNT];
static jo_3d_model                  *ground;
static int                          walks[CHARACTER_COUNT];     /* Index of the animation "walk" of each one */
static unsigned int                 animation_bytes[CHARACTER_COUNT];
static unsigned int                 draw_time[CHARACTER_COUNT]; /* Time of the master CPU to draw it (microseconds) */
static int                          walk_ticks;                 /* Time in the animation (1/60 s) */
static jo_fixed                     ground_offset;              /* Where the ground is under the character (0 to a tile) */
static jo_fixed                     ground_per_tick;
static jo_angle                     camera_angle = CAMERA_START_ANGLE;
static int                          camera_distance = CAMERA_DISTANCE;
static int                          shown = MORPH;
static int                          show_ticks;                 /* Time since the last change of the character */
static bool                         manual;                     /* C was pressed: no more changes */
static bool                         paused;
static bool                         obj_pose;

static void                         update(void)
{
    int                             ticks;

    ticks = jo_core_get_frame_ticks();
    if (jo_is_pad1_key_pressed(JO_KEY_LEFT))
        camera_angle -= CAMERA_TURN_STEP;
    if (jo_is_pad1_key_pressed(JO_KEY_RIGHT))
        camera_angle += CAMERA_TURN_STEP;
    if (jo_is_pad1_key_pressed(JO_KEY_UP) && camera_distance > CAMERA_DISTANCE_MIN)
        camera_distance -= CAMERA_DISTANCE_STEP;
    if (jo_is_pad1_key_pressed(JO_KEY_DOWN) && camera_distance < CAMERA_DISTANCE_MAX)
        camera_distance += CAMERA_DISTANCE_STEP;
    if (jo_is_pad1_key_down(JO_KEY_A))
        paused = !paused;
    if (jo_is_pad1_key_down(JO_KEY_B))
        obj_pose = !obj_pose;
    show_ticks += ticks;
    if (jo_is_pad1_key_down(JO_KEY_C) || (!manual && show_ticks >= SHOW_TICKS))
    {
        manual |= jo_is_pad1_key_down(JO_KEY_C);
        shown = (shown + 1) % CHARACTER_COUNT;
        show_ticks = 0;
    }
    if (paused || obj_pose)
        return;
    // (the time stays in the cycle: the animation loops)
    walk_ticks = (walk_ticks + ticks) % jo_3d_model_morph_duration(characters[MORPH], walks[MORPH]);
    // The character walks toward -Z (the front of the model): the ground moves toward +Z, by less than a tile
    ground_offset = (ground_offset + ground_per_tick * ticks) % WALKER_GROUND_TILE;
}

static void                         my_draw(void)
{
    jo_3d_model                     *model;
    jo_3d_pose                      pose;
    unsigned int                    peak;
    int                             animation;
    int                             k;

    update();
    jo_3d_camera_set_viewpoint(&cam, jo_fixed2int(camera_distance * jo_sin_angle(camera_angle)), -CAMERA_HEIGHT,
                               jo_fixed2int(camera_distance * jo_cos_angle(camera_angle)));
    jo_3d_camera_set_target(&cam, 0, -CAMERA_TARGET_HEIGHT, 0);
    jo_3d_camera_look_at(&cam);
    jo_3d_push_matrix();
    {
        jo_3d_translate_matrix_fixed(0, 0, ground_offset);
        jo_3d_model_draw(ground);
    }
    jo_3d_pop_matrix();
    model = characters[shown];
    animation = obj_pose ? -1 : walks[shown];
    jo_profile_begin(PROFILE_DRAW);
    if (shown == SKELETON)
    {
        jo_3d_model_get_pose(model, animation, walk_ticks, &pose);
        jo_3d_model_draw_pose(model, &pose, JO_NULL, JO_NULL);
    }
    else
        jo_3d_model_draw_morph(model, animation, walk_ticks);
    jo_profile_end(PROFILE_DRAW);
    // (the average once all its frames drew this one)
    if (show_ticks >= PROFILE_SETTLE_TICKS)
        jo_profile_get(PROFILE_DRAW, &draw_time[shown], &peak);
    jo_printf(5, 1, "*Vertex animation and skeleton*");
    jo_printf(0, 3, " Vertex animation   Skeleton (glTF)");
    for (JO_ZERO(k); k < CHARACTER_COUNT; ++k)
    {
        jo_printf(19 * k, 4, "%c%5d bytes ", k == shown ? '>' : ' ', animation_bytes[k]);
        if (draw_time[k] > 0)
            jo_printf(19 * k, 5, " %5d us draw ", draw_time[k]);
    }
    jo_printf(19, 6, "%d bones", characters[SKELETON]->bone_count);
    jo_printf(19, 7, "%d points on 2", characters[SKELETON]->skin_count);
    jo_printf(0, 26, "%d points, %d polygons  ", model->mesh->data.point_count, model->mesh->data.polygon_count);
    jo_printf(0, 27, "%d FPS%s        ", jo_core_get_fps(), obj_pose ? " (pose of the files)" : paused ? " (paused)" : "");
}

void                                jo_main(void)
{
    int                             k;

    jo_core_init(JO_COLOR_RGB(150, 186, 228));
    jo_3d_camera_init(&cam);
    ground = jo_3d_load_model("GROUND.JOM");
    characters[MORPH] = jo_3d_load_model("WALKER.JOM");
    characters[SKELETON] = jo_3d_load_model("WALKSKIN.JOM");
    walks[MORPH] = jo_3d_model_find_morph(characters[MORPH], "walk");
    walks[SKELETON] = jo_3d_model_find_animation(characters[SKELETON], "walk");
    for (JO_ZERO(k); k < CHARACTER_COUNT; ++k)
        animation_bytes[k] = jo_3d_model_animation_size(characters[k]);
    // The distance walked in a tick: the distance of a cycle / the ticks of a cycle
    ground_per_tick = WALKER_CYCLE_DISTANCE / jo_3d_model_morph_duration(characters[MORPH], walks[MORPH]);
    jo_core_add_callback(my_draw);
    jo_core_run();
}

/*
** END OF FILE
*/
