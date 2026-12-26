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
** The sound driver of the 68000 (JO_COMPILE_WITH_AUDIO_DRIVER_MODULE): what the SH-2 and the 68000 share in the
** sound RAM. Included by the driver (sound_driver/driver.c) and by the engine (audio.c).
**
** The sound RAM (offsets, the 68000 sees them at the same addresses):
**   0x0000 - 0x0AFF   the driver: its vectors, its code, its constants
**   0x0B00 - 0x0B0F   the mailbox: the state of the driver, the indexes of the queues
**   0x0B10 - 0x0B8F   the queue of the decoding jobs: 8 jobs of 16 bytes (IMA ADPCM, see JO_DRIVER_JOBS)
**   0x0C00 - 0x0FFF   the queue of the commands: 32 commands of 32 bytes, written by the SH-2, run by the 68000
**   0x1000 - 0x263F   the table of the IMA ADPCM decoder, built by the driver at its start
**   0x2640 - 0x27FF   the variables of the driver, its stack (from 0x2800 down)
**   0x2800 - ...      the sounds (and the waveform of the tones)
**
** The driver with the songs of the trackers (JO_DRIVER_TRACKER: JO_COMPILE_WITH_AUDIO_TRACKER_MODULE, its sequencer in
** sound_driver/tracker.c) is bigger, each area further:
**   0x0000 - 0x2FFF   the driver
**   0x3000 - 0x301F   the mailbox, the state of the song
**   0x3020 - 0x309F   the queue of the decoding jobs
**   0x3400 - 0x37FF   the queue of the commands
**   0x3800 - 0x4E3F   the table of the IMA ADPCM decoder
**   0x4E40 - 0x5FFF   the variables of the driver (the channels of the song), its stack (from 0x6000 down)
**   0x6000 - ...      the sounds
**
** The SH-2 writes a command at the head of the queue, then the head; the 68000 runs the commands from the tail to the
** head, then writes the tail. The commands of a batch (written between 2 reads of the head) start together: the slots
** are keyed off, the 68000 waits for 2 samples (the SCSP runs the keys at the start of a sample), then they are
** programmed and keyed on at the same time (a stereo sound, the 2 slots of a FM tone).
*/

#ifndef __JO_SOUND_DRIVER_PROTOCOL_H__
# define __JO_SOUND_DRIVER_PROTOCOL_H__

#ifdef JO_DRIVER_TRACKER
/** @brief The mailbox (the driver is before), the jobs, the queue of the commands, the table of the IMA ADPCM decoder */
# define JO_DRIVER_MAILBOX              (0x3000)
# define JO_DRIVER_JOBS                 (0x3020)
# define JO_DRIVER_QUEUE                (0x3400)
# define JO_DRIVER_IMA_TABLE            (0x3800)
/** @brief The first byte of the sound RAM after the driver */
# define JO_DRIVER_AREA_END             (0x6000)
#else
# define JO_DRIVER_MAILBOX              (0x0B00)
# define JO_DRIVER_JOBS                 (0x0B10)
# define JO_DRIVER_QUEUE                (0x0C00)
# define JO_DRIVER_IMA_TABLE            (0x1000)
# define JO_DRIVER_AREA_END             (0x2800)
#endif

/** @brief End of the code of the driver (its variables and its stack: below JO_DRIVER_AREA_END) */
# define JO_DRIVER_CODE_END             (JO_DRIVER_MAILBOX)
/** @brief The driver writes JO_DRIVER_MAGIC there when it runs */
# define JO_DRIVER_STATE                (JO_DRIVER_MAILBOX)
# define JO_DRIVER_MAGIC                (0x4A6F)
/** @brief The head of the queue (written by the SH-2) */
# define JO_DRIVER_HEAD                 (JO_DRIVER_MAILBOX + 0x02)
/** @brief The tail of the queue (written by the 68000) */
# define JO_DRIVER_TAIL                 (JO_DRIVER_MAILBOX + 0x04)
/** @brief Milliseconds counted by the driver (its timer: the SH-2 can see that it runs) */
# define JO_DRIVER_TICKS                (JO_DRIVER_MAILBOX + 0x06)
/** @brief The head of the queue of the jobs (written by the SH-2) */
# define JO_DRIVER_JOB_HEAD             (JO_DRIVER_MAILBOX + 0x08)
/** @brief The tail of the queue of the jobs (written by the 68000 when a job is done) */
# define JO_DRIVER_JOB_TAIL             (JO_DRIVER_MAILBOX + 0x0A)
/** @brief The queue of the commands (JO_DRIVER_QUEUE) */
# define JO_DRIVER_QUEUE_LENGTH         (32)
# define JO_DRIVER_COMMAND_SIZE         (32)
/* The table of the IMA ADPCM decoder (JO_DRIVER_IMA_TABLE): for each step index (89) and each code (16), a long: the
** difference added to the sample (bits 31-16, signed), the address of the entries of the next step index (bits 15-0: the
** 68000 reads the next code there without an addition; below 0x8000: its 16 bits addresses are signed) */
/** @brief The address of the entries of a step index */
# define JO_DRIVER_IMA_STEP(INDEX)      (JO_DRIVER_IMA_TABLE + (INDEX) * 64)

