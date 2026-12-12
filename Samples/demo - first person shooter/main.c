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
** Main loop: the level (cells and entities), the camera, the frame (world, entities, weapon, HUD)
*/

#include "demo.h"


jo_fixed                        player_x;
jo_fixed                        player_y;
jo_fixed                        player_z;
int                             yaw;
int                             pitch;
int                             player_health = PLAYER_MAX_HEALTH;
bool                            crouched = false;
bool                            aiming = false;
int                             aim_x = 0;
int                             aim_y = 0;
int                             frame_counter = 0;
bool                            paused = false;

/** @brief The message at the bottom of the screen and the frames left */
static char                     message[48];
static int                      message_frames = 0;
/** @brief The red flash when the agent is hit (frames left) */
static int                      hurt_frames = 0;
/** @brief Red frames of the hurt flash */
#define HURT_FLASH_FRAMES       (8)

/** @brief Height of the eyes now (crouching is smooth) */
static jo_fixed                 eye_height = JO_FIXED_1 * EYE_HEIGHT;

void                            player_eye(jo_pos3D_fixed * const eye)
{
    eye->x = player_x;
    eye->y = player_y - eye_height;
    eye->z = player_z;
}

/** @brief The eyes go down when the agent crouches (a few frames) */
static void                     update_eye_height(void)
{
    jo_fixed                    target;

    target = JO_FIXED_1 * (crouched ? EYE_HEIGHT_CROUCHED : EYE_HEIGHT);
    eye_height += (target - eye_height) * 8 / GAME_FPS;
}

void                            player_aim_direction(jo_pos3D_fixed * const dir)
{
    jo_pos3D_fixed              view;
    jo_fixed                    length;

    // The direction through a point of the screen (the crosshair): in the view space, x right, y down, z = the projection
    // distance (jo_3d_get_projection_distance() is Q16.16 already), turned by the camera
    view.x = jo_fixed_div(jo_int2fixed(aiming ? aim_x : 0), jo_3d_get_projection_distance());
    view.y = jo_fixed_div(jo_int2fixed(aiming ? aim_y : 0), jo_3d_get_projection_distance());
    view.z = JO_FIXED_1;
    jo_3d_view_to_world(JO_NULL, yaw, pitch, &view, dir);
    length = jo_fixed_sqrt(jo_fixed_mult(dir->x, dir->x) + jo_fixed_mult(dir->y, dir->y) + jo_fixed_mult(dir->z, dir->z));
    if (length > 0)
    {
        dir->x = jo_fixed_div(dir->x, length);
        dir->y = jo_fixed_div(dir->y, length);
        dir->z = jo_fixed_div(dir->z, length);
    }
}

void                            show_message(const char * const text)
{
    int                         k;

    for (k = 0; text[k] != '\0' && k < (int)sizeof(message) - 1; ++k)
        message[k] = text[k];
    message[k] = '\0';
    message_frames = GAME_FPS * 3;
}

/** @brief The low work RAM given to jo_malloc() (its end left free) */
#define LWRAM_HEAP_ADDRESS              (0x00200000)
#define LWRAM_HEAP_SIZE                 (0xE0000)

/** @brief The send of the sounds to the echo of the room (the DSP of the SCSP: the sounds have no echo of their own):
 *  -12 dB */
#define SOUND_REVERB                    (5)

bool                            load_sound(const char * const name, jo_sound * const sound)
{
    if (!jo_audio_load_wav(name, sound))
        return (false);
    sound->reverb = SOUND_REVERB;
    // (in the sound RAM: the work RAM stays free, a sound is not copied when it plays; full: it stays in the work RAM)
    jo_audio_make_resident(sound);
    return (true);
}

#ifdef JO_COMPILE_WITH_AUDIO_DSP_SUPPORT

/** @brief The echo of each cell (the rooms of the engine, jo_audio_reverb_presets; the rooms in the order of the level,
 *  then the duct; the cells of the doors after them keep the echo of the room the agent comes from, see
 *  jo_audio_set_cell_reverbs()) */
