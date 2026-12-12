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
** The reverberation of the DSP of the SCSP (JO_COMPILE_WITH_AUDIO_DSP_MODULE = 1): the rooms of the engine
** (jo_audio_reverb_presets), each setting changed while the sounds play, the same sound dry and in the room.
** The sounds are dry (the WAV files of the cd folder): the DSP makes the echo, the sound RAM keeps only the sounds.
**
** L / R: the room       Up / Down: a setting       Left / Right: its value       START: the settings of the room again
** A: play the sound     B: the next sound          C: the echo off and on (dry)  X: the sound again and again
*/

#include <jo/jo.h>

/*
** The screen (cd/BG.TGA, see tools/make_assets.py: its panels)
*/

/** @brief The plain panel of the curve: filled again before the curve is drawn (its color in the image) */
#define PANEL_COLOR             JO_COLOR_RGB(16, 24, 32)
/** @brief The curve: the time from left to right, the level from 0 dB (top) to -60 dB (bottom), the middles of the rows of
 *  their labels; the area filled again around it */
#define PLOT_LEFT               (48)
#define PLOT_TOP                (148)
#define PLOT_WIDTH              (240)
#define PLOT_HEIGHT             (56)
#define PLOT_DB_MIN             (60)
#define PLOT_TICKS              (4)
#define PLOT_FILL_MARGIN        (3)
#define PLOT_DB_STEP            (20)
/** @brief The shortest time shown by the curve (ms), doubled until the echo fits */
#define SPAN_MIN_MS             (250)
#define GRID_COLOR              JO_COLOR_RGB(48, 64, 80)
#define DIRECT_COLOR            JO_COLOR_White
#define EARLY_COLOR             JO_COLOR_RGB(200, 200, 200)
#define LOW_COLOR               JO_COLOR_Yellow
#define HIGH_COLOR              JO_COLOR_Green

/** @brief The text (columns and rows of jo_printf()): the panel of the settings, the panel of the keys, the panel of the
 *  curve */
#define TEXT_LEFT               (2)
#define ROW_TITLE               (1)
#define ROW_ROOM                (3)
#define ROW_SETTINGS            (5)
#define ROW_SOUND               (11)
#define ROW_STATE               (12)
#define KEYS_LEFT               (31)
#define ROW_LEGEND              (16)
#define LEGEND_BASS             (8)
#define LEGEND_TREBLE           (22)
#define ROW_DB_TOP              (18)
#define ROW_DB_BOTTOM           (25)
#define ROW_TIME                (26)
#define TIME_COLUMN_LAST        (37)
#define TIME_LABEL_SIZE         (8)
#define CHARACTER_SIZE          (8)
/** @brief The names of the rooms and of the sounds: their place (the longest one and the mark of a changed room) */
#define NAME_WIDTH              (16)

/** @brief The keys (their panel) */
#define KEY_LINES               (9)
static const unsigned char      key_rows[KEY_LINES] = {1, 3, 4, 5, 6, 8, 9, 11, 12};
static const char * const       key_lines[KEY_LINES] =
{
    "LR room", "A  play", "B sound", "C   dry", "X  loop", "Pad:", " values", "START:", " reset"
};

/*
** The settings
*/

typedef enum
{
    SETTING_DECAY = 0,
    SETTING_DAMPING,
    SETTING_EARLY,
    SETTING_TAIL,
    SETTING_SEND,
    SETTING_COUNT
}                               setting;

#define DECAY_FINE_LIMIT        (2000)
#define DECAY_FINE_STEP         (50)
#define DECAY_COARSE_STEP       (250)
#define DEFAULT_SEND            (6)
/** @brief A held direction: the value changes faster after this (VBLANKs) */
#define REPEAT_FAST_AFTER       (60)
#define REPEAT_FAST_FACTOR      (4)
/** @brief X: the sound again after its echo (ms after the decay time) */
#define LOOP_GAP_MS             (600)
#define MS_PER_SECOND           (1000)
#define MS_PER_TENTH            (100)
#define SOUND_CHANNEL           (0)

static const char * const       room_names[JO_AUDIO_REVERB_PRESET_COUNT] =
{
    "Furnished room", "Tiles", "Concrete", "Steel", "Large hall", "Cave", "Cathedral"
};

static const char * const       setting_names[SETTING_COUNT] = {"Decay", "Damping", "Early", "Tail", "Send"};

#define SOUND_COUNT             (7)
static const char * const       sound_files[SOUND_COUNT] =
{
    "CLAP.WAV", "PLUCK.WAV", "DRUM.WAV", "HURT.WAV", "SHOT.WAV", "GLASS.WAV", "DOOR.WAV"
};
static const char * const       sound_names[SOUND_COUNT] =
{
    "Hand clap", "Plucked string", "Snare drum", "Voice", "Pistol shot", "Broken glass", "Door"
};

