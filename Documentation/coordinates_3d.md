# The 3D axes and units {#coordinates_3d_guide}

## The axes

| Axis | Direction |
|---|---|
| X | to the right |
| Y | **down** (the up of the world is -Y) |
| Z | away from the camera, into the screen |

- The camera of `jo_3d_camera_init()` is at (0, 0, -150) and looks at (0, 0, 0): toward +Z, the X axis to the right of
  the screen, the Y axis down.
- A ground is a plane of constant Y, its objects above it at a smaller Y; a jump goes toward -Y.
- **The front face of a polygon**: its corners turn clockwise when it is seen from the front (Y down). `JO_3D_PLANE_VERTICES(S)`
  faces -Z (the camera by default); `jo_3d_set_quad_vertices()` gives any quad from its center and 2 half edges. A
  polygon `JO_3D_SINGLE_PLANE` is not drawn from the back.
- `jo_model.py` turns the models of the 3D tools (OBJ: Y up, right handed) into these axes (left handed): a turn of 180
  degrees around X, (x, -y, -z), the order of the corners reversed.

## The units

- **Positions**: the functions that take `int` (`jo_3d_translate_matrix()`, `jo_3d_camera_set_viewpoint()`, the
  vertices of `jo_3d_create_mesh_from_vertices()`) take whole units; the `_fixed` functions take `jo_fixed` (16.16:
  `jo_int2fixed(1)` is one unit). The engine computes in `jo_fixed`.
- **A unit and a pixel**: a point at the projection distance from the camera is drawn at the scale 1 (one unit, one
  pixel). Nearer it is bigger, further smaller: an object of size S at the depth Z covers S x distance / Z pixels.
  `jo_3d_get_projection_distance()` gives the distance (pixels, `jo_fixed`): half the width of the screen divided by
  the tangent of half the angle of view (`jo_3d_perspective_angle()`, 90 degrees by default: 160 in 320 x 224).
- **The near plane**: nothing is drawn nearer than the projection distance divided by 2^level
  (`jo_3d_display_level()`, 4 by default: 10 units in 320 x 224). **The far limit**: the depth limit of the window
  (`jo_3d_window()`).
  - **Breaking change**: the default level was 3 (20 units). A game that counted on it calls
    `jo_3d_display_level(3)`.
  - A polygon cut by the near plane on the screen is seen through and costs about a millisecond of clipping at each
    frame: keep the near plane nearer than the camera can come to a wall, the polygons then cross it beside the screen.
- **The range of the coordinates**: `jo_fixed` holds -32768 to 32767 units. A product of 2 `jo_fixed` in 32 bits
  overflows from about 180 x 180: `jo_fixed_mult()` (64 bits). A distance squared overflows from 181 units: compare the
  distances themselves (`jo_vector_fixed_length()`), or the squares of smaller units.
- **The scale of a game**: choose one unit per pixel at the distance of the action (a character of 32 units seen at
  the projection distance is 32 pixels high), and the textures at about one texel per unit.

## The angles

| Type | A turn | Functions |
|---|---|---|
| `jo_angle` | 65536 (`JO_DEG_TO_ANGLE(90)` = 16384) | `jo_3d_rotate_matrix_angle_x()`..., `jo_sin_angle()`, `jo_cos_angle()`, `jo_atan2_angle()` |
| degrees (`int`) | 360 | `jo_3d_rotate_matrix()`, `jo_3d_rotate_matrix_x()`..., `jo_sin()`, `jo_cos()` |
| radians (`float`) | 2 pi | `jo_3d_rotate_matrix_rad()`...: slow (float), for the tools only |

`jo_3d_rotate_matrix(x, y, z)` turns around X, then Y, then Z. A `jo_angle` (a `short`) wraps by itself: 32768 is
-32768, half a turn either way.

## Matrices

`jo_3d_push_matrix()` saves the current matrix, `jo_3d_pop_matrix()` gives it back: a part of an object (a wheel, an
arm) is placed in the matrix of its object. `jo_3d_camera_look_at()` first, then for each object: push, translate,
rotate, draw, pop.