static const unsigned char      cell_echoes[] =
{
    JO_AUDIO_REVERB_TILES,      // washroom
    JO_AUDIO_REVERB_TILES,      // corridor
    JO_AUDIO_REVERB_ROOM,       // storage
    JO_AUDIO_REVERB_TILES,      // hall
    JO_AUDIO_REVERB_ROOM,       // lab
    JO_AUDIO_REVERB_ROOM,       // guards
    JO_AUDIO_REVERB_ROOM,       // office
    JO_AUDIO_REVERB_CONCRETE,   // gallery
    JO_AUDIO_REVERB_STEEL,      // airlock
    JO_AUDIO_REVERB_CONCRETE,   // stairs
    JO_AUDIO_REVERB_CONCRETE,   // lowhall
    JO_AUDIO_REVERB_HALL,       // bottling: 2 floors high, the tanks
    JO_AUDIO_REVERB_HALL,       // walkway
    JO_AUDIO_REVERB_HALL,       // stairs2
    JO_AUDIO_REVERB_HALL,       // landing
    JO_AUDIO_REVERB_STEEL,      // duct
    JO_AUDIO_REVERB_STEEL,      // ducthole
    JO_AUDIO_REVERB_STEEL,      // ductend
};

/** @brief The room of the agent for its echo: its floor up to this much over his feet (world units: the stairs) */
#define ECHO_CELL_STEP                  (32)

#endif

/** @brief The grunt of the agent when he is hit (a recording): played by the SCSP (the 68000
 *  driver programs its slot, the DSP adds the echo of the room), a little higher or lower each time (its sample rate) */
static jo_sound                 hurt_sound;
static bool                     hurt_sound_loaded = false;
/** @brief The grunt again after this (frames: a burst of the guards is one grunt, not a stutter) */
#define HURT_SOUND_FRAMES               (10)
/** @brief Its pitch: from - to + this percent */
#define HURT_SOUND_PITCH_RANGE          (6)

void                            hurt_player(const int damage)
{
    static int                  last_sound_frame = -HURT_SOUND_FRAMES;
    jo_sound                    grunt;

    if (player_health <= 0)
        return;
    player_health = JO_MAX(0, player_health - damage);
    hurt_frames = HURT_FLASH_FRAMES;
    jo_effect_flash(120, 0, 0, HURT_FLASH_FRAMES);
    if (hurt_sound_loaded && frame_counter - last_sound_frame >= HURT_SOUND_FRAMES)
    {
        last_sound_frame = frame_counter;
        // (a copy played at another rate: the same samples in the sound RAM)
        grunt = hurt_sound;
        grunt.sample_rate = jo_audio_random_sample_rate(&hurt_sound, HURT_SOUND_PITCH_RANGE);
        jo_audio_stop_channel(CHANNEL_VOICE);
        jo_audio_play_sound_on_channel(&grunt, CHANNEL_VOICE);
    }
}

/** @brief The damage of an explosion (an explosive barrel, see jo_entities_damage_area()) on the agent: less far from it */
static void                     player_area_damage(const jo_pos3D_fixed * const center, const int radius, const int damage,
                                                   jo_entity * const source)
{
    int                         dx;
    int                         dy;
    int                         dz;
    int                         d;

    JO_UNUSED_ARG(source);
    // (the distance to the middle of the body)
    dx = JO_ABS(jo_fixed2int(player_x - center->x));
    dy = JO_ABS(jo_fixed2int(player_y - center->y) - EYE_HEIGHT / 2);
    dz = JO_ABS(jo_fixed2int(player_z - center->z));
    if (dx >= radius || dy >= radius || dz >= radius)
        return;
    d = (int)jo_sqrt((unsigned int)(dx * dx + dy * dy + dz * dz)) - PLAYER_RADIUS;
    if (d >= radius)
        return;
    hurt_player(damage * (radius - JO_MAX(d, 0)) / radius);
}

