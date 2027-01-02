# Exporting a game to PC

The same source as the Saturn game, as one program for Windows or Linux. It isn't an emulator: there is no SH-2 and no BIOS,
the C code of the game and of the engine runs on the PC. What the VDP1, the VDP2 and the sound chip do is made in software.

## How to

- **Windows**: `compile_pc_executable.bat` in the folder of the game. Or drop the `makefile` of the game on `Jo Tools.bat`, or choose "Export a project to PC" in its menu.
- **Linux**: `./jo_tools.sh pc "Samples/demo - fighters"` (needs `gcc`, `libsdl2-dev`, `genisoimage`).

The program is in `build_pc/windows` or `build_pc/linux`, in the folder of the game. It holds the files of the folder `cd` and
the CD audio tracks too (the audio files beside the makefile, or in `JO_CD_AUDIO_DIR`): one file, whatever their size. They are read
from it while the game runs, and take no memory.
The first export downloads a C compiler (Zig, about 100 MB), once, in `Compiler/.pc`. On Windows the sources of SDL too (8 MB): SDL
is compiled in the program: there is no DLL to give with it.
What the exports keep is limited: the libraries of the compiler in `Compiler/.pc/libraries` (about 60 MB), and in the folder `build_pc/objects` of each
game its compiled files, deleted a day after the last export that used them.

The game starts in full screen, with a better picture than on the Saturn. **Escape** (on a gamepad, Start or Back held for a moment) opens the menu of the
program: the controls, what is plugged in the Saturn, the picture, the sound. The game waits meanwhile. F11 changes the full screen.
F12 writes the game as it is in the window (without the menu) in a `.png`, in the folder `screenshots` beside the program, with the name of the game, the date and the time: this name is shown once the file is written.

F5 keeps the game as it is at this moment, F9 gives it back (they are in the menu too), also after the program was closed: `quick.state`, one, beside the saves
of the game (on Windows, in `Saved Games`), that it doesn't change. It is all the memory of the game (about 11 MB), so it is only for the program that wrote it: compiled again
from other sources or other files, the game says that it was saved by another version. Between two frames, while the slave CPU has no job: else it waits for it, 1 second at most.

The game waits while another window is in front (`pause_away` in the settings).

## The controls

The arrows are the D-pad, A S D are A B C, Q W E are X Y Z, 1 and 3 are L and R, Enter is START.
A gamepad works as soon as it is plugged in: D-pad or left stick, A B X Y, the bumpers for Z and C, the triggers for L and R. All of
it can be changed in the menu.

What the Saturn has in its ports is what the game reads:

- a game that reads the 3D pad gets one: the stick and the triggers go little by little, as on the Saturn;
- the racing wheel, the mission stick: the same with the left stick (the right one is the throttle);
- the mouse is the mouse; the light gun is aimed with the mouse (a shot out of the screen: the right button), or with a stick;
- a gamepad plugged in plays before the keyboard; with a stick, it is the 3D pad of the Saturn;
- a game for 2 players has a gamepad in each port. A game for more: the third gamepad plugged in brings a multitap, the eighth a
  second one, for 12 players. The keyboard is a player too.

In the menu, any of these (and the shuttle mouse, the keyboard of the Saturn) can be put in a port or in a slot of a multitap, for a
given gamepad or for the first who presses.

## The settings: NAME.cfg

The program writes this text file beside it at its first start (or in the folder of the saves when its own is protected). The menu
changes it. Deleted, it comes back with the first values.