/*
** The jobs: IMA ADPCM decoded by the 68000 into a ring of samples of the sound RAM (16 bits, played by a slot). The
** jobs are done in order, a few samples at a time between the commands (a key on waits for 2 ms at most). The SH-2
** writes the job at the head, then the head; the 68000 writes the tail when the job is done: its compressed bytes can
** be overwritten then
*/
/** @brief The queue of the jobs (JO_DRIVER_JOBS) */
# define JO_DRIVER_JOB_LENGTH           (8)
# define JO_DRIVER_JOB_SIZE             (16)
/** @brief A job (16 bytes, the words in this order):
 *  word 0: flags (JO_DRIVER_JOB_xxx), word 1: samples per channel, words 2-3: the compressed bytes (sound RAM offset),
 *  words 4-5: the ring of the first channel (sound RAM offset; the second channel at ring + ring samples x 2 + 4: a copy
 *  of the first sample after the ring, for the interpolation of the SCSP), word 6: ring samples - 1 (a power of 2 - 1),
 *  word 7: the place of the first sample in the ring */
/** @brief Flags: 2 channels */
# define JO_DRIVER_JOB_STEREO           (0x0001)
/** @brief Flags: the bytes of a block of a WAV file (IMA ADPCM, Microsoft): the low code of each byte first; in stereo, 4
 *  bytes of the left channel (8 samples), then 4 of the right one */
# define JO_DRIVER_JOB_WAV              (0x0000)
/** @brief Flags: a chunk: for each channel, a header (the sample: 16 bits big endian, the step index: 8 bits, 0) then its
 *  codes, the high code of each byte first (the header gives the state: its sample is not played) */
# define JO_DRIVER_JOB_CHUNK            (0x0002)
/** @brief Flags (JO_DRIVER_JOB_WAV): the start of a block: its header first (for each channel: the sample, 16 bits little
 *  endian, the step index, 0), its sample is the first sample of the job. Without it, the job goes on with the state of
 *  the last job of the same stream */
# define JO_DRIVER_JOB_BLOCK_START      (0x0004)
/** @brief Flags: the stream (2 streams decoded by the driver: 0 and 1, each one has its state) */
# define JO_DRIVER_JOB_STREAM(N)        ((N) << 3)

/*
** The commands: word 0: the command (bits 15-8) and the slot (bits 7-0)
*/
/** @brief Play a slot: words 1 to 12: the 12 registers of the slot (0x00 to 0x16, the key bits of the register 0x00
 *  are ignored). Its glide is stopped */
# define JO_DRIVER_KEY_ON               (1)
/** @brief Stop a slot (its glide too) */
# define JO_DRIVER_KEY_OFF              (2)
/** @brief Write a register of a slot: word 1: its offset (0x02 to 0x16), word 2: its value. A write of the pitch
 *  (0x10) stops the glide of the slot */
# define JO_DRIVER_WRITE                (3)
/** @brief The pitch of a slot glides (each millisecond): word 1: the target pitch, word 2: the speed (the part of the
 *  difference done each millisecond, 32768 = all of it), word 3: the start pitch. The pitches as octave * 1024 +
 *  frequency number (signed: -8192 to 8191; the register 0x10: octave in bits 14-11, frequency number in bits 9-0) */
# define JO_DRIVER_GLIDE                (4)

/*
** The songs (JO_DRIVER_TRACKER): the 68000 plays a song of the sound RAM (.JOT, see Compiler/COMMON/jo_tracker.py)
*/
/** @brief Play a song: words 1-2: its offset in the sound RAM, words 3-4: the slots of its channels (bit n: the slot n,
 *  the channels on the slots set, from the lowest), word 5: flags (1: loop), word 6: volume (0 to 127) */
# define JO_DRIVER_SONG_PLAY            (5)
/** @brief Stop the song */
# define JO_DRIVER_SONG_STOP            (6)
/** @brief Pause the song (its slots silent), JO_DRIVER_SONG_RESUME: it goes on */
# define JO_DRIVER_SONG_PAUSE           (7)
# define JO_DRIVER_SONG_RESUME          (8)
/** @brief The volume of the song: word 1: 0 to 127 */
# define JO_DRIVER_SONG_VOLUME          (9)
/** @brief The state of the song (written by the 68000) */
# define JO_DRIVER_SONG_STATE           (JO_DRIVER_MAILBOX + 0x0C)
# define JO_DRIVER_SONG_STOPPED         (0)
# define JO_DRIVER_SONG_PLAYING         (1)
# define JO_DRIVER_SONG_PAUSED          (2)
# define JO_DRIVER_SONG_ENDED           (3)
/** @brief The order and the row played (written by the 68000) */
# define JO_DRIVER_SONG_ORDER           (JO_DRIVER_MAILBOX + 0x0E)
# define JO_DRIVER_SONG_ROW             (JO_DRIVER_MAILBOX + 0x10)
/** @brief The times the song went back to its restart order (written by the 68000) */
# define JO_DRIVER_SONG_LOOPS           (JO_DRIVER_MAILBOX + 0x12)

/** @brief A pitch register (0x10) -> a pitch of a glide (octave * 1024 + frequency number) */
# define JO_DRIVER_GLIDE_PITCH(REG)     ((short)((((short)((REG) << 1)) >> 12) * 1024 + ((REG) & 0x3FF)))
/** @brief A pitch of a glide -> a pitch register */
# define JO_DRIVER_PITCH_REGISTER(P)    ((unsigned short)(((((P) >> 10) & 0xF) << 11) | ((P) & 0x3FF)))

#endif /* !__JO_SOUND_DRIVER_PROTOCOL_H__ */

/*
** END OF FILE
*/
