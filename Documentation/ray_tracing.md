# Ray tracing on the VDP2

Mirrors, gold and glass over an endless floor, at 50 or 60 images per second. The floor slides under the picture and the mirrors always
show it right. It costs about 0.2 ms per frame to the main CPU: the rays are traced once, on the PC.

**To try it without writing code**: double-click `Jo Tools.bat` (`./jo_tools.sh` on Linux and macOS), "Try an example", "ray traced pictures".
The example is made from a text, `RAYS.TXT`. Change a line, drop it on Jo Tools, choose the project: the picture changes.

## The text of a scene

```
scene GOLD MOON
poses 48
ball chrome   0    floor  0.5  1
ball gold     0    floor  0.5  0.46  orbit=1.8
ball red     -1.8  floor -1.6  0.36  bounce=1
```

A line is a thing: what it is, its matter, its place (to the right, up, forward), its size. `floor` in the place of the height puts it on
the floor. The camera sees from -3 to 3 to the right and from -2 to 2 forward.

| | |
|---|---|
| What | `ball`, `box`, `ring`, `knot`, `cone`, `letter-j`, `letter-o`, `picture LOGO.PNG` (black on white: your logo, cut in the matter) |
| Matter | `chrome`, `gold`, `copper`, `glass`, or a paint: `red`, `green`, `blue`, `orange`, `yellow`, `white`, `black`, or `.8,.2,.1` |
| Form | `thick=.2`, `high=1.5` (a box), `yaw=30`, `tilt=10`, `roll=45` (degrees) |
| Moves | `turn=1` (around itself, turns in a loop), `spin=1` (like a wheel), `orbit=1.8` (around its place: how far), `swing=30` (degrees), `bounce=1` (how high), `float=.1` (how high) |
| When | `times=2` (how many times in a loop), `phase=.5` (it starts at the half) |

- `poses 48`: how many pictures for a loop of moves. More: smoother, slower to make, more memory (1200 KB at most for a scene). Two things
  that look the same after a part of a turn need only this part: `turn=1/4` for a cube, `spin=1/3` for the knot.
- `frames 2`: each picture of the loop stays 2 images of the screen (slower).
- `floor TILES.PNG` before the first scene: your floor (256 x 256 pixels) in the place of the marble.
- Up to 16 scenes in a file. The next one is read on the CD while the floor moves: some seconds when it moves.

## The text of a shape

One object, seen from any side: the camera turns too. It must be round around the line from the eye to its middle.

```
shape MIRROR IN GLASS
ball glass 1
ball mirror .52
```

The parts: `ball SIZE`, `ring SIZE THICK`, `bubble SIZE THICK`, `cylinder SIZE HALF_LENGTH`, `lens`, `dish`, `waves`, `cone`, `tube`, in `mirror`
or `glass`. Their size goes to 1.

## In a game

`jo/ray_tracing.h`, the same functions for the scenes and the shapes:

```c
static jo_ray_tracing_view  view;

jo_ray_tracing_load("SHOW.RAY");            // once
jo_ray_tracing_draw(&view);                 // each frame, first
jo_ray_tracing_move_with_pad(&view);        // or jo_ray_tracing_move()
jo_ray_tracing_show(1);                     // another picture of the file
jo_ray_tracing_set_metal(color);            // the gold becomes copper, blue steel...
```

- In the makefile: `JO_LOW_WORK_RAM_FOR_MALLOC = 1`.
- It takes the memory of the VDP2: with a scene, the other screens are hidden and the text is made of sprites (`jo_font_create_printf()`). With
  a shape, NBG0 and `jo_printf()` stay.
- The sprites and the polygons of the VDP1 are free: they are drawn over the picture, without a reflection in it.
- The sample: `Samples/demo - vdp2 ray tracing`.

The tool alone: `python3 Compiler/COMMON/jo_ray.py SCENES.TXT cd/SCENES.RAY` (`--draft`: fast, for a first look). It writes `SCENES.PNG` too:
what will be on the screen.