static jo_sound                 sounds[SOUND_COUNT];
static bool                     sound_loaded[SOUND_COUNT];
static jo_audio_reverb          reverb;
static int                      room = JO_AUDIO_REVERB_HALL;
static int                      send = DEFAULT_SEND;
static int                      selected = SETTING_DECAY;
static int                      sound = 0;
static bool                     dry = false;
static bool                     looping = true;
static bool                     custom = false;
static jo_audio_reverb_response echo;
static jo_input_repeat          left_key;
static jo_input_repeat          right_key;
static unsigned int             loop_start = 0;
static bool                     curve_dirty = true;

/** @brief The time shown by the curve (ms): the decay and the start of the tail in it */
static int                      curve_span_ms(void)
{
    int                         span;

    for (span = SPAN_MIN_MS; span < echo.tail_start_ms + echo.bass_decay_ms && span < JO_AUDIO_REVERB_DECAY_MAX * 2; span *= 2)
        ;
    return (span);
}

static int                      plot_x(const int ms, const int span)
{
    return (PLOT_LEFT + ms * PLOT_WIDTH / span);
}

static int                      plot_y(const int db)
{
    return (PLOT_TOP + JO_MIN(-db, PLOT_DB_MIN) * PLOT_HEIGHT / PLOT_DB_MIN);
}

/** @brief A tail: from its level at its start down by 60 dB in its decay, to the bottom of the curve or its right side */
static void                     draw_tail(const int decay, const int span, const jo_color color)
{
    int                         end_ms;
    int                         end_db;

    end_ms = echo.tail_start_ms + decay * (PLOT_DB_MIN + echo.tail_db) / JO_AUDIO_REVERB_DECAY_DB;
    end_db = -PLOT_DB_MIN;
    if (end_ms > span)
    {
        end_ms = span;
        end_db = echo.tail_db - JO_AUDIO_REVERB_DECAY_DB * (span - echo.tail_start_ms) / decay;
    }
    if (end_ms <= echo.tail_start_ms)
        return;
    jo_vdp2_draw_bitmap_nbg1_line(plot_x(echo.tail_start_ms, span), plot_y(echo.tail_db), plot_x(end_ms, span), plot_y(end_db), color);
}

/** @brief A time under its tick of the curve (the label centered, inside the panel) */
static void                     print_time(const int x, const int ms)
{
    char                        label[TIME_LABEL_SIZE];
    int                         length;
    int                         column;

    if (ms < MS_PER_SECOND)
        length = jo_sprintf(label, "%dms", ms);
    else if (ms % MS_PER_SECOND == 0)
        length = jo_sprintf(label, "%ds", ms / MS_PER_SECOND);
    else
        length = jo_sprintf(label, "%d.%ds", ms / MS_PER_SECOND, (ms % MS_PER_SECOND) / MS_PER_TENTH);
    column = JO_CLAMP((x + CHARACTER_SIZE / 2) / CHARACTER_SIZE - (length + 1) / 2, TEXT_LEFT, TIME_COLUMN_LAST - length + 1);
    jo_printf(column, ROW_TIME, "%s", label);
}

/** @brief The echo of a click with these settings: the direct sound, the reflections of the walls, the tail of the low and
 *  of the high frequencies (computed from the settings, not measured) */
static void                     draw_curve(void)
{
    int                         span;
    int                         db;
    int                         i;
    int                         x;

    jo_audio_get_reverb_response(&reverb, (unsigned char)send, &echo);
    span = curve_span_ms();
    jo_vdp2_fill_bitmap_nbg1_rect(PLOT_LEFT - PLOT_FILL_MARGIN, PLOT_TOP - PLOT_FILL_MARGIN, PLOT_WIDTH + 2 * PLOT_FILL_MARGIN + 1,
                                  PLOT_HEIGHT + 2 * PLOT_FILL_MARGIN + 1, PANEL_COLOR);
    jo_clear_screen_line(ROW_TIME);
    for (db = 0; db <= JO_AUDIO_REVERB_DECAY_DB; db += PLOT_DB_STEP)
        jo_vdp2_draw_bitmap_nbg1_line(PLOT_LEFT, plot_y(-db), PLOT_LEFT + PLOT_WIDTH, plot_y(-db), GRID_COLOR);
    for (i = 0; i <= PLOT_TICKS; ++i)
    {
        x = PLOT_LEFT + i * PLOT_WIDTH / PLOT_TICKS;
        jo_vdp2_draw_bitmap_nbg1_line(x, PLOT_TOP, x, PLOT_TOP + PLOT_HEIGHT, GRID_COLOR);
        print_time(x, span * i / PLOT_TICKS);
    }
    jo_vdp2_draw_bitmap_nbg1_line(PLOT_LEFT, PLOT_TOP, PLOT_LEFT, PLOT_TOP + PLOT_HEIGHT, DIRECT_COLOR);
    if (dry)
        return;
    for (i = 0; i < JO_AUDIO_REVERB_EARLY_COUNT; ++i)
    {
        if (echo.early_db[i] == JO_AUDIO_REVERB_SILENT_DB)
            continue;
        x = plot_x(echo.early_ms[i], span);
        jo_vdp2_draw_bitmap_nbg1_line(x, plot_y(echo.early_db[i]), x, PLOT_TOP + PLOT_HEIGHT, EARLY_COLOR);
    }
    if (echo.tail_db == JO_AUDIO_REVERB_SILENT_DB)
        return;
    draw_tail(echo.treble_decay_ms, span, HIGH_COLOR);
    draw_tail(echo.bass_decay_ms, span, LOW_COLOR);
}

