# Assets: the tools of the engine and the CD

Every file of the CD is written by a tool, from sources that are kept (OBJ, PNG, WAV, a generator in Python). Never edit
a generated file by hand, never write a file format of the engine by hand: the tools already know its rules
(alignment, endianness, limits of the hardware).

**The shortest way**: `python3 Compiler/COMMON/jo_tools.py FILE...` (`Jo Tools.bat`, `./jo_tools.sh`) finds what the files are and converts them;
`new NAME` makes a project, `check FOLDER` says what is missing or will not work in one (`Documentation/tools.md`). The tools below have more
options.

## 3D models (`.JOM`)

- **From a 3D software**: export Wavefront OBJ + MTL, convert with
  `python3 Compiler/COMMON/jo_model.py MODEL.OBJ -o cd/MODEL.JOM [options]`, load with `jo_3d_load_model()`.
  - `--saturn-axes` when the OBJ is already in the axes of the Saturn (X right, Y down, Z forward); else the converter
    turns it (Y up OBJ, as Blender exports it).
  - `--scale S`, `--embed-textures` (the textures in the JOM file), `--skeleton FILE.json` (a rigid skeleton and its
    animations), `--morph FILE.json` (vertex animations), `--info FILE.JOM` (what a file holds).
  - The materials: the MTL keys `jo_*` (`jo_dual 1`, `jo_sort min|max|center`, `jo_screen_doors 1`, `jo_light 1`,
    `jo_lut 1` for a texture in 16 colors, `jo_value N` for a value read by the game): see the help of the converter
    (`python3 Compiler/COMMON/jo_model.py --help`).
  - `--check-sort FILE.JOM`: the views all around the model drawn like the VDP1, the glitches and the holes.
  - The format: `Documentation/model_format.md`; the API: `model.h`.
- **A character skinned in Blender** (an armature, the weights painted, its actions): export glTF 2.0 (`.glb`) and
  convert it the same way: `python3 Compiler/COMMON/jo_model.py MODEL.glb -o cd/MODEL.JOM [--scale S] [--embed-textures]`.
  The bones, the weights (the 2 heaviest per point), the animations (`--key-time T` when their keys are not regular) and
  the quads (2 triangles of a quad) come back; the textures map whole on each quad, no atlas. Draw it with
  `jo_3d_model_get_pose()` and `jo_3d_model_draw_pose()`; `jo_gltf.py` has the details, the converter prints the error
  of the poses against the file. Sample: `Samples/demo - 3D vertex animation`.
- **Lit by the point lights by pixel**: `python3 Compiler/COMMON/jo_pixel_light.py -o cd/LIGHT.JPX cd/A.JOM cd/B.JOM ...` (the
  textures of 16 colors embedded in these models), loaded with `jo_3d_point_lights_load_per_pixel()`.
- **A model that was not made for the Saturn** (too many polygons, one big picture unfolded on it):
  `python3 Compiler/COMMON/jo_prepare.py`, or `jo_tools.py`: simplified, its triangles made into quads, a small texture for each polygon.
- **Built by a program in Python** (generated scenery, tracks, cars): `Compiler/COMMON/jo_mesh.py` (`Mesh`, `Material`,
  `Texture`, `write()`): it orders the corners, quantizes the textures in 16 colors, limits the gouraud, writes the JOM.
- **Built in C at run time**: the mesh functions of `3d.h` (`jo_3d_create_mesh()`...).

## Levels (`.JOL`)

- The data of a level (terrain, models, plants, entities, cells and portals, the patterns of the water, the sprites of
  the sun...): `Compiler/COMMON/jo_level` (Python), read by `level.h`. `python3 Compiler/COMMON/jo_level check FILE.JOL`
  validates a file. The format: `Documentation/level_format.md`.

## Images

- Sprites and backgrounds: TGA (`jo_sprite_add_tga()`, `tga.h`): 8 bits with a palette (the palette set first, see
  `tga.h`), 24 or 32 bits (converted to the 16 bits colors of the Saturn), raw or RLE. The width of a sprite is a
  multiple of 8.
