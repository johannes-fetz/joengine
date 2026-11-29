# Streams, frame buffer and the 2 CPUs on one work {#streaming_guide}

The bricks of a video player, of voices read from the CD or of a software renderer, without a codec of the engine:
the sound decoded by the 68000, a ring of samples fed by the game, records read from the CD without waiting, a frame
buffer drawn by the CPUs, and a work shared by the 2 SH-2 that balances itself. Each one is documented in its header;
this page says how they fit together.

## IMA ADPCM decoded by the 68000 (`JO_COMPILE_WITH_AUDIO_DRIVER_MODULE = 1`)

With the sound driver, the 68000 decodes the IMA ADPCM of the music (`jo_audio_play_music()`) and of the stream
(`jo_audio_stream_write()`): the SH-2 only copies the compressed bytes to the sound RAM (4 times fewer bytes than the
samples), the master CPU no longer decodes them at each frame.

- **Up to `JO_AUDIO_DRIVER_IMA_MAX_RATE`** samples per second of all the channels (48000 by default: 48000 Hz mono,
  24000 Hz stereo); beyond, the SH-2 decodes them as before. The decoder of the 68000 takes about 1 % of the 68000 per
  1000 samples per second (measured in a 68000 emulator, `tools/test_sound_driver.py`: 44100 Hz stereo takes 83 %).
- The samples are the same as those of the SH-2 decoder (the tests of `tools/test_sound_driver.py` compare them with the
  decoder of the format; the music and the stream recorded in Mednafen sound the same with both).
- The driver decodes 64 samples per channel between 2 looks at its commands: a sound waits 1.2 ms at most.
- Its table (5.6 KB) and its variables use the sound RAM from 0x1000 to 0x27FF (`JO_DRIVER_AREA_END`), the code stays
  below 0x0B00. The music keeps 16 KB more of sound RAM for the bytes given to the 68000, the stream 8 KB.

## A stream of samples: `jo_audio_stream_open()`

A ring of samples in the sound RAM, played in a loop by the slots of the music, that the game fills at its pace (the
sound of a video, voices, sounds made by the game). Formats: PCM 8 bits, PCM 16 bits big endian, IMA ADPCM chunks (a
header per channel: no state kept between 2 chunks, a chunk can be skipped).

```c
jo_audio_stream_open(JoAudioStreamImaAdpcm, 2, 22050, 16384);
...
// each frame: the chunks read, while the ring has room
while ((chunk = next_chunk()) != JO_NULL && jo_audio_stream_room() >= CHUNK_SAMPLES)
    jo_audio_stream_write(chunk, CHUNK_SAMPLES);
if (!started && jo_audio_stream_written() >= 4 * CHUNK_SAMPLES)
    jo_audio_stream_play();
```

`jo_audio_stream_played()` is the clock of the stream: a video shows the frame of this time (the sound never waits).
The music stops while a stream is open (they share their slots).

## Records read from the CD without waiting: `jo_fs_records_open()`

A file of records (each one: its size on 32 bits big endian, then its data: a frame of a video and its sound, a chunk
of sound) read ahead in a ring of the game. `jo_fs_records_read(records, ahead, false)` adds only the bytes the drive
has already read: a frame never waits for the drive. The game takes the oldest record (`jo_fs_records_first()`,
`jo_fs_records_take()`) while the next ones are read.

- The ring: twice the biggest record at least; the low work RAM is fine.
- `jo_fs_records_read(..., true)` at the start waits for the drive (the records read ahead before the play).

## A frame buffer drawn by the CPUs: `jo_vdp2_start_framebuffer()`

NBG0 as a bitmap in the whole VRAM of the VDP2: 32768 colors at 320 and 352 pixels (512 pixels per line), 256 colors
of a palette at all the widths (640 and 704 pixels: 1024 per line). The access cycles give the VDP2 only the reads of
NBG0, the others go to the CPUs. Write 32 bits at once. The VDP1 (sprites, 3D) is shown over it: a HUD.
`jo_vdp2_stop_framebuffer()` gives back the backgrounds of the engine (jo_printf() writes nothing meanwhile).

## A work shared by the 2 CPUs: `jo_core_split_rows()`

The master CPU takes the first rows, the slave CPU the last ones; the split moves at each call so that both CPUs take
the same time (the time per row of each CPU measured at the last call). Measured in Mednafen, a picture whose first 64
lines cost 4 times more: the master CPU gets 68 lines of 224 and both CPUs take the same time (15 070 and 15 040 ticks).

```c
static jo_core_split split;   // zeroed: the first split is the half
...
jo_core_split_rows(&split, draw_rows, &data, 224);   // draw_rows(first_row, end_row, data) on each CPU
```

## Wait without using the bus: `jo_cpu_pause()`

A division of the CPU (about 40 cycles) that reads nothing on the bus: in a loop that waits (a flag of the other CPU,
the VBLANK), the other CPU, the DMA and the VDPs get the bus, and Mednafen runs faster (it skips the cycles of the
division). Not in an interrupt that uses the divider without saving it.

## Profiler: a counter per instruction

`JO_PROFILE_SAMPLING_BIN_SIZE` (2, 4, 8 or 16 bytes of code per counter, 16 by default). A counter per instruction:
build with `CCFLAGS += -DJO_PROFILE_SAMPLING_BIN_SIZE=2 -DJO_PROFILE_SAMPLING_BINS=131072`, give the histograms in the
RAM of the 4 MB cartridge (`jo_profile_sampling_start((unsigned int *)0x22400000, (unsigned int *)0x22480000)`,
Mednafen `-ss.cart extram4`), then:

```
JO_PROFILE_BIN=2 JO_PROFILE_BINS=131072 JO_PROFILE_HISTOGRAMS=0x22400000,0x22480000 \
    python3 tools/pcprof_report.py state.mc0 game.elf 25 _my_function asm
```
