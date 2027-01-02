# The tools of the engine, without knowing Python

Drop a file on **Jo Tools** (at the root of the engine): it becomes a file of the Saturn, and a small project that shows it
on the screen, ready to run.

- **Windows**: `Jo Tools.bat`. Nothing to install: Python is in `Compiler/WINDOWS/python`.
- **Linux, macOS**: `./jo_tools.sh` in a terminal. The first time, it installs what it needs in `Compiler/.python`.

Without a file (a double-click on Windows), a menu: try an example, start a project, check a project, build and run it.

**The best start**: the menu, "Try an example". The project it makes has a folder `originals` with what the example is made
from (an image, a text, a model...). Change it, drop it on Jo Tools, choose the project: the game changes.

## What can be dropped

| You have | You get | Good to know |
|---|---|---|
| A 3D model: `.obj`, `.glb`, `.gltf` | `.JOM` | Any model: see below. From Blender: File, Export, glTF 2.0 |
| A map of Tiled: `.tmx` | `.JTM` | Tiles of 8 x 8 or 16 x 16 pixels, 255 colors for the map |
| A song: `.xm`, `.mod` | `.JOT` | From a tracker (OpenMPT, MilkyTracker) |
| A sound: `.wav` | `.WAV` | Converted if the Saturn cannot read it. A long one is played as a music |
| An image: `.png`, `.jpg`, `.bmp`, `.gif`, `.tga` | a sprite, a background or a soft sprite | Jo Tools asks which one. A sprite: a character, an object. A soft sprite: smoke, light, half transparent |
| 2 images: `STONE.PNG` and `STONE_height.PNG` | a texture with a relief | The second one is the height in grey: white is high. Dropping one of them is enough |
| A maze: a `.txt` | a maze in 3D | See below. Your own walls and floor: `WALLS.PNG` (512 x 128) and `FLOOR.PNG` (128 x 128) next to the text |
| Mirrors, gold, glass: a `.txt` | ray traced pictures | A text says what is in the picture: [ray_tracing.md](ray_tracing.md) |
| A folder of a project | its check | What is missing, what will not work, and how to fix it |
| Another file | the same, compressed | `jo_fs_read_file()` reads it as if it was not |

## Any 3D model

A model found on the Internet is not made for the Saturn: Jo Tools prepares it.

- **Too many polygons**: it is simplified to about 700 (`jo_prepare.py --polygons` for another number).
- **One big picture unfolded on the model**: each polygon gets its own small texture, cut from it, in 16 colors.
- **Triangles**: they go by pairs into quads, the shape the Saturn draws.
- **No colors** (no `.mtl` file): the model is white, with a light. Put the `.mtl` file and the pictures next to the `.obj` file.
- **Its size**: it fills the screen. The file `models.txt` of the project keeps it: change it there and drop the model again.

A model with a skeleton (`.glb`) keeps it up to 1400 polygons. The example shows the model without moving it: see
`jo_3d_model_get_pose()` and the sample `demo - 3D vertex animation` for the animations.

A model already made for the Saturn (each face shows its whole texture, or its `.mtl` file has `jo_` options) is converted as it is.

## A maze is a text

```
########
#*  #  #
# # # ##
# #    #
# ### ##
#   #* #
### #  #
########
```

`#` is a wall, a space is free, `*` is a lamp. 4 x 4, 8 x 8 or 16 x 16. Jo Tools says when a line is too short, when a place
cannot be reached, when a corridor is too long. The other characters are objects for your game (`maze->objects`).

## When it does not work

The menu, "Check a project", or drop the folder of the project on Jo Tools. It finds: a function whose module is off in the
makefile, a file read by the code but not in `cd`, a name too long for the CD, a C file forgotten in the makefile, an image
that cannot be read, something loaded at each frame. "Build and run" explains the errors of the compiler too.

"Test the tools" tries each converter on a small file: if one fails, the installation is not complete.

## From a terminal

```
jo_tools.sh FILE...                 convert (the same as dropping it)
jo_tools.sh check FOLDER            check a project
jo_tools.sh new NAME                a new project
jo_tools.sh example KIND            maze, rays, model, map, sprite, background, soft, relief, sound
jo_tools.sh --kind KIND FILE        when the file could be several things
jo_tools.sh --yes --out FOLDER ...  no question: for a script
```

Each converter has more settings when used alone: `python3 Compiler/COMMON/jo_model.py` and the others (their help is at the
start of each file). On Windows: `Compiler\WINDOWS\python\python.exe -E -s Compiler\COMMON\jo_model.py`.

## What still needs a program

The levels of the engine (`.JOL`, `jo_level`), the sprite packs, the sprites lit by pixel (`jo_normals.py`) and the picture that
a mirror or a car paint reflects (`jo_environment.py`) are made by a short Python program: the start of each file shows how. The
portable Python of Windows can run it (numpy and Pillow are in it).