/** @brief The camera: the matrix of the view (the current matrix must be the identity) */
static void                     set_camera(void)
{
    jo_pos3D_fixed              eye;

    player_eye(&eye);
    jo_3d_rotate_matrix_x(pitch);
    jo_3d_rotate_matrix_y(-yaw);
    jo_3d_translate_matrix_fixed(-eye.x, -eye.y, -eye.z);
}

/** @brief The share of the entities drawn by the slave CPU in this frame (see jo_entities_auto_slave_share()) */
static int                      entities_slave_share(void)
{
    int                         share;

    share = jo_entities_auto_slave_share();
    return (share);
}

/** @brief What the slave CPU draws before its part of the cells: its entities (the job of the slave CPU) */
static void                     slave_entities(void)
{
    jo_entities_draw_slave();
}

/** @brief The world: the cells seen from the camera (shared by the 2 CPUs), the entities (the slave CPU), the impacts */
static void                     draw_world(void)
{
    jo_pos3D_fixed              eye;

    player_eye(&eye);
    jo_3d_push_matrix();
    {
        set_camera();
        jo_3d_set_depth_bias(WORLD_DEPTH_BIAS);
        jo_cells_prepare(&eye);
        // The entities seen, their tints, the ones of the slave CPU (before its job)
        jo_entities_prepare_draw(entities_slave_share());
        jo_3d_slave_begin();
        // (the entities of the slave CPU, then the cells shared by the 2 CPUs: half of the polygons of the frame to each
        // one, the share balanced at each frame)
        jo_cells_draw_prepared_on_both_cpus(slave_entities, jo_entities_polygon_count(true));
        jo_cells_draw_mirror(JO_NULL);
        // The glows of the lamps (VDP2 layers, placed with the camera: after the cells, their rectangles)
        jo_3d_glows_draw(&eye);
        // (the entities of the master CPU: the ones with a draw callback after the ones of the slave CPU)
        jo_entities_draw();
        billboards_draw();
        // The fire and the smoke of the explosions (the explosive barrels)
        jo_effects_draw();
        impacts_draw();
        guards_draw_blood();
        jo_core_wait_for_slave();
        jo_cells_balance_share();
        jo_3d_slave_end();
    }
    jo_3d_pop_matrix();
}

/** @brief The message and the pause */
static void                     draw_texts(void)
{
    static bool                 message_shown = false;

    if (message_frames > 0)
    {
        --message_frames;
        jo_printf(2, 25, "%s", message);
        message_shown = true;
    }
    else if (message_shown)
    {
        // (cleared once: a printf each frame cost 2 % of the master CPU)
        jo_printf(2, 25, "                                      ");
        message_shown = false;
    }
    if (paused)
        jo_printf(17, 13, "PAUSED");
    else
        jo_printf(17, 13, "      ");
}


static void                     my_draw(void)
{
    jo_pos3D_fixed              feet;

    ++frame_counter;
    // X + Y + Z: the wireframe mode (the polygons drawn as their outline, to find a bug), on and off (when the last of the 3
    // is pressed)
    if (jo_is_pad1_key_pressed(JO_KEY_X) && jo_is_pad1_key_pressed(JO_KEY_Y) && jo_is_pad1_key_pressed(JO_KEY_Z) &&
        (jo_is_pad1_key_down(JO_KEY_X) || jo_is_pad1_key_down(JO_KEY_Y) || jo_is_pad1_key_down(JO_KEY_Z)))
        jo_3d_set_wireframe(!jo_3d_is_wireframe());
    if (jo_is_pad1_key_down(JO_KEY_START))
        paused = !paused;
    if (!paused)
    {
        // (the sounds heard where the agent is: before his move, the doors he opens; after it, the rest)
        jo_audio_set_listener(player_x, player_z, yaw);
        player_update();
        jo_audio_set_listener(player_x, player_z, yaw);
        update_eye_height();
#ifdef JO_COMPILE_WITH_AUDIO_DSP_SUPPORT
        jo_audio_update_cell_reverb(player_x, player_y, player_z, ECHO_CELL_STEP);
#endif
        weapon_update();
        feet.x = player_x;
        feet.y = player_y;
        feet.z = player_z;
        jo_entities_update(&feet, FRAME_MS);
        doors_lights_update(FRAME_MS);
        guards_update_blood(FRAME_MS);
        jo_effects_update();
    }
    draw_world();
    weapon_draw();
    hud_draw();
    draw_texts();
}

