# Changelog

The main changes of each version of Jo Engine, the last one first. The numbers (#88) are the
[issues](https://github.com/johannes-fetz/joengine/issues) fixed or answered by the version.
The files of each version are in the [releases](https://github.com/johannes-fetz/joengine/releases).

**Before updating a game**, read the "Breaking" lines between your version and the new one.
The version of a game: see "Which version of the engine was my game built with?" in the [FAQ](FAQ.TXT).

## 2026.15 (2026-12-28)

- New: export of a game to a native program for Windows or Linux, from the same sources (`compile_pc_executable.bat`, [Documentation/pc.md](Documentation/pc.md)). The idea and the first version come from alfanhui (#123).
- New: smooth camera, a view that turns at 60 images per second with the 3D at 30, 20 or 15.
- New: point lights by pixel, that multiply the textures instead of being added to them.
- Faster: lights, glows, entities, water, software renderer, audio, tile maps, particles, paths and collisions; files decompressed 2 times faster.
- Fixed: music missing or file read wrong when the drive still gives sectors of the previous read, sprites erased for a moment when the 68000 is late with the music.
- Fixed: crash with some 16 bits stereo WAV music, null pointer in the textures drawn in bands or as a grid (#124, alfanhui).
- Fixed: volume of the positioned sounds with the distance, `JO_3D_SORT_PREVIOUS` after a polygon not drawn, error screens without text with the rotation screens of the VDP2.
- `jo_model.py`: the texture of a face mirrored in the model is no longer turned by 90 degrees.

## 2026.14 (2026-12-24)

- New: ray traced mirrors, gold and glass on the VDP2, mazes in 3D and grids drawn by the VDP2, RBG0 and RBG1 together.
- New: lit sprites (a light by pixel), soft sprites (a transparency for each pixel), exact shadow of a 3D model on the ground.
- New: Jo Tools, to convert files, make and check projects without a command line.
- New: Saturn modem support (NetLink and Sega Saturn Modem).
- Faster: the vertices of the 3D up to 15 % faster, measured on a real console; fog, smooth light, environment maps, water, bump mapping and point lights.
- Fixed: black flashes and the end of the sound of the videos (#114), writes lost in the VRAM of the VDP2 with NBG0 and NBG1.
- Documentation: the differences between the emulators and the console, with the costs measured on a real Saturn.

## 2026.13 (2026-12-21)

- New 3D pipeline, orbit camera, levels lit by baked and moving lamps.
- New: `jo_core_get_engine_version()`, `jo_fs_get_dir_entry()` to list the files of the CD.
- Breaking: the default level of `jo_3d_display_level()` is 4 instead of 3 (the near plane is nearer). A game that counted on the old one calls `jo_3d_display_level(3)`.
- Fixed: DMA to the B-bus and names of the cache RAM of the SH-2 (#121, #122).

## 2026.12 (2026-12-13)

- New: soft box shadows, light trails that follow an object, reverberation presets, key repeat, `jo_log()`.
- Better point lights, transparency layer and checks of the scenery generators.
- Games in C++ compiled in C++23.
- Documentation: porting guide (SGL, PlayStation, 2D consoles, PC).

## 2026.11 (2026-12-12)

- New: bump mapping, live chrome reflections, stereoscopic 3D for red and green glasses.
- New: lines and polylines of the VDP1, 32768-color images for the RBG0 planes, 16-color tiles for the Tiled maps.
- New: `jo_core_run_frame()` for the games with their own main loop.
- Documentation: VDP2 memory, 3D axes and units.

## 2026.10 (2026-12-06)

- New: glTF 2.0 models, maps of the Tiled editor, tracker music (MOD and XM), vertical screen (TATE).
- New: path finding, decals, particles and 3D sound in the engine.
- Toolchain: GCC 16.2.0 (8.4.0 before).
- Faster: 3D, VDP1 commands, collisions, animations, CD audio startup, math.

## 2026.9 (2026-12-03)

- New: color lookup tables in the models, `JO_LOW_WORK_RAM_FOR_MALLOC`, sizes of the 3D tables set by the makefile.
- Faster: software rendering, software mode 7, 3D.
- Fixed: sampling and delay of the sounds, `new` in C++, voxel with a z-buffer, 3D water.

## 2026.8 (2026-11-29)

- New: C++ support, cel shading, fog, smooth light, sprite packs, FM sounds.
- New: IMA ADPCM decoded by the 68000 and streamed sound (`jo_audio_stream_*`).
- Faster `jo_malloc()` with less fragmentation, arenas.

## 2026.7 (2026-11-28)

- New: `jo_core_set_framerate()` to change the frame rate while the program runs (#116), double buffer for NBG1, images of 16 colors.
- Fixed: sound, color of the border of the screen.

## 2026.6 (2026-11-23)

- Fixed: the audio sample did not boot from a Saroo, error 65531 (#88). Reads of the CD tried again after an error.
- New: `jo_malloc()` in the high and low work RAM, `jo_get_input_stick()`, `JO_CORE_WATCHDOG`.
- Breaking: `JO_COMPILE_WITH_RAM_CARD_MODULE` is off by default.

## 2026.5 (2026-11-18)

- Breaking: `jo/physics.h` uses fixed point numbers (`jo_fixed`) instead of `float`.
- New: error screen for the exceptions of the CPUs with `JO_DEBUG`, rules and skill for the coding assistants.
- Smaller memory footprint.

## 2026.4 (2026-11-18)

- New: water, sun and lens flare, transparency layer, vertex animation in the JOM files, glows on the VDP2.
- New: background file reads that do not block the frame.
- Faster: high speed shrink and flat gouraud on by default, no float computation left in the API.
- Fixed: the planes of the VDP2 shown with the VDP1 image of their frame (#110, #111), build on macOS (#113), damaged TGA, JOM and video files refused.

## 2026.3 (2026-11-10)

- New: line color screen (#108), CD audio tracks in one BIN/CUE (#28), raw image of the data track (#62), compressed TGA images.
- Fixed: sound and streamed music, transparent color of the 8 bits TGA images (#60).

## 2026.2 (2026-11-07)

- New: music streamed from a WAV file of the CD, high resolution and double density interlace, horizontal and vertical line scroll of NBG1.
- New: regression tests (`tests/`): a test ROM and the samples compared with references.
- Fixed: `jo_random()` stuck on the same number, colors of the 8 bits images, second gamepad on a multitap.

## 2026.1 (2026-10-31)

Jo Engine without SGL: the engine was rebuilt and drives the hardware directly.

- No Sega library anymore: boot and core (#65), VDP1, VDP2, 3D, math, CD, sound and video.
- New 3D pipeline, with its loops in SH-2 assembly and programs for the DSP of the SCU.
- New sound driver on the 68000, reverberation by the DSP of the SCSP.
- New: binary formats for the models (`.JOM`) and the levels (`.JOL`) with their converters, LZ compression, profiler.
- New: serial link and VCD card support.
- New: development on macOS (#12), first person shooter sample.
- Fixed: the functions of the second pad (#104).
- Breaking: a game that calls the functions of the SGL (`slPrint()`, `slSynch()`...) does not compile anymore. The functions to use instead: [Documentation/porting.md](Documentation/porting.md).

## 2025.1 (2025-03-08)

The last version made with the SGL.

- New: racing wheel and mission stick, VDP2 map sample, high speed shrink by mesh and by polygon.
- Faster voxels.
- Fixed: 3D objects close to the camera, clearing of the sprites, clipping of the NBG1 image.