- The sprites of a game (characters, vehicles, effects, the HUD): sprite packs (`.SPR`), all the 16 colors textures in
  one file, each with its color table and its anchor (the pixel drawn at the position: the feet, a hub, a hand).
  `python3 Compiler/COMMON/jo_sprite_pack.py build cd/HERO.SPR a.png@X,Y b.png ... --compress` (from images, the colors
  reduced to 14), or `jo_sprite_pack.Texture` and `write_pack()` from a generator in Python; `info` prints a pack.
  The game: `jo_sprite_add_pack()` (RGB tables), `_palette()` and `_bank()` (colors of the color RAM, the palette file
  read by `jo_palette_load()`), `jo_sprite_replace_pack()`, `jo_sprite_add_pack_from_memory()`; the draws
  `jo_sprite_draw_anchored()` (flipped around the anchor), `_scaled_fixed()`, `_turned_fixed()`. Crop each frame to its
  pixels: the anchor keeps it in place. The format: `Documentation/sprite_pack_format.md`, the sample
  `Samples/demo - sprite pack`.
- **A map of tiles** made with Tiled: `jo_tiled.py` (`--colors16`: half the VRAM), a `.JTM` file (`Documentation/tilemap.md`).
- **What an object reflects** (chrome, car paint): `jo_environment.py` makes the picture of a mirror ball from a panorama, or from a
  function of a direction in a generator, and the 14 colors of a mirror or of a paint under a thick varnish (`3d.md`, "Reflections").
- **Soft sprites** (smoke, light: a transparency for each pixel, from a PNG with its alpha): `jo_soft.py out.SFT image.png`,
  `jo_sprite_load_soft()`.
- **An object that turns, lit by pixel**: `jo_normals.py`, `jo_lit_sprite_load()`. A texture with a relief: `jo_bump.py`, `bump.h`.
- **Textures drawn by a program** as photos (a relief, its light, its shadows): `jo_photo.py`.
- **Pictures of the VDP2**: a maze from a text (`jo_maze.py`, `maze.h`), ray traced mirrors from a text (`jo_ray.py`, `ray_tracing.h`,
  `Documentation/ray_tracing.md`), a picture lit in N ways (`jo_relight.py`).
- 16 colors for the textures of the 3D when possible (half the VRAM of 8 bits, a quarter of 16 bits): `jo_lut 1` in the
  MTL, or `jo_mesh.Texture`.
- Big backgrounds go to the VDP2 (`vdp2.h`, `background.h`), with their palette (`palette.h`).

## Sounds and music

- Sound effects: WAV (PCM 8 or 16 bits, mono or stereo) with `jo_audio_load_wav()`, or raw PCM with
  `jo_audio_load_pcm()`; `jo_audio_play_sound()`. Keep the short ones resident in the sound RAM
  (`jo_audio_make_resident()`).
- Music: the audio tracks of the CD (`jo_audio_play_cd_track()`: the WAV files of the folder of `JO_CD_AUDIO_DIR`,
  written in the CUE sheet by the build), or a WAV streamed from the CD (`jo_audio_play_music()`, PCM or IMA ADPCM, its
  volume `jo_audio_set_music_volume()`). It starts about 0.3 s after the call (the drive seeks the file): a jingle with
  drums doesn't line up with sounds of the game started at the same frame.
- Music of a tracker (MOD, XM): `python3 Compiler/COMMON/jo_tracker.py song.xm SONG.JOT`, `jo_audio_load_song()`, `jo_audio_play_song()` with
  `JO_COMPILE_WITH_AUDIO_TRACKER_MODULE = 1`. It is in the sound RAM: the CD stays free for the game.
- Volume: a step of the volume (0 to 127) is 0.75 dB; 8 steps less is about half the amplitude (-6 dB).
- Variants of one sample (a pitch for each size of explosion, an engine that speeds up): another sample rate, when it is
  loaded or while it plays (`jo_audio_set_channel_sample_rate()`), instead of another file. A long sound (an alarm, an
  engine) on a channel of its own (`jo_audio_play_sound_on_channel()`), the short ones can't cut it.

## Compression and the CD

- `python3 Compiler/COMMON/jo_lz.py -f IN OUT`: a compressed file of the CD; `jo_fs_read_file()` and `jo_fs_open()` read
  it decompressed (fewer sectors to read: a loading about as much faster as the file is smaller, see
  `performance.md`). Compress every data file read at a loading, as the last step of the build of the assets
  (`jo_lz.compress_file()`; skip the files already compressed, the magic `JOLZ` first). Not the sounds (PCM doesn't
  compress), not a file read by `jo_fs_read_file_async()` (read as it is on the CD). `jo_lz.compress()` for the data
  kept compressed in RAM.
- The files of the CD: the folder `cd/` of the game, 8.3 names in capitals. `cd.sort` next to the makefile orders the
  files on the disc (the files read one after the other side by side: no seek).
- Read big files once at loading; for streaming, `jo_fs_open()` and the background reads of `fs.h`.
- A folder `cd_pc` beside `cd`: files for the PC version only (a model with more polygons, a better texture), under the same names.