| | |
|---|---|
| `[image]` | `full_screen`, `vsync`, `rendering`, `resolution`, `antialiasing`, `light_antialiasing`, `screen`, `smooth_mesh`, `smooth_colors`, `precise_3d`, `smooth_textures`, `detailed_textures`, `fine_2d`, `smooth_motion`, `soft_shadows`, `glow`, `lights`, `sunlight`, `reflections`, `smooth_text`, `air`, `water`, `draw_distance`, `full_models` (`auto`: what the makefile says); `wireframe = yes`: only the sides of the polygons of the 3D, to see how a model or a scenery is made (Options, Picture, Advanced settings) |
| `[sound]` | `volume`, 0 to 100 |
| `[menu]` | `language`: `auto` (the computer's), `english`, `french`, `german`, `spanish`, `italian`, `portuguese`, `brazilian`, `japanese`, `chinese`; `show_key = no`: the key of the menu isn't shown as the game starts; `pause_away = no`: the game goes on while another window is in front; `effects = no`: the menu is flat |
| `[saturn]` | `port1`, `port2`: `auto`, `3dpad`, `gun by mouse`, `pad by gamepad 2`, `multitap`... and `language` |
| `[keyboard]` | the key of each button of the Saturn: `a = A`, `start = Return or Space`, and `menu = Escape` |
| `[gamepad ...]` | the same for each kind of gamepad: `up = dpup or lefty-`, `stick` and `dead_zone` (percent), `rumble`, and `open_menu = start or back`: what opens the menu. A button that the game has too has to be held for a moment |

A gamepad that SDL does not know is used with the usual numbers of the buttons. They can be put right in its line `mapping`.

## In the makefile (optional)

| | |
|---|---|
| `JO_PC_PROGRAM = my-game` | the name of the program (default: the name of the folder) |
| `JO_PC_TITLE = My Game` | the title of the window (default: `JO_GAME_TITLE`, else the name of the folder) |
| `JO_PC_ICON = icon.png` | the icon (default: `icon.png` or `icon.ico` in the folder of the game, else the logo of the engine) |

### The menu and the start

A picture of the game, and other colors, can be given in the makefile. Nothing in the menu speaks of the Saturn nor of the engine.

| Makefile | |
|---|---|
| `JO_PC_PICTURE = art.png` | a picture of the game (png, jpg, tga, bmp...), shown while it starts and in its menu. 16 / 9, 1920 x 1080 at best; its sides are cut when the window has another shape. In the menu, what matters is better in its middle |
| `JO_PC_SPLASH_PICTURE = start.png` | another one while it starts, or `none` |
| `JO_PC_MENU_PICTURE = menu.png` | another one in the menu, or `none`: the game itself is seen beside the menu. It always is on the pages of the picture, where the settings are changed |
| `JO_PC_MENU_COLOR = 06243f` | the color of the menu: red, green, blue, **without `#`** (a makefile takes what follows it for a comment) |
| `JO_PC_MENU_ACCENT = ff9a1f` | the one of what is chosen |
| `JO_PC_MENU_TEXT = ffffff` | the one of the texts (default: white, or black on a light menu) |
| `JO_PC_MENU_SLANTED = 0` | the letters and the side of the menu upright |

Without these colors, the menu is the same for all the games: nearly black (`12161f`), what is chosen in blue (`2468e0`), white texts.

The slab is a dark glass: the game, or its picture, is seen blurred behind it. A light goes along its edge, the bar of what is chosen slides from a row to the
next, the texts come one after the other. The player turns all this off with Options, Game, Menu effects (`effects` in the part `menu` of the settings). It is
also off when the window is drawn without a graphics card.

## Finer textures

A folder `pc_textures` in the project, if there is one, gives the PC version finer textures. Nothing changes for the Sega Saturn nor in the sources of the game. For each one, two pictures:

| File | |
|---|---|
| `NAME.game.png` | the texture of the game, all its texels: it is found by them, whatever shows it |
| `NAME.png` | the one to show in its place: each side 2, 4 or 8 times as long, 1024 dots at most |

- The parts that the engine cuts of a texture near the camera, and its copies in other colors (another light), are found too. A smaller copy for far away isn't.
- Textures without transparency, of 16 colors or RGB, on the polygons of the 3D. With OpenGL, and the settings `detailed_textures` and `smooth_textures`.
- About 48 textures of 256 x 256 at the same time: when there is no more room, the ones of the game are shown.

`Projects/demo - rally/tools/track_textures.py --pc` makes them from the generator of the textures.

## The picture

It is as good as it can be, without a line in the makefile. To keep the one of the Saturn: `JO_PC_AS_SATURN = 1`, or a part of it:

| | by default | |
|---|---|---|
| `JO_PC_RESOLUTION` | 4 | the sprites and the polygons with so many times more dots, 1 to 4 |
| `JO_PC_ANTIALIASING` | 4 | smooth edges: so many samples for a dot, both ways, 1 to 4 (by the processor: at most 4 with the resolution) |
| `JO_PC_SMOOTH_MESH` | 1 | real transparency in place of the dotted one (the mesh of the VDP1, "screen door"). Also: a light that lets the ground through does it under another transparent screen too (the shadow of a cloud), where the VDP2 can't with most palettes |
| `JO_PC_SMOOTH_COLORS` | 1 | shades of light without bands: 24 bits, not 15 |
| `JO_PC_PRECISE_3D` | 1 | the 3D without its shakes, and textures that follow the perspective |
| `JO_PC_SMOOTH_TEXTURES` | 1 | the textures of the 3D without squares (with the precise 3D) |
| `JO_PC_SOFT_SHADOWS` | 1 | a shadow in the corners of the 3D (with the precise 3D) |
| `JO_PC_GLOW` | 1 | a halo around what is bright |
| `JO_PC_LIGHTS` | 1 | with OpenGL: the lamps of `glow.h`, the halos and the flames the game draws, and at night what the VDP2 does not darken (a lamp, a window) light the 3D around them; the sun of `box_shadow.h` makes shadows on the ground |
| `JO_PC_SUNLIGHT` | 1 | with OpenGL, outside (a bright sky of the VDP2): the light of the sun and the shadows that the 3D casts. Toward the light of `jo_3d_box_shadow_direction()`, else of `jo_3d_light()`, else a place in the sky of the world |
| `JO_PC_REFLECTIONS` | 1 | with OpenGL: what a mesh of `jo_3d_set_mesh_environment()` reflects is worked out for each dot, without facets; a half transparent floor over a reflection (`jo_3d_set_mirror()`) shows more of it seen from the side, less from above |
| `JO_PC_AIR` | 1 | with OpenGL and `JO_PC_LIGHTS`: a haze far away, outside, and the light seen in the air: around the lamps, past the trees |
| `JO_PC_WATER` | 1 | with OpenGL, the waters of `water.h` (`jo_water_draw()`): ripples, the sky and the scenery they reflect, the bottom seen through a clear one |
| `JO_PC_DETAILED_TEXTURES` | 1 | with OpenGL and `JO_PC_SMOOTH_TEXTURES`: a texture of the 3D seen from near is not blurred, and has a grain finer than its texels, as strong as they differ from each other (a sand, a wood; none on a paint nor beside the outline of a letter) |
| `JO_PC_FINE_2D` | 1 | with OpenGL and `JO_PC_SMOOTH_TEXTURES`: the sprites and the pictures of the VDP2 drawn between their dots, along their outlines: no squares, no stairs |
| `JO_PC_SMOOTH_MOTION` | 1 | with OpenGL and `JO_PC_PRECISE_3D`: a game of 30 or 20 images a second is seen at 60. It takes the place of `smooth_camera.h`, whose slide would leave the 3D as on the Saturn. On a faster screen (75, 100, 144... up to 240 Hz), a picture for each of its refreshes, also for a game of 60, that keeps its speed (as long as the computer has the time: else 60). The next frame is already drawn while one is shown, as on the Saturn: the pictures between the two are made from both (`pc_between.c`). The game itself isn't faster, and nothing is shown later |
| `JO_PC_WIDE` | 0 | with OpenGL and `JO_PC_PRECISE_3D`: the 3D on a whole wide screen, 16 / 9. More of the world is seen on both sides; the gauges and the texts stay in the middle, where the game puts them. A frame without 3D (a menu, a 2D game) keeps its shape, black beside it, and the VDP2 shows what its maps have there. A game that hides by itself what is out of a 4 / 3 view shows a hole on the sides: 0 for it |
| `JO_PC_SHARP_DETAILS` | 1 | with OpenGL: the details of the textures sharper |
| `JO_PC_LIGHT_ANTIALIASING` | 0 | with OpenGL and `JO_PC_ANTIALIASING`, for a small graphics card: few samples in each picture, which goes on from the one before it |
| `JO_PC_VSYNC` | 1 | each picture is shown whole, with the refresh of the screen (a screen of less than 60 Hz: never, the game would be slower) |
| `JO_PC_SMOOTH_TEXT` | 1 | with OpenGL: the text of `jo_printf()` drawn with the outlines of real letters, at the same place and in the same colors. A font that a game writes over the one of the engine too, each letter at the place of its code: with its border and its shades from the top to the foot; what isn't a letter there stays as it is. The fonts of `jo_font_load()`, `jo_vdp2_set_nbg2_8bits_font()` and `jo_vdp2_set_nbg3_8bits_font()` too, up to 8 x 12 dots, when they are made of one color, or of shades from the top to the foot, alone, with a border or with a shadow: at the same place, as thick as in the font. A bigger font, or a letter that a game draws as a sprite of its own, stays as it is |
| `JO_PC_COLORS` | natural | with OpenGL: `natural`, `vivid`, `warm` or `film` |
| `JO_PC_DRAW_DISTANCE` | 3 | so many times farther, 1 to 8 |
| `JO_PC_FULL_MODELS` | 1 | the detailed models at any distance |
| `JO_PC_SCREEN` | sharp | how the picture is made bigger: `sharp`, `smooth`, `scanlines`, or `tube`: scanlines on the curved screen of an old TV |
| `JO_PC_RENDERING` | auto | who draws: `opengl` (the graphics card), `software` (the processor), `auto`: OpenGL 3.3 if the computer has it. `software` as on the Saturn |
| `JO_PC_FULL_SCREEN` | 1 | the first start in full screen |

The player can change all of them in the menu. A game that one of them would break (gauges or rules not made for a wide screen, scenery that
shows its holes from farther) keeps it for itself: `JO_PC_LOCKED = wide draw_distance`, the names above in lower case, without `JO_PC_`. Such a
setting keeps the value of the makefile whatever the file of the settings says, is not in the menu, and no quality changes it, nor the
"Retro look". The command line still can (`--set wide=1`), to try it. The full screen, the sound, the controls and the languages
always are the player's: they can't be locked.

While the program starts, a small window shows the name of the game (`JO_PC_TITLE`, else `JO_GAME_TITLE`) and a bar, until the game
has something on its screen.

One of them written with `JO_PC_AS_SATURN = 1` has the last word. In the menu, Options, Picture, the quality has the same choices all at once:
low (about ten times less work for the graphics card: start there when a game is slow), medium, high (as the makefile says), ultra. As on the Sega Saturn: "Retro look", in the
advanced settings. The game is seen on the right of the page: the effect of each choice. `JO_PC_PORT1`, `JO_PC_PORT2` and `JO_PC_PLAYERS` say what is plugged
in at first, when the sources of the game do not show it.

A game that chooses by itself, with its own constants, how far its things are drawn or detailed can have others on a PC: the ones
that its sources let the makefile change (`#ifndef NAME`), written in `JO_PC_DEFINES = "TREE_DISTANCE=900" "MAX_TREES=64"`. The build
for the Saturn doesn't read it.

- With `water`, a water of `water.h` is clear from above and deep from the side: its bottom is seen near the camera, it reflects the sky and the scenery, and what is under it
  is lost little by little with the depth.
- With OpenGL, the lights are made as a computer of today does: halos of all sizes, that also light what is around them. The processor
  draws the frame as the Saturn has it too: a game can read it.
- By the graphics card, the textures that do not change are kept decoded, what is hidden by the 3D is not computed, and the opaque polygons are
  drawn from the nearest: the picture is the same, sooner.
- By the processor, the drawing is shared by its cores. The quality stays the one that was chosen, on any computer: when the game slows
  down, the page Picture shows the time of the drawing (under 16 ms: 60 pictures a second).
- The screens of the VDP2 keep their dots: only what the VDP1 draws is finer. Nor in the modes of 640 and 704 dots and the interlaced ones.
- The draw distance and the full models are the ones of the engine: `jo_3d_scene_set_draw_distance()`, `jo_3d_scene_set_fade()`,
  the properties `draw_distance`, `far_model` and `far_distance` of the entities. The automatic draw distance is off then. The fog
  does not move.
- The shades are the ones of the gouraud on RGB colors. A palette keeps its number of colors.
- There is room for 12000 commands of the VDP1 a frame, always.

## What a game has to do

Nothing: its code stays the one of the Saturn, with no line for the PC in it.

- **The order of the bytes.** The SH-2 writes the high byte of a number first, a PC the low one. The compiler of the export puts
  the memory of the program in the order of the Saturn: the files of the game, its textures, its tables, the registers are read
  as they are there. (`Compiler/COMMON/jo_pc_saturn.py`)
- **The loops that wait for the hardware.** A loop that only looks at the memory (`while (!flag);`) is found, and the next VBLANK
  happens in it.
- **The hardware used without the engine.** A DMA of the SCU started by its registers, the keys of the sound chip: done at once.

- **The loops that pause.** `jo_cpu_pause()` in a loop that lasts: the next VBLANK happens too.

A folder `cd_pc` in the project, beside `cd`: its files take the place of the ones of the same name in the PC version (a model with more
polygons, a better texture), or are added. The disc of the Saturn does not have them.

The lines of assembly of the SH-2 in the C code of a game (`__asm__`) are written again in C by the tool (`Compiler/COMMON/jo_pc_sh2.py`):
the moves, the arithmetic, the products, the jumps, `tas.b`... It says which line it does not know.

What can still need a version in C under `#ifdef JO_PC`: assembly that changes the CPU itself (`ldc`, `sleep`, its stack), a `.s` file,
a use of the division unit by its registers.
Fields of bits (`int a : 4;`) work, but one laid over the bytes of a file is not read as on the Saturn.
A game with a draw distance of its own can write it `JO_FARTHER(distance)` (the same distance on the Saturn), to follow the setting of the player.

## For the engine

The Saturn and the PC share the same sources. What is only for a PC is under `#ifdef JO_PC`, or behind a macro of `jo_engine/jo/pc.h` that is nothing on
the Saturn (`JO_HARDWARE_WAIT()`, `__jo_pc_lamp()`...): the program of the Saturn has no trace of it, not one byte.

A new use of the hardware needs its PC side too. The files of `jo_engine/pc` read the memory of the Saturn with `pc_saturn.h`.

A game runs without a window, with the same keys at the same frames, and gives the same pictures each time:

    build_pc/windows/fighters.exe --hidden --press 100:LEFT:4 --shot 300:turn.bmp --frames 300 --as-saturn

`--keep 400` and `--give-back 100` do as F5 and F9, at these VBLANKs (with `--saves FOLDER`): the game given back in another run must go on with the same pictures.

What a file of `jo_engine/pc` knows of the game, and that isn't in the memories of the Saturn, is said to `pc_state.c` (`pc_state_part()`), or its file is in
`OF_GAME` of `jo_pc.py`: else it isn't given back.

## Limits

- It says nothing about the speed of the Saturn: a scene too heavy for it is smooth on a PC.
- Not there: modem, serial port, MPEG card, MIDI, sounds looped backwards, code loaded from the CD.

The hardware in software and the first adaptation of the engine were written by alfanhui.

## Keeping it right

The games need nothing.

After any change of the engine:

    python Compiler/COMMON/jo_pc.py --test

It compiles some samples for a PC, runs them without a window and looks at their pictures.
(`--test all`: all the samples; `--test sonic "3D water"`: these ones; the names without `demo - `.) For a change that must not be seen
(an optimization, a clean up), `--test --before` first keeps the pictures, and `--test` compares them after.

When it finds something:

- **It does not compile**: some assembly of the SH-2 that the tool does not know, or a register used in a new way. Its version in C goes under `#ifdef JO_PC`
  beside it.
- **STUCK**: a loop waits for the hardware and nothing says so: `jo_cpu_pause()` in it is enough.

## Thanks

The letters of the menu are those of [Noto Sans](https://fonts.google.com/noto) (Noto Sans, Noto Sans CJK), by the Noto project authors,
under the SIL Open Font License 1.1.

To alfanhui, who had the idea of a native PC build of the games, and wrote its first version (issue 123).
