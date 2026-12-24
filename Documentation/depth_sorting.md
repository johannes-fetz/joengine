# Draw order: sort keys and depth biases {#depth_sorting_guide}

The VDP1 has no depth buffer. The engine sorts the polygons and the sprites of a frame from the farthest to the
nearest and the VDP1 draws them in this order: a nearer polygon covers a farther one (the painter's algorithm). Each
polygon is sorted on **one** depth, its **sort key**. When two polygons overlap on the screen, the one with the smaller
key is drawn last, over the other one, even when it is behind it in the world. Almost every wrong overlap of the 3D
(a polygon seen through another one, a part that flickers) comes from a key that doesn't say which one is in front.

Two tools choose the key: the **sort mode** of the material of the polygon, and a **depth bias** added to the keys.

## The sort key of a polygon

The key is the depth of a point of the polygon in the view (Z of the camera, in world units), chosen by the material:

| Mode | Model file | Key | Use it for |
|---|---|---|---|
| Center (default) | `jo_sort center` | The center of the 4 corners | Most polygons |
| `JO_3D_SORT_MIN` | `jo_sort min` | The nearest corner | What must stay in front of what it touches: a shadow on the ground, the side of a wheel, a sign 1 or 2 cm from a wall |
| `JO_3D_SORT_MAX` | `jo_sort max` | The farthest corner | What must stay behind: a floor, a road, the ground, the dark inside behind a window |
| `JO_3D_SORT_PREVIOUS` | `jo_sort previous` | The key of the polygon before it in the model, seen or not | A decal over the face before it, an object sorted as a whole (as the one drawn before it) |

A textured polygon near the camera is drawn in parts (the subdivision of its texture): with `JO_3D_SORT_MIN` and
`JO_3D_SORT_MAX`, all its parts take the key of the whole polygon; with the center, each part is sorted on its own center.

**An object sorted with the one drawn before it** (a vehicle with its shadow): all its polygons in `JO_3D_SORT_PREVIOUS`
(`jo_3d_set_mesh_sort()`), drawn just after the other one. When nothing of the other one is seen (out of the screen), it is
sorted on the center of its own first polygon. A model skipped by the engine because it is out of the view
(`jo_3d_set_model_culling()`) doesn't count: the key is the one of the object drawn before it.

## The depth bias

A bias is a depth added to the keys of everything drawn after it is set:

| Function | What it does |
|---|---|
| `jo_3d_set_depth_bias(bias)` | The bias of the polygons and sprites of the master CPU drawn next (positive: farther, drawn earlier, behind) |
| `jo_3d_get_depth_bias()` | The bias in use (to restore it after a change) |
| `jo_3d_slave_set_depth_bias(bias)` | The same on the slave CPU (call it on the slave CPU). `jo_3d_slave_begin()` starts it with the bias of the master CPU |
| `jo_3d_floor_reflection_begin(y, bias)` | The objects seen in a floor that reflects, with their own bias (behind the scene); `jo_3d_floor_reflection_end()` restores the one before |
| `jo_cells_depth_bias_at()`, `jo_cells_depth_bias_of()` | The bias of an object in the cells of a level (the cells seen through more portals are drawn behind) |
| `INST.depth_bias` (level file) | The bias of an instance of the scene of a level (see below) |

Rules:

- **The sign**: a positive bias pushes the objects back (drawn before the others), a negative bias brings them forward
  (drawn after, over them). A ship on a road: a negative bias of a few units, the ship stays over the road under it.
- **The bias stays** until it is changed: it isn't reset at the end of the frame. Set it before a draw and restore it
  after (`jo_3d_get_depth_bias()`).
- **The key is limited to 0 to 65535** after the bias is added. A key under 0 becomes 0: several objects with negative
  keys get the same key and their order is lost. Keep a key computed by the game above 0 (a floor of a few units).
- **The bias is per object, not per polygon**: all the polygons of a mesh drawn with a bias move together. Put the
  polygons that need another bias in a model of their own.
- **Choose the smallest bias that works**, and measure it on the geometry: a bias moves the object behind everything
  that is nearer than it by less than the bias, also the things that are really behind it. Too big, the object
  disappears behind a wall that stands in front of it.
- A front layer (`jo_3d_set_front_layer()`, the content of a rear-view mirror) is drawn over everything: the keys of
  the other polygons must stay bigger than its keys (give them a bias).

## The bias of an instance of a scene (`INST.depth_bias`)

The scene of a level (`jo/scene.h`, \ref scene_guide) draws each instance with the bias of the game plus the
`depth_bias` of the instance (version 3 of `INST`, \ref level_format), on both CPUs; the reflection in a floor adds it
to the bias of the reflection. An instance without it (an older file, or 0) is drawn with the bias of the game.

The case that needs it: **what is under a floor, seen from above**. A pillar under a road goes down to the ground. Its
farthest corner is its foot: when the camera passes over the pillar, the foot is right under the camera, nearer than the
far corner of the road over it. The pillar is sorted in front of the road and drawn over it: dark triangles at the
bottom of the screen for a few frames, each time the camera passes over a pillar. No sort mode fixes it (the pillar is
behind the road whatever its key point). The fix: the pillars in their own models, their instances with a positive
`depth_bias`.

How to choose the value: the difference between the keys of the road over the pillar and of the pillar under the
camera, plus a margin. In the anti-gravity racing demo (`tools/make_assets.py`, `PYLON_DEPTH_SAMPLES`), the road near
the camera is cut every sample (5 m) and sorted on its farthest corner: its key is at most about one sample ahead of
the camera, the key of a pillar under the camera is about 0. The bias is 2 samples (100 units): the pillars under the
road are always behind it, and a pillar seen from another part of the track is moved back by 10 m only.

## Finding a wrong order

- **Capture it**: in Mednafen, pause the game and advance image by image (`alt + A`), a screenshot (`F9`) and a save
  state (`F5`) each image. A glitch of one or two images is found by a scan of the screenshots (the pixels of a
  color that should not be there).
- **Read the save state**: the VDP1 commands of the frame (`tools/vdp1_commands.py`) give the polygons in their draw
  order with their place on the screen; the last command that covers a wrong pixel is the polygon drawn over. Its
  color, texture and shape tell which object it is. The command table in the save state is the one of the frame
  being drawn (`FBDrawWhich`), not the one shown: compare it with the frame buffer it draws.
- **Then fix the key**, in this order: the sort mode of the material; the geometry (a big polygon cut in parts, nothing
  hidden inside a closed volume); a bias for the whole object.
