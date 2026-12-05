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
** The song (cd/SONG.JOT) is made from song.xm, an XM of 8 channels (any tracker that saves XM or MOD files):
**
**     python3 ../../Compiler/COMMON/jo_tracker.py song.xm cd/SONG.JOT
**
** The 68000 plays it (JO_COMPILE_WITH_AUDIO_TRACKER_MODULE = 1 in the makefile): its tempo doesn't depend on the frame
** rate, the SH-2 only sends the commands. The song takes the last 4 channels of the sounds (one for 2 channels of the
** song): the sounds play on the others
*/

#define SONG_VOLUME_STEP        (8)

static jo_song                  song;
static jo_sound                 blop;
static unsigned char            volume = JO_MAX_AUDIO_VOLUME;

void                            my_draw(void)
{
    jo_printf(1, 9, "State:    %-8s", !jo_audio_is_song_playing() ? "stopped" : (jo_audio_is_song_paused() ? "paused" : "playing"));
    jo_printf(1, 10, "Order:    %2d  ", jo_audio_get_song_order());
    jo_printf(1, 11, "Row:      %2d  ", jo_audio_get_song_row());
    jo_printf(1, 12, "Loops:    %2d  ", jo_audio_get_song_loops());
    jo_printf(1, 13, "Volume:   %3d ", volume);
    jo_printf(1, 14, "Channels: %3d%% ", jo_audio_usage_percent());
    jo_printf(1, 16, "%-38s", jo_get_last_error());
}

void                            my_gamepad(void)
{
    if (!jo_is_pad1_available())
        return;
    if (jo_is_pad1_key_down(JO_KEY_START))
    {
        if (jo_audio_is_song_playing())
            jo_audio_stop_song();
        else
            jo_audio_play_song(&song, true);
    }
    if (jo_is_pad1_key_down(JO_KEY_B))
    {
        if (jo_audio_is_song_paused())
            jo_audio_resume_song();
        else
            jo_audio_pause_song();
    }
    if (jo_is_pad1_key_down(JO_KEY_A))
        jo_audio_play_sound(&blop);
    if (jo_is_pad1_key_down(JO_KEY_UP) || jo_is_pad1_key_down(JO_KEY_DOWN))
    {
        if (jo_is_pad1_key_down(JO_KEY_UP))
            volume = (unsigned char)JO_MIN(volume + SONG_VOLUME_STEP, JO_MAX_AUDIO_VOLUME);
        else
            volume = (unsigned char)JO_MAX(volume - SONG_VOLUME_STEP, JO_MIN_AUDIO_VOLUME);
        jo_audio_set_song_volume(volume);
    }
}

void                            jo_main(void)
{
    jo_core_init(JO_COLOR_DarkGray);
    jo_audio_load_pcm("A.PCM", JoSoundMono16Bit, &blop);
    blop.sample_rate = 32000;
    if (jo_audio_load_song("SONG.JOT", &song))
        jo_audio_play_song(&song, true);
    jo_printf(1, 1, "Tracker music (XM, 8 channels)");
    jo_printf(1, 3, "Start: play / stop");
    jo_printf(1, 4, "B:     pause / resume");
    jo_printf(1, 5, "A:     a sound over the song");
    jo_printf(1, 6, "Up / Down: volume of the song");
    jo_core_add_callback(my_draw);
    jo_core_add_callback(my_gamepad);
    jo_core_run();
}

/*
** END OF FILE
*/