static int                      setting_value(const int index)
{
    switch (index)
    {
        case SETTING_DECAY: return (reverb.decay_ms);
        case SETTING_DAMPING: return (reverb.damping);
        case SETTING_EARLY: return (reverb.early);
        case SETTING_TAIL: return (reverb.tail);
        default: return (send);
    }
}

static void                     print_screen(void)
{
    char                        name[NAME_WIDTH + 1];
    int                         i;

    jo_printf(TEXT_LEFT, ROW_TITLE, "REVERB OF THE SCSP DSP");
    jo_sprintf(name, "%s%s", room_names[room], custom ? "*" : "");
    jo_printf(TEXT_LEFT, ROW_ROOM, "Room    %-*s", NAME_WIDTH, name);
    for (i = 0; i < SETTING_COUNT; ++i)
    {
        jo_set_printf_color_index(i == selected ? JO_COLOR_INDEX_Yellow : JO_COLOR_INDEX_White);
        if (i == SETTING_DECAY)
            jo_printf(TEXT_LEFT, ROW_SETTINGS + i, "%c %-8s %5d ms  ", i == selected ? '>' : ' ', setting_names[i], reverb.decay_ms);
        else if (i == SETTING_SEND && send == 0)
            jo_printf(TEXT_LEFT, ROW_SETTINGS + i, "%c %-8s   off     ", i == selected ? '>' : ' ', setting_names[i]);
        else if (i == SETTING_SEND)
            jo_printf(TEXT_LEFT, ROW_SETTINGS + i, "%c %-8s %5d dB  ", i == selected ? '>' : ' ', setting_names[i],
                      -(JO_AUDIO_REVERB_SEND_MAX - send) * JO_AUDIO_REVERB_SEND_STEP_DB);
        else
            jo_printf(TEXT_LEFT, ROW_SETTINGS + i, "%c %-8s %5d     ", i == selected ? '>' : ' ', setting_names[i], setting_value(i));
    }
    jo_set_printf_color_index(JO_COLOR_INDEX_White);
    jo_printf(TEXT_LEFT, ROW_SOUND, "Sound   %-*s", NAME_WIDTH, sound_loaded[sound] ? sound_names[sound] : "(not loaded)");
    jo_printf(TEXT_LEFT, ROW_STATE, "Echo    %s  %s   ", dry ? "off (dry)" : "on       ", looping ? "loop" : "    ");
    for (i = 0; i < KEY_LINES; ++i)
        jo_printf(KEYS_LEFT, key_rows[i], "%s", key_lines[i]);
    jo_printf(TEXT_LEFT, ROW_DB_TOP, "0dB");
    jo_printf(TEXT_LEFT, ROW_DB_BOTTOM, "-60");
    jo_printf(TEXT_LEFT, ROW_LEGEND, "| walls");
    jo_set_printf_color_index(JO_COLOR_INDEX_Yellow);
    jo_printf(TEXT_LEFT + LEGEND_BASS, ROW_LEGEND, "bass %dms  ", reverb.decay_ms);
    jo_set_printf_color_index(JO_COLOR_INDEX_Green);
    jo_printf(TEXT_LEFT + LEGEND_TREBLE, ROW_LEGEND, "treble %dms  ", echo.treble_decay_ms);
    jo_set_printf_color_index(JO_COLOR_INDEX_White);
}

static void                     apply_reverb(void)
{
    jo_audio_set_reverb(dry ? JO_NULL : &reverb);
    curve_dirty = true;
}

static void                     select_room(const int index)
{
    room = (index + JO_AUDIO_REVERB_PRESET_COUNT) % JO_AUDIO_REVERB_PRESET_COUNT;
    reverb = jo_audio_reverb_presets[room];
    custom = false;
    apply_reverb();
}

