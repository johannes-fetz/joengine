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
/** @file audio.h
 *  @author Johannes Fetz
 *
 *  @brief Jo Engine Function prototypes for audio
 *  @bug No known bugs.
 */

#ifndef __JO_AUDIO_H__
# define __JO_AUDIO_H__

#ifdef __cplusplus
extern "C" {
#endif

#ifdef JO_COMPILE_WITH_AUDIO_SUPPORT

/** @brief Channels of sounds (2 slots of the SCSP each; the slots 16 and 17 take the CD audio; the last channel plays the
 *  sound of a movie while it plays, see jo_video_play()) */
# define JO_SOUND_MAX_CHANNEL       (14)

typedef enum
{
    JoSoundMono8Bit = (0x00 | 0x10),
    JoSoundMono16Bit = (0x00 | 0x00),
    JoSoundStereo8Bit = (0x80 | 0x10),
    JoSoundStereo16Bit = (0x80 | 0x00)
}                   jo_sound_mode;

typedef struct
{
    char            *data;
    unsigned int    data_length;
    jo_sound_mode   mode;
    unsigned char   current_playing_channel;
    unsigned int    sample_rate; // Sampling rate (Hz, 0: 44100), 1378 to 88200 (see jo_audio_set_channel_sample_rate())
    unsigned char   volume; // Change volume: 0 (JO_MIN_AUDIO_VOLUME) -> 127 (JO_MAX_AUDIO_VOLUME), 0.75 dB a step (8 less:
                            // half the amplitude; 64 is 47 dB lower, hardly heard)
    char            pan; // Adjust stereo: -128 (left speaker) -> 127 (right speaker)
    unsigned int    resident; // Kept in the sound RAM (jo_audio_make_resident()): its offset there + 1, 0: not resident
    unsigned char   reverb; // Its send to the reverberation (JO_COMPILE_WITH_AUDIO_DSP_MODULE): 0 (none), 1 to 7 (-36 to 0 dB, 6 dB steps)
}                   jo_sound;

/** @brief Default audio volume */
# define JO_DEFAULT_AUDIO_VOLUME    (127)
/** @brief Max audio volume available for jo_audio_set_volume()  */
# define JO_MAX_AUDIO_VOLUME        (127)
/** @brief Min audio volume available for jo_audio_set_volume()  */
# define JO_MIN_AUDIO_VOLUME        (0)

#ifdef JO_COMPILE_WITH_FS_SUPPORT

/** @brief Start the sound again as jo_core_init() does: the program of the 68000 (the sound driver, or its idle loop), the
 *  slots keyed off, the sounds loaded forgotten
 *  @remarks After the game used the 68000 and the sound RAM by itself (a video player that decodes its sound on the 68000)
 */
void	jo_audio_init(void);

/** @brief Play a track from the CD
 *  @param from_track First track index to play
 *  @param to_track Last track index to play
 *  @param repeat_infinitely Play tracks infinitely or not
 *  @details The track 1 is the data of the game (game.iso): the audio tracks start at 2. They are the audio files of
 *  the folder of the game (or of JO_CD_AUDIO_DIR in its makefile, e.g. JO_CD_AUDIO_DIR = tracks) in alphabetical order,
 *  the case ignored: with intro.wav and level1.wav, intro.wav is the track 2 and level1.wav the track 3 (01_intro.wav,
 *  02_level1.wav... keep the order you want). The WAV files must be PCM, 44100 Hz, 16 bits, stereo (the format of a
 *  CD). game.cue, made at each build, gives the number of each track.
 *  @remarks JO_CD_SECTOR_SIZE = 2352 in the makefile makes a single image (game.bin with the data and the audio
 *  tracks, and game.cue): what the burning tools and all the emulators read. Mednafen refuses a cue sheet that points
 *  into a folder (JO_CD_AUDIO_DIR without JO_CD_SECTOR_SIZE = 2352) unless its setting filesys.untrusted_fip_check is 0
 *  @remarks A read of a file stops the CD audio. The drive is looked at during the first seconds (in jo_core_run(), not
 *  with a music streamed by jo_audio_play_music()): still paused, the play is sent again (a play lost, or stopped by a
 *  read done just after it); the files read in the background are waited for first
 *  @warning Requires JO_COMPILE_WITH_FS_MODULE
 */
void	jo_audio_play_cd_track(const int from_track, const int to_track, const bool repeat_infinitely);

/** @brief Stop playing audio track
 *  @warning Requires JO_COMPILE_WITH_FS_MODULE
 */
void	jo_audio_stop_cd(void);

/** @brief Pause the audio track played by jo_audio_play_cd_track()
 *  @remarks Nothing happens if the CD is not playing or already paused
 *  @remarks You can load files while the CD audio is paused
 *  @warning Requires JO_COMPILE_WITH_FS_MODULE
 */
void	jo_audio_pause_cd(void);

/** @brief Resume the audio track paused by jo_audio_pause_cd()
 *  @remarks The playback continues from the pause position until the end of the last track given to jo_audio_play_cd_track()
 *  @remarks Repeated tracks (repeat true): the CD drive then repeats from the pause position, not from the first track
 *  @remarks Nothing happens if the CD audio is not paused
 *  @warning Requires JO_COMPILE_WITH_FS_MODULE
 */
void	jo_audio_resume_cd(void);

/** @brief Check if the CD audio is paused (see jo_audio_pause_cd())
 *  @return true if the CD audio is paused
 *  @warning Requires JO_COMPILE_WITH_FS_MODULE
 */
bool	jo_audio_is_cd_paused(void);

/** @brief Check if the CD drive is playing
 *  @return true if the CD audio is playing
 *  @remarks Useful to know when the last track is finished (without repeat)
 *  @warning Requires JO_COMPILE_WITH_FS_MODULE
 *  @warning The CD drive is also in "play" status when a file is loading
 */
bool	jo_audio_is_cd_playing(void);

#endif

/** @brief Set the audio volume
 *  @param vol Volume level from 0 to 127
 *  @remarks The master volume of the sound chip has 16 levels: vol / 8 (0 to 7 give the level 0, 120 to 127 the level 15)
 */
void	jo_audio_set_volume(const unsigned char vol);

/** @brief Maximum level of the CD audio (see jo_audio_set_cd_volume()), the default */
# define JO_AUDIO_CD_VOLUME_MAX     (7)

/** @brief Set the level of the CD audio in the mix (the music tracks of the CD, see jo_audio_play_cd_track())
 *  @param level 0 (silent) to JO_AUDIO_CD_VOLUME_MAX (7, the default): each step halves the volume (-6 dB)
 *  @remarks The sounds are not changed: a music too loud for the sounds of the game is lowered with it
 */
void	jo_audio_set_cd_volume(const unsigned char level);

 /** @brief Checks whether a given audio channel is currently playing a sound
  *  @param channel Channel to check (0 to JO_SOUND_MAX_CHANNEL - 1)
  *  @return true if the channel is playing, false otherwise
  */
bool    jo_audio_is_channel_playing(const unsigned char channel);

/** @brief Play a sound on a specific channel
 *  @param sound Sound definition
 *  @param channel Channel (0 to JO_SOUND_MAX_CHANNEL - 1)
 *  @remarks Nothing is played if the channel is still playing a sound (see jo_audio_stop_channel())
 */
void	jo_audio_play_sound_on_channel(jo_sound * const sound, const unsigned char channel);

/** @brief Play a sound again and again on a specific channel, until the channel is stopped (an engine for instance)
 *  @param sound Sound definition
 *  @param channel Channel (0 to JO_SOUND_MAX_CHANNEL - 1)
 *  @remarks Nothing is played if the channel is still playing a sound (see jo_audio_stop_channel())
 *  @remarks See jo_audio_set_channel_sample_rate() and jo_audio_set_channel_volume() to change it while it plays
 */
void	jo_audio_play_sound_loop_on_channel(jo_sound * const sound, const unsigned char channel);

/** @brief Change the sampling rate of the sound played on a channel (its pitch: a faster engine for instance)
 *  @param channel Channel (0 to JO_SOUND_MAX_CHANNEL - 1)
 *  @param sample_rate Sampling rate (Hz, 1378 to 88200: 44100 / 32 to 44100 x 2)
 */
void	jo_audio_set_channel_sample_rate(const unsigned char channel, const unsigned int sample_rate);

/** @brief The sampling rate of a sound a little higher or lower, at random: the same sound played again does not sound
 *  repeated (a shot, a step, a cry)
 *  @param sound The sound (its sample_rate, 0: 44100)
 *  @param percent The rate goes from - to + this percent (5: a slight change, 15: another voice), up to 99
 *  @return The sampling rate: for the sample_rate of a copy of the sound, or for jo_audio_set_channel_sample_rate()
 */
unsigned int    jo_audio_random_sample_rate(const jo_sound * const sound, const int percent);

/** @brief Change the volume of the sound played on a channel
 *  @param channel Channel (0 to JO_SOUND_MAX_CHANNEL - 1)
 *  @param volume Volume: 0 (JO_MIN_AUDIO_VOLUME) to 127 (JO_MAX_AUDIO_VOLUME)
 */
void	jo_audio_set_channel_volume(const unsigned char channel, const unsigned char volume);

/** @brief Change the send of the sound played on a channel to the reverberation (JO_COMPILE_WITH_AUDIO_DSP_MODULE)
 *  @param channel Channel (0 to JO_SOUND_MAX_CHANNEL - 1)
 *  @param level 0 (none), 1 to 7 (-36 to 0 dB, 6 dB steps)
 */
void	jo_audio_set_channel_reverb(const unsigned char channel, const unsigned char level);

#ifdef JO_COMPILE_WITH_AUDIO_DSP_SUPPORT

/** @brief The decay of a room (jo_audio_reverb): the tail falls by JO_AUDIO_REVERB_DECAY_DB in decay_ms, from
 *  JO_AUDIO_REVERB_DECAY_MIN to JO_AUDIO_REVERB_DECAY_MAX ms */
# define JO_AUDIO_REVERB_DECAY_DB       (60)
# define JO_AUDIO_REVERB_DECAY_MIN      (50)
# define JO_AUDIO_REVERB_DECAY_MAX      (10000)
/** @brief The other settings of a room (damping, early, tail): 0 to this */
# define JO_AUDIO_REVERB_SETTING_MAX    (127)
/** @brief The send of a sound to the reverberation (its field reverb): 0 (none), 1 to this (0 dB), 6 dB per step */
# define JO_AUDIO_REVERB_SEND_MAX       (7)
# define JO_AUDIO_REVERB_SEND_STEP_DB   (6)

/** @brief The reverberation of a room (the DSP of the SCSP: jo_audio_set_reverb()) */
typedef struct
{
    unsigned short  decay_ms;   // The tail falls by 60 dB in this time (the low frequencies): 50 to 10000 ms
    unsigned char   damping;    // The high frequencies die faster: 0 (as the low ones) to 127 (much faster: a soft room)
    unsigned char   early;      // The level of the early reflections (the walls: 9 to 23 ms): 0 to 127
    unsigned char   tail;       // The level of the tail: 0 to 127
}                   jo_audio_reverb;

/** @brief Set the reverberation of the DSP of the SCSP (a room: the sounds whose field reverb is not 0 go there)
 *  @param reverb The room, JO_NULL: no reverberation
 *  @remarks Requires JO_COMPILE_WITH_AUDIO_DSP_MODULE = 1 in the makefile: its ring buffer takes the last 16 KB of the
 *  sound RAM. The sounds are mixed in mono into it, the reverberation is stereo
 *  @remarks Sounds without their own echo take less sound RAM: the DSP makes the echo of the room where they play
 */
void    jo_audio_set_reverb(const jo_audio_reverb * const reverb);

/** @brief Usual rooms (jo_audio_reverb_presets): jo_audio_set_reverb(&jo_audio_reverb_presets[JO_AUDIO_REVERB_TILES]) */
typedef enum
{
    JO_AUDIO_REVERB_ROOM = 0,       // A furnished room (an office, a bedroom): short and dull
    JO_AUDIO_REVERB_TILES,          // Tiles (a washroom, a kitchen, a tiled corridor): bright
    JO_AUDIO_REVERB_CONCRETE,       // Bare concrete (a basement, a car park, stairs)
    JO_AUDIO_REVERB_STEEL,          // Steel (a duct, an airlock, a container): short, many close reflections
    JO_AUDIO_REVERB_HALL,           // A large hall (a factory, a warehouse, a gym)
    JO_AUDIO_REVERB_CAVE,           // A cave, a tunnel of rock: long and dark
    JO_AUDIO_REVERB_CATHEDRAL,      // A cathedral, a vast stone room: very long
    JO_AUDIO_REVERB_PRESET_COUNT
}                   jo_audio_reverb_preset;

/** @brief The reverberations of the usual rooms (jo_audio_reverb_preset), also a table of jo_audio_set_cell_reverbs()
 *  @remarks Not in the game when it uses none of them
 */
extern const jo_audio_reverb    jo_audio_reverb_presets[JO_AUDIO_REVERB_PRESET_COUNT];

/** @brief The early reflections of the reverberation (the walls) */
# define JO_AUDIO_REVERB_EARLY_COUNT    (4)
/** @brief The level of a part of the echo that is not heard (no send, a setting at 0) */
# define JO_AUDIO_REVERB_SILENT_DB      (-128)

/** @brief The echo of a click in a room (jo_audio_get_reverb_response()): to draw it, to show the settings in ms and dB */
typedef struct
{
    unsigned short  early_ms[JO_AUDIO_REVERB_EARLY_COUNT];  // The reflections of the walls after the sound (ms)
    short           early_db[JO_AUDIO_REVERB_EARLY_COUNT];  // Their level from the sound itself (dB, JO_AUDIO_REVERB_SILENT_DB)
    unsigned short  tail_start_ms;                          // The tail starts there (ms)
    short           tail_db;                                // At this level (dB, JO_AUDIO_REVERB_SILENT_DB)
    unsigned short  bass_decay_ms;                          // The low frequencies fall by 60 dB in this time
    unsigned short  treble_decay_ms;                        // The highest ones in this time (shorter with the damping)
}                   jo_audio_reverb_response;

/** @brief The echo of a click played in a room (computed from the settings, as the DSP of the SCSP makes it)
 *  @param reverb The room
 *  @param send The send of the sound (its field reverb: 0 to 7)
 *  @param response The echo: its parts in ms and in dB from the sound itself
 */
void    jo_audio_get_reverb_response(const jo_audio_reverb * const reverb, const unsigned char send,
                                     jo_audio_reverb_response * const response);

#if defined(JO_COMPILE_WITH_FS_SUPPORT) && defined(JO_COMPILE_WITH_3D_SUPPORT)

/** @brief The echo of each room of a level of cells (jo/cell.h): the reverberation of the DSP of the SCSP changed when the
 *  player goes to a cell of another echo (see jo_audio_update_cell_reverb())
 *  @param reverbs The echoes (jo_audio_reverb: tiles, concrete, a furnished room, steel...): jo_audio_reverb_presets
 *  and the indexes of jo_audio_reverb_preset in cell_reverbs, or a table of the game
 *  @param cell_reverbs The echo of each cell (an index in reverbs), in the order of the cells of the level
 *  @param cell_count Number of cells in cell_reverbs (the cells after them keep the echo of the room the player comes from:
 *  the cells of the doors)
 *  @remarks The tables are kept (not copied); the next jo_audio_update_cell_reverb() sets the echo
 */
void    jo_audio_set_cell_reverbs(const jo_audio_reverb * const reverbs, const unsigned char * const cell_reverbs, const int cell_count);

/** @brief The echo of the room of the player (see jo_audio_set_cell_reverbs()): once per frame, it changes when he enters a
 *  room of another echo
 *  @param x Position of the player (world, Q16.16)
 *  @param y Position: the feet (Saturn Y)
 *  @param z Position
 *  @param step His cell: its floor can be this much over his feet (world units, see jo_cells_find())
 */
void    jo_audio_update_cell_reverb(const jo_fixed x, const jo_fixed y, const jo_fixed z, const int step);

#endif

#endif

#ifdef JO_COMPILE_WITH_AUDIO_DRIVER_SUPPORT

#ifndef JO_AUDIO_DRIVER_IMA_MAX_RATE
/** @brief The 68000 decodes the IMA ADPCM of the music and of the stream up to this rate (samples per second, of all the
 *  channels: 48000 is 48000 Hz mono or 24000 Hz stereo), the SH-2 beyond. Its decoder takes about 1 % of the 68000 per
 *  1000 samples per second (44100 Hz stereo: 83 %, too much with the commands of the sounds)
 *  @remarks CCFLAGS += -DJO_AUDIO_DRIVER_IMA_MAX_RATE=64000 (for example) to change it */
# define JO_AUDIO_DRIVER_IMA_MAX_RATE   (48000)
#endif

/** @brief Waveform of a tone */
typedef enum
{
    JoToneSine = 0,
    JoToneNoise = 1
}                   jo_tone_waveform;

/** @brief A tone made by the SCSP (no sample: a sine, FM, or the noise generator), see jo_audio_play_tone() */
typedef struct
{
    unsigned short      frequency;          // Hz (20 to 8000)
    unsigned short      end_frequency;      // The pitch glides to this frequency (Hz, 0: no glide)
    unsigned short      glide_ms;           // The time of the glide: 63 % of the way in this time
    unsigned short      decay_ms;           // The tone falls by 60 dB in this time (0: it plays until the channel is stopped)
    unsigned char       volume;             // 0 (JO_MIN_AUDIO_VOLUME) -> 127 (JO_MAX_AUDIO_VOLUME)
    char                pan;                // -128 (left speaker) -> 127 (right speaker)
    unsigned char       reverb;             // Send to the reverberation (JO_COMPILE_WITH_AUDIO_DSP_MODULE): 0 to 7
    unsigned char       modulation;         // FM: the index x 16 (16: 1 radian, 0: no FM); the second slot of the channel is the modulator
    unsigned char       modulator_ratio;    // FM: the frequency of the modulator / the frequency x 4 (4: the same frequency, 8: twice)
    unsigned char       tremolo;            // The depth of the tremolo (the amplitude LFO): 0 (none) to 7
    unsigned char       tremolo_rate;       // Its frequency: 0 to 31 (LFOF of the SCSP: 0.17 Hz to 96 Hz; 28: 38 Hz)
    jo_tone_waveform    waveform;
}                       jo_audio_tone;

/** @brief Play a tone made by the SCSP on a channel (FM, glide, tremolo, noise: no sample in the sound RAM)
 *  @param tone The tone
 *  @param channel Channel (0 to JO_SOUND_MAX_CHANNEL - 1): its 2 slots (the carrier and the FM modulator)
 *  @remarks Requires JO_COMPILE_WITH_AUDIO_DRIVER_MODULE = 1 in the makefile: the 68000 makes the glides (it changes
 *  the pitch each millisecond)
 *  @remarks Nothing is played if the channel is still playing a sound (see jo_audio_stop_channel())
 */
void    jo_audio_play_tone(const jo_audio_tone * const tone, const unsigned char channel);

/** @brief A note of a tune of tones (see jo_audio_play_tune()) */
typedef struct
{
    unsigned short      start_ms;           // Its start, from the start of the tune
    jo_audio_tone       tone;               // A volume of 0: a rest (the note before stops)
}                       jo_audio_note;

/** @brief Play a short tune of tones made by the SCSP on a channel (the jingle of a pickup, of a coin, of a menu, a
 *  siren): no sample in the sound RAM
 *  @param notes The notes, in the order of their start (read while the tune plays: a static or global array)
 *  @param count Number of notes
 *  @param channel Channel (0 to JO_SOUND_MAX_CHANNEL - 1)
 *  @remarks Requires JO_COMPILE_WITH_AUDIO_DRIVER_MODULE = 1 in the makefile
 *  @remarks Each note stops the one before. jo_core_run() starts them once a frame, before the callbacks: a note
 *  starts at the first frame at or after its time (by steps of 33 ms at 30 images per second)
 *  @remarks Another sound or tone played on the channel, or jo_audio_stop_channel(), stops the tune. The tune stops the
 *  sound playing on the channel
 */
void    jo_audio_play_tune(const jo_audio_note * const notes, const unsigned char count, const unsigned char channel);

#endif

/** @brief Play a sound on first available channel
 *  @param sound Sound definition
 */
void	jo_audio_play_sound(jo_sound * const sound);

/** @brief Stop a sound
 *  @param sound Sound definition
 */
void	jo_audio_stop_sound(const jo_sound * const sound);

/** @brief Stop the sound played on a channel
 *  @param channel Channel (0 to JO_SOUND_MAX_CHANNEL - 1)
 *  @remarks jo_audio_play_sound_on_channel() doesn't play on a busy channel: stop it first to restart a sound
 *  (for instance the shots of an automatic weapon, longer than the time between 2 shots)
 */
void	jo_audio_stop_channel(const unsigned char channel);

/** @brief Play a sound on the next channel of a group (first to first + count - 1 in turn): the oldest sound of the group
 *  is stopped (the shots of a burst, the impacts: each one heard from its start, none lost)
 *  @param sound Sound
 *  @param first First channel of the group
 *  @param count Channels of the group
 *  @param next The next channel of the group (0 to count - 1: keep it, 0 at the start), turned
 */
void    jo_audio_play_sound_on_next_channel(jo_sound * const sound, const int first, const int count, int * const next);

/** @brief The pan of a sound on a side of the listener (90 degrees): the other speaker 15 dB lower (the SCSP lowers it by
 *  3 dB per 8 of pan), still heard (see jo_audio_set_sound_position()) */
# define JO_AUDIO_SIDE_PAN                  (40)

/** @brief The listener of the sounds of a 3D game (the player, see jo_audio_set_sound_position()): set it when he moves or
 *  turns
 *  @param x Position on the ground (world)
 *  @param z Position on the ground
 *  @param yaw His direction (degrees, jo_sin() on X and jo_cos() on Z)
 */
void    jo_audio_set_listener(const jo_fixed x, const jo_fixed z, const int yaw);

/** @brief The volume and the pan of a sound heard from a position by the listener (jo_audio_set_listener()): lower with the
 *  distance, louder in the speaker of the side where it is (then play it)
 *  @param sound Sound (its volume and pan written)
 *  @param x Position of the sound on the ground (world)
 *  @param z Position on the ground
 *  @param volume Volume near the listener (0 to JO_MAX_AUDIO_VOLUME)
 *  @param range Distance where it is not heard any more (world units)
 *  @remarks 5 dB lower at a quarter of the range, 12 dB at half (about half as loud to the ear), 24 dB at three quarters
 */
void    jo_audio_set_sound_position(jo_sound * const sound, const jo_fixed x, const jo_fixed z, const int volume, const int range);

#ifdef JO_COMPILE_WITH_FS_SUPPORT

/** @brief Load PCM file from CD
 *  @param filename Pcm filename (example: A.PCM)
 *  @param mode PCM audio mode (JoSoundMono16Bit, etc)
 *  @param sound Sound definition (output)
 *  @remarks To convert any audio file to PCM under Linux or Windows => http://ffmpeg.org
 *  @remarks ffmpeg -i A.WAV -f s8 -ar 44100 A.PCM
 *  @remarks ffmpeg -i A.MP3 -f s8 -ac 1 -ar 8000 A.PCM
 *  @return true if succeed otherwise false
 */
bool     jo_audio_load_pcm(const char * const filename, const jo_sound_mode mode, jo_sound *sound);

/** @brief Load PCM file from CD asynchronously
 *  @param filename Pcm filename (example: A.PCM)
 *  @param mode PCM audio mode (JoSoundMono16Bit, etc)
 *  @param sound Sound definition (output)
 *  @remarks To convert any audio file to PCM under Linux or Windows => http://ffmpeg.org
 *  @remarks ffmpeg -i A.WAV -f s8 -ar 44100 A.PCM
 *  @remarks ffmpeg -i A.MP3 -f s8 -ac 1 -ar 8000 A.PCM
 *  @return true if succeed otherwise false
 */
bool     jo_audio_load_pcm_async(const char * const filename, const jo_sound_mode mode, jo_sound *sound);

/** @brief Load a WAV file from CD (PCM, 8 or 16 bits, mono or stereo, any sample rate: the sound gets its mode and its
 *  sample rate from the file)
 *  @param filename WAV filename (example: SHOT.WAV)
 *  @param sound Sound definition (output)
 *  @remarks The samples are converted for the SCSP (16 bits: big endian; 8 bits: signed; stereo: the left samples then
 *  the right ones). A WAV file can be listened to on a computer: export them with any audio tool (16 bits recommended:
 *  8 bits samples hiss in the quiet parts, the end of an echo)
 *  @remarks A sound plays 65535 samples per channel at most (the SCSP: 1.5 s at 44100 Hz, 3 s at 22050 Hz): a longer one is
 *  cut. Longer: jo_audio_play_music()
 *  @return true if succeed otherwise false
 */
bool     jo_audio_load_wav(const char * const filename, jo_sound *sound);

/** @brief Play a music streamed from a WAV file of the CD (only a few seconds of it in memory)
 *  @param filename WAV filename (example: MUSIC.WAV): PCM 8 or 16 bits, or IMA ADPCM (4 times smaller: recommended),
 *  mono or stereo, up to 88200 Hz (48000 Hz: resampled to 44100 Hz by the SCSP; in 16 bits stereo, the buffer is too short
 *  to wait for the drive: underruns, use IMA ADPCM or CCFLAGS += -DJO_AUDIO_MUSIC_BUFFER_SIZE=131072)
 *  @param loop The music starts again at its end
 *  @remarks The music goes on while the files are loaded (jo_fs_read_file()...): the drive reads it again when its buffer
 *  is low, then goes back to the file. It uses 64 KB of work RAM (JO_AUDIO_MUSIC_BUFFER_SIZE) and 64 KB of sound RAM
 *  @remarks Convert any audio file with ffmpeg (http://ffmpeg.org):
 *  @remarks ffmpeg -i MUSIC.MP3 -acodec adpcm_ima_wav -ar 32000 MUSIC.WAV
 *  @remarks ffmpeg -i MUSIC.MP3 -acodec pcm_s16le -ar 22050 MUSIC.WAV
 *  @remarks Not with the CD audio tracks (jo_audio_play_cd_track()): both use the drive
 *  @remarks IMA ADPCM with the sound driver (JO_COMPILE_WITH_AUDIO_DRIVER_MODULE = 1): the 68000 decodes it (up to
 *  JO_AUDIO_DRIVER_IMA_MAX_RATE), the SH-2 only copies the bytes read to the sound RAM. Without it, the master SH-2 decodes
 *  it at each frame
 *  @remarks The call doesn't wait for the drive: the game goes on while it seeks the file and reads its start, the music
 *  plays a few frames later (jo_audio_is_music_playing() is true meanwhile). A file that can't be played stops it then
 *  (JO_DEBUG: an error)
 *  @return true if the file is found (and the memory of the music reserved), otherwise false
 */
bool     jo_audio_play_music(const char * const filename, const bool loop);

/** @brief Stop the music (jo_audio_play_music()) */
void     jo_audio_stop_music(void);

/** @brief Pause the music (jo_audio_play_music()) */
void     jo_audio_pause_music(void);

/** @brief Resume the music paused by jo_audio_pause_music() */
void     jo_audio_resume_music(void);

/** @brief Check if the music is playing (jo_audio_play_music())
 *  @return true if the music is playing or paused, false when it is over (no loop) or stopped
 */
bool     jo_audio_is_music_playing(void);

/** @brief Check if the music is paused (jo_audio_pause_music())
 *  @return true if the music is paused
 */
bool     jo_audio_is_music_paused(void);

/** @brief Set the volume of the music (jo_audio_play_music())
 *  @param volume Volume (JO_MIN_AUDIO_VOLUME to JO_MAX_AUDIO_VOLUME)
 */
void     jo_audio_set_music_volume(const unsigned char volume);

/** @brief Count the times the music had no data to play (the drive was too late: a silence of about 0.1 s)
 *  @return Count since jo_audio_play_music()
 */
unsigned int    jo_audio_get_music_underruns(void);

/*
** Streams: samples given by the game at its pace
*/

/** @brief The samples of a stream (see jo_audio_stream_write()) */
typedef enum
{
    /** @brief Signed 8 bits */
    JoAudioStreamPcm8,
    /** @brief Signed 16 bits, big endian (the order of the Saturn) */
    JoAudioStreamPcm16,
    /** @brief IMA ADPCM chunks (4 bits per sample): for each channel, a header (the sample before the chunk: 16 bits big
     *  endian, the step index: 8 bits, then 0), then the codes, the high code of each byte first (an odd count: the low
     *  code of the last byte is not used). With the sound driver (JO_COMPILE_WITH_AUDIO_DRIVER_MODULE = 1), the 68000
     *  decodes them (up to JO_AUDIO_DRIVER_IMA_MAX_RATE): the SH-2 only copies the chunk to the sound RAM */
    JoAudioStreamImaAdpcm
}                   jo_audio_stream_format;

/** @brief Open a stream: a ring of samples in the sound RAM, played in a loop by the SCSP, that the game fills at its
 *  pace (the sound of a video, voices read from the CD, sounds made by the game)
 *  @param format Format of the samples given to jo_audio_stream_write()
 *  @param channels 1 or 2 (2: left and right)
 *  @param rate Samples per second (4000 to 88200: 22050 for a voice, 44100 for a music)
 *  @param ring_samples Samples per channel in the ring: 8192 to 65536, a power of 2 (16384: 0.37 s at 44100 Hz). The
 *  game can write the ring ahead by this many samples (minus the block of 4096 played)
 *  @return false if the sound RAM has no room (the ring: ring_samples x 2 bytes per channel, 8 KB more for IMA ADPCM with
 *  the sound driver)
 *  @remarks The music (jo_audio_play_music()) stops: the stream takes its slots. The sounds of the channels play
 *  @remarks The ring is silent until the samples are written: write the first ones, then jo_audio_stream_play()
 */
bool            jo_audio_stream_open(const jo_audio_stream_format format, const int channels, const int rate,
                                     const int ring_samples);

/** @brief Add samples after the ones written (they play after them)
 *  @param data The samples: with 2 channels, those of the left channel, then the same count for the right one (IMA
 *  ADPCM: the chunk of the left channel, then the chunk of the right one)
 *  @param samples Samples per channel (65535 at most for IMA ADPCM)
 *  @return false if the ring has no room for them (jo_audio_stream_room(): they are not written, give them later)
 *  @remarks The data can be freed after the call
 */
bool            jo_audio_stream_write(const void * const data, const unsigned int samples);

/** @brief Samples per channel that can be written now (jo_audio_stream_write())
 *  @return Count
 *  @remarks Samples written too late (the SCSP played their place): the rest of the block played is silenced and the next
 *  samples go to the next block (jo_audio_stream_written() jumps forward)
 */
unsigned int    jo_audio_stream_room(void);

/** @brief Start to play the stream, from its first sample (the samples written before play first)
 *  @remarks With the sound driver, it waits for the 68000 to decode the samples given before (a few ms)
 */
void            jo_audio_stream_play(void);

/** @brief Samples per channel played since jo_audio_stream_play(): the clock of the stream (a video shows its frames at
 *  the time of its sound)
 *  @return Count (estimated between 2 blocks of 4096 samples from the frames: a frame of precision)
 */
unsigned int    jo_audio_stream_played(void);

/** @brief Samples per channel written since jo_audio_stream_open()
 *  @return Count (jo_audio_stream_written() - jo_audio_stream_played(): the samples ahead)
 */
unsigned int    jo_audio_stream_written(void);

/** @brief Set the volume of the stream
 *  @param volume Volume (JO_MIN_AUDIO_VOLUME to JO_MAX_AUDIO_VOLUME)
 */
void            jo_audio_stream_set_volume(const unsigned char volume);

/** @brief Stop the stream and free its place in the sound RAM */
void            jo_audio_stream_close(void);

#endif

#ifdef JO_COMPILE_WITH_AUDIO_TRACKER_SUPPORT

/*
** Songs of the trackers (JO_COMPILE_WITH_AUDIO_TRACKER_MODULE = 1): MOD and XM (up to 28 channels) converted to .JOT
** by Compiler/COMMON/jo_tracker.py (python3 jo_tracker.py song.xm cd/SONG.JOT). The 68000 plays them: no time of the
** SH-2, the tempo doesn't depend on the frame rate
*/

/** @brief A song loaded in the sound RAM (jo_audio_load_song()) */
typedef struct
{
    unsigned int    sound_ram;  // Offset of the song in the sound RAM (0: not loaded)
    unsigned char   channels;   // Channels of the song
}                   jo_song;

#ifdef JO_COMPILE_WITH_FS_SUPPORT
/** @brief Load a song (.JOT) of the CD in the sound RAM
 *  @param filename Filename (upper case and shorter than 8 characters, e.g. "SONG.JOT")
 *  @param song The song loaded
 *  @remarks The song stays in the sound RAM like a resident sound (jo_audio_make_resident()), until jo_audio_free_resident()
 *  @return true if succeed, false if the file is not a song or the sound RAM has no room
 */
bool            jo_audio_load_song(const char * const filename, jo_song * const song);
#endif

/** @brief Load a song (.JOT) of the memory in the sound RAM
 *  @param data The content of the .JOT file
 *  @param size Its size (bytes)
 *  @param song The song loaded
 *  @remarks The data can be freed after (copied in the sound RAM, kept there until jo_audio_free_resident())
 *  @return true if succeed, false if the data is not a song or the sound RAM has no room
 */
bool            jo_audio_load_song_from_memory(const void * const data, const unsigned int size, jo_song * const song);

/** @brief Play a song loaded by jo_audio_load_song() (the song played before stops)
 *  @param song Song
 *  @param loop The song starts again at its end (at its restart position)
 *  @remarks The song takes the last channels of the sounds, one for 2 channels of the song (a song of 8 channels: the
 *  channels JO_SOUND_MAX_CHANNEL - 4 to JO_SOUND_MAX_CHANNEL - 1), until jo_audio_stop_song() or its end: the sounds
 *  played there stop, jo_audio_play_sound() uses the channels before
 *  @return true if the song plays, false if the song is not loaded
 */
bool            jo_audio_play_song(const jo_song * const song, const bool loop);

/** @brief Stop the song (jo_audio_play_song()): its channels are free for the sounds again */
void            jo_audio_stop_song(void);

/** @brief Pause the song (jo_audio_play_song()): its notes are cut, the next notes play at the resume */
void            jo_audio_pause_song(void);

/** @brief Resume the song paused by jo_audio_pause_song() */
void            jo_audio_resume_song(void);

/** @brief Check if the song is playing (jo_audio_play_song())
 *  @return true if the song is playing or paused, false when it is over (no loop) or stopped
 */
bool            jo_audio_is_song_playing(void);

/** @brief Check if the song is paused (jo_audio_pause_song())
 *  @return true if the song is paused
 */
bool            jo_audio_is_song_paused(void);

/** @brief Set the volume of the songs (kept for the next songs)
 *  @param volume Volume (JO_MIN_AUDIO_VOLUME to JO_MAX_AUDIO_VOLUME)
 */
void            jo_audio_set_song_volume(const unsigned char volume);

/** @brief The position in the order list of the song played (to synchronize the game with the music)
 *  @return Position (0 to the order count - 1)
 */
unsigned int    jo_audio_get_song_order(void);

/** @brief The row played in the pattern of the song
 *  @return Row (0 to the row count of the pattern - 1)
 */
unsigned int    jo_audio_get_song_row(void);

/** @brief Count the times the song started again at its end (jo_audio_play_song() with loop)
 *  @return Count since jo_audio_play_song()
 */
unsigned int    jo_audio_get_song_loops(void);

#endif

/** @brief Keep a sound in the sound RAM (512 KB) and free its copy in the work RAM (the jo_malloc() memory)
 *  @param sound Sound loaded (jo_audio_load_pcm(), jo_audio_load_wav())
 *  @remarks The resident sounds fill the sound RAM from its end; the other sounds are copied before them when they play.
 *  Many sounds in 16 bits fit there and not in the work RAM
 *  @return true if succeed, false if the sound RAM has no room (the sound stays in the work RAM)
 */
bool     jo_audio_make_resident(jo_sound *sound);

/** @brief Forget all the resident sounds (a new level): their room in the sound RAM is free again
 *  @remarks The jo_sound of the resident sounds must not be played any more. The room of a music stopped (jo_audio_stop_music())
 *  is free again too: a music that plays keeps its room, and the room after it stays taken
 */
void     jo_audio_free_resident(void);

/** @brief Free pcm sound loaded with jo_audio_load_pcm()
 *  @param sound Sound definition
 */
void     jo_audio_free_pcm(jo_sound *sound);

/** @brief Get audio channel usage
 *  @return Audio channel usage percent
 *  @remarks jo_printf(0, 0, "Audio channel usage: %d%%  ", jo_audio_usage_percent());
 */
int                         jo_audio_usage_percent(void);

#endif /* !JO_COMPILE_WITH_AUDIO_SUPPORT */

#ifdef __cplusplus
}
#endif

#endif /* !__JO_AUDIO_H__ */

/*
** END OF FILE
*/