/** @brief Put the agent on the spawn of the level */
static void                     place_player(void)
{
    jo_entity                   *spawn;
    int                         floor;

    spawn = jo_entity_find("start");
    if (spawn != JO_NULL)
    {
        player_x = spawn->position.x;
        player_y = spawn->position.y;
        player_z = spawn->position.z;
        yaw = spawn->yaw;
    }
    pitch = 0;
    (void)floor;
}



void                            jo_main(void)
{
    jo_level                    *level;

    jo_core_init(JO_COLOR_Black);
    // The low work RAM extends the memory of jo_malloc() (after the high work RAM: the rooms of the bigger level need it;
    // the SH-2 DMA reads it, not the SCU DMA nor the DSP: the engine checks it, see jo_3d_enable_dsp())
    jo_add_memory_zone((unsigned char *)LWRAM_HEAP_ADDRESS, LWRAM_HEAP_SIZE);
    // The VDP1 commands of the weapon and of the HUD (drawn after the polygons of the slave CPU are added): kept for them (45 at
    // most measured, all the guards alerted in the bottling room: the table was full, "Too many VDP1 commands in a frame")
    jo_3d_slave_set_kept_commands(56);
    jo_core_tv_on();
    // 75 degrees of horizontal field of view (about 60 degrees of vertical field of view on a 4:3 screen)
    jo_3d_perspective_angle(75);
    jo_3d_display_level(5);
    jo_3d_set_guard_band(WORLD_GUARD_BAND);
    // The rooms cover the whole screen at each frame: the frame buffer is not cleared (the polygon that cleared it cost
    // the VDP1 4 ms per frame)
    jo_3d_set_frame_clear(false);
    // (the high work RAM kept for the models of the persons, given to them after the level is loaded: see guards_load())
    guards_reserve_fast_memory();
    // The weapons (cd/DEFS.JOL), the classes of the game, then the level: its rooms and its entities
    level = jo_level_load("DEFS.JOL");
    if (level != JO_NULL)
    {
        jo_weapons_load(level);
        jo_level_free(level);
    }
    doors_register();
    guards_register();
    props_register();
    level = jo_level_load("LEVEL.JOL");
    if (level != JO_NULL)
    {
        jo_cells_load(level);
#ifdef JO_COMPILE_WITH_AUDIO_DSP_SUPPORT
        jo_audio_set_cell_reverbs(jo_audio_reverb_presets, cell_echoes, JO_COUNT_OF(cell_echoes));
#endif
        jo_entities_set_area_damage_callback(player_area_damage);
        // (the table of the entities and their data in the high work RAM, see guards_reserve_fast_memory())
        guards_release_entity_memory();
        jo_entities_load(level);
        jo_level_free(level);
    }
    doors_glows_init();
    hud_load();
    guards_load();
    weapon_load();
    hurt_sound_loaded = load_sound("HURT.WAV", &hurt_sound);
    player_init();
    place_player();
    jo_effect_fade(255, 0);
    jo_effect_fade(0, 20);
    // The music: the track 2 of the CD (music.wav next to the makefile: the cue sheet puts the audio files after the
    // data track), in a loop. Started after the loading: the CD drive reads the files or plays the music, not both
    // (at half the level of the CD audio, -6 dB: at the full level the music covered the sounds of the game)
    jo_audio_set_cd_volume(JO_AUDIO_CD_VOLUME_MAX - 1);
    jo_audio_play_cd_track(2, 2, true);
    jo_core_add_callback(my_draw);
    jo_core_run();
}

/*
** END OF FILE
*/