static void                     play(void)
{
    if (!sound_loaded[sound])
        return;
    sounds[sound].reverb = (unsigned char)send;
    jo_audio_stop_channel(SOUND_CHANNEL);
    jo_audio_play_sound_on_channel(&sounds[sound], SOUND_CHANNEL);
    loop_start = jo_core_get_vblank_count();
}

static void                     change_setting(const int direction, const jo_input_repeat * const key)
{
    int                         step;

    step = jo_input_repeat_held_vblanks(key) > REPEAT_FAST_AFTER ? REPEAT_FAST_FACTOR : 1;
    switch (selected)
    {
        case SETTING_DECAY:
            step *= reverb.decay_ms < DECAY_FINE_LIMIT || (reverb.decay_ms == DECAY_FINE_LIMIT && direction < 0) ?
                    DECAY_FINE_STEP : DECAY_COARSE_STEP;
            reverb.decay_ms = (unsigned short)JO_CLAMP(reverb.decay_ms + direction * step, JO_AUDIO_REVERB_DECAY_MIN, JO_AUDIO_REVERB_DECAY_MAX);
            break;
        case SETTING_DAMPING:
            reverb.damping = (unsigned char)JO_CLAMP(reverb.damping + direction * step, 0, JO_AUDIO_REVERB_SETTING_MAX);
            break;
        case SETTING_EARLY:
            reverb.early = (unsigned char)JO_CLAMP(reverb.early + direction * step, 0, JO_AUDIO_REVERB_SETTING_MAX);
            break;
        case SETTING_TAIL:
            reverb.tail = (unsigned char)JO_CLAMP(reverb.tail + direction * step, 0, JO_AUDIO_REVERB_SETTING_MAX);
            break;
        default:
            send = JO_CLAMP(send + direction, 0, JO_AUDIO_REVERB_SEND_MAX);
            if (jo_audio_is_channel_playing(SOUND_CHANNEL))
                jo_audio_set_channel_reverb(SOUND_CHANNEL, (unsigned char)send);
            curve_dirty = true;
            return;
    }
    custom = true;
    apply_reverb();
}

static void                     update_input(void)
{
    if (jo_is_pad1_key_down(JO_KEY_L))
        select_room(room - 1);
    if (jo_is_pad1_key_down(JO_KEY_R))
        select_room(room + 1);
    if (jo_is_pad1_key_down(JO_KEY_START))
        select_room(room);
    if (jo_is_pad1_key_down(JO_KEY_UP))
        selected = (selected + SETTING_COUNT - 1) % SETTING_COUNT;
    if (jo_is_pad1_key_down(JO_KEY_DOWN))
        selected = (selected + 1) % SETTING_COUNT;
    if (jo_is_pad1_key_repeated(JO_KEY_LEFT, &left_key))
        change_setting(-1, &left_key);
    if (jo_is_pad1_key_repeated(JO_KEY_RIGHT, &right_key))
        change_setting(1, &right_key);
    if (jo_is_pad1_key_down(JO_KEY_A))
        play();
    if (jo_is_pad1_key_down(JO_KEY_B))
    {
        sound = (sound + 1) % SOUND_COUNT;
        play();
    }
    if (jo_is_pad1_key_down(JO_KEY_C))
    {
        dry = !dry;
        apply_reverb();
    }
    if (jo_is_pad1_key_down(JO_KEY_X))
    {
        looping = !looping;
        if (looping)
            play();
    }
}

static void                     my_draw(void)
{
    if (jo_is_pad1_available())
        update_input();
    if (looping && (jo_core_get_vblank_count() - loop_start) * MS_PER_SECOND >=
                   (unsigned int)(reverb.decay_ms + LOOP_GAP_MS) * (unsigned int)jo_core_get_refresh_rate())
        play();
    if (curve_dirty)
    {
        draw_curve();
        curve_dirty = false;
    }
    print_screen();
}

static void                     load_sounds(void)
{
    int                         i;

    for (JO_ZERO(i); i < SOUND_COUNT; ++i)
    {
        sound_loaded[i] = jo_audio_load_wav(sound_files[i], &sounds[i]);
        if (sound_loaded[i])
            jo_audio_make_resident(&sounds[i]);
    }
}

void                            jo_main(void)
{
    jo_core_init(JO_COLOR_Black);
    jo_set_background_tga(JO_ROOT_DIR, "BG.TGA", JO_COLOR_Transparent);
    load_sounds();
    select_room(room);
    // (the sound plays again and again from the start: X stops it)
    play();
    jo_core_add_callback(my_draw);
    jo_core_run();
}

/*
** END OF FILE
*/
