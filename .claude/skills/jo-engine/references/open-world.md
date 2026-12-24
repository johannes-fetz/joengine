# An open world on the Saturn with the Jo Engine

A city, an island, a country where the player goes anywhere, without a loading. The map is on the CD, only what is around the
camera is in memory. The numbers are the ones of a city of 768 x 768 m, crossed at 12 m/s and at 30 images per second without a late frame
(measured in Mednafen): take them as a start, then measure your own.

## The rule: nothing follows the size of the map

The memory, the VRAM and the time of a frame depend on what is around the camera only. The map can then grow 10 times without any
change in the game. Only small tables cover all of it: the place of each chunk on the disc (8 bytes per chunk and level), a grid of
the ground (land, water, road: 2 bits for a cell of 2 m), the graph of the roads. Cut the map in chunks from its first version: it
is hard to add later.

## The chunks

- **Squares of 32 m.** Smaller: too many reads and models. Larger: too much is read and drawn for a corner that is seen.
- **A quad belongs to the chunk of its middle.** It may go out of it: bound this (16 m), and count it in the radius of the chunk
  when the chunks out of the view are dropped. Else the ground in front of the camera disappears when its chunk is behind it.
- **The same points on the common side of 2 chunks**, at all the levels of detail: no T-junction, no crack.
- **The textures are shared** and stay in the VRAM (one file loaded at the start). A chunk holds only points, polygons and names of
  textures: reading one never touches the textures.
- The generator stops when a part is bigger than its slot (below).

## The levels of detail, in rings

A ring is the square of chunks at the same distance from the chunk of the camera.

| Level | Read | Drawn | Biggest part |
|---|---|---|---|
| Near: the ground and the walls with their textures | rings 0 to 2 | up to 48 m | 10 KB |
| Far: the volumes, few polygons | rings 0 to 2 | up to 80 m | 3 KB |
| Very far: a silhouette in plain colors | rings 3 to 5 | to the end of the view | 1.5 KB |

- **Read one ring more than drawn**: a chunk is ready before it is seen.
- **The far model stands in for the near one** while the near one is read: a poor wall, never a hole.
- The very far rings serve a camera that goes up (a helicopter, a roof). On the street, don't read the rings beyond the view.
- Measure the distance to the chunk on the ground, not the depth in the view: a level that changes when the camera turns flickers.

## The slots: a fixed memory

One slot for each chunk of the rings of a level, 4 more for the chunks left behind while the next ones are read, each one as big as the
biggest part of its level. With the table above: 29 x 10 KB + 29 x 3 KB + 100 x 1.5 KB, about 530 KB in the low work RAM.

- **Allocate them once** (`jo_malloc_set_slow_memory_first(true)`, then `jo_malloc()`): no `jo_malloc()` for a chunk while the game
  runs, no fragmentation.
- To enter a chunk without a free slot: take the slot of the ready chunk that is the farthest out of its ring. Never one that is
  being read.
- The states of a slot: free, being read, read, ready.
- One byte per chunk and level gives its slot: no search when the frame is drawn.

## One pack file

A file per chunk costs a search in the directory, a seek, and an entry of `JO_FS_MAX_FILES`. Put all the parts in one file:

- a header with a table: for each chunk and each level, the first sector and the size (0: nothing there);
- each part on whole sectors (`JO_SECTOR_SIZE`), the levels of a chunk together, the chunks row by row;
- `jo_fs_read_part_async_ptr()` reads a part while the game runs, one read at a time.

**A seek costs about as much as reading 8 sectors.** So a read takes the parts needed that follow on the disc: up to 16 sectors, going
through at most 6 sectors that are not needed. They go to a buffer of 32 KB, then to their slots.

```c
typedef enum {SLOT_FREE, SLOT_READING, SLOT_READ, SLOT_READY} slot_state;

typedef struct
{
    slot_state          state;
    int                 chunk;
    unsigned int        size;
    unsigned char       *data;      /* the biggest part of its level, and 4 bytes more */
    jo_3d_model         *model;
}                       chunk_slot;

static chunk_slot       slots[SLOT_COUNT];
static bool             reading = false;

static void             chunk_read(char *contents, int length, int token)
{
    JO_UNUSED_ARG(contents);
    reading = false;
    slots[token].state = length > 0 ? SLOT_READ : SLOT_FREE;
}

static void             read_chunk(const int s, const int chunk, const unsigned int sector, const unsigned int size)
{
    slots[s].chunk = chunk;
    slots[s].size = size;
    slots[s].state = SLOT_READING;
    reading = jo_fs_read_part_async_ptr("WORLD.PAK", sector, size, chunk_read, s, slots[s].data);
    if (!reading)
        slots[s].state = SLOT_FREE;
}

static void             build_chunk(chunk_slot * const s)
{
    s->model = jo_3d_create_model_in_place(s->data, s->size);
    s->state = SLOT_READY;
}
```

A slot is freed with `jo_3d_free_model()` before its memory is read again: the model uses it in place.

## The work of a frame

1. The chunk of the camera, from its place.
2. **One model created**, not in the frame after a late one (`jo_core_get_late_frame_count()`): creating a model takes milliseconds.
3. One read started, if none is waiting.

**The order decides everything when the player goes fast.** The parts read wait to be created: with 45 m/s, dozens of them.

- Create first the near parts of the 3 x 3 chunks around the camera, then the nearest ring, then the nearest level. In the order
  of the slots, the chunk of the camera comes last: a black screen.
- These urgent parts are created even after a late frame, up to 3 per frame. Else the game is late, creates nothing, and stays late.
- Read by rings from the camera too, in each ring in the order of the disc.
- **A speed limit is a tool**: the player must cross a chunk in more time than its ring takes to be read and created.

At the start, after a teleport or a mission: read the rings behind a loading screen, in the order of the disc, until all is created.

## What is drawn

- **Drop the chunks out of the cone of the view** before anything else: their distance ahead and aside (2 products each), with the
  radius of a chunk widened by the slope of the cone.
- The near models on the 2 CPUs: the far chunks to the slave CPU, the ground near the camera (cut in parts) to the master CPU. Move
  a number of polygons from one to the other with `jo_core_slave_idle_time()`, smoothed over some frames: without it, chunks go from
  a CPU to the other at each frame.
- The ground is sorted a little farther (`jo_3d_set_depth_bias()`): the shadows and the feet stay over it.
- The small things (lamps, trees, benches) are standing sprites (`jo_3d_draw_standing_sprite()`), in a list per chunk, each kind with
  its own distance: a hydrant 25 m, a lamp 65 m, a palm to the end of the view.

## The view distance

The detail comes first: the view distance is what the frame rate leaves. 100 m on a street with its walls, its cars and its passers-by is
normal, and good enough when the end is hidden:

- **by the plan of the map**: streets that turn, hills, a tall building at the end of an avenue. The cheapest, and the best looking;
- **by the sky of the VDP2**: a skyline, mountains, a sea painted in it, and a floor of the VDP2 of the color of the ground;
- **by a fog** (`jo_3d_set_fog()`) on the far models only, or sprites that fade (`jo_3d_set_fade_distances()`). A chunk enters the view beyond
  the end of the fade: the player never sees it appear;
- `jo_3d_set_auto_depth_limit()` shortens the view after a late frame.

The color of a far model is the mean of the near one, the ground included: else a beach is grey until the player comes near.

## The life of the world

- **Cars and passers-by exist around the camera only**: created out of the view, removed when they are far. The roads are a graph for all
  the map: a car is an edge of it, a direction and a distance.
- **The ground and the walls under a character** don't come from the models: a grid of heights for all the map, and the boxes of the
  buildings listed per chunk. A character then stands on a chunk that is not read yet.
- **What the player changed** (a door, an object taken) is kept apart, in a small table: the chunk comes from the disc as new.
- **The inside of a building** is a file of its own, read when the player comes to the door.

## The CD is shared

- The music as a CD track stops at the first read. Stream it as a file (`jo_audio_play_music()`): the drive then serves the music
  and the chunks. Keep a margin on its speed: a chunk that waits is a far model for a moment, a music that waits is heard.
- The sounds of the streets stay in the sound RAM (`jo_audio_make_resident()`).

## Checks before showing it

1. **The generator**: no hole in the ground on the common sides, no part over its slot, no building on a road.
2. **A tour of the whole map** on its own, at the highest speed: count the late frames and the frames where the chunk of the camera is not
   ready. Both must be 0.
3. **A turn on the spot** at the places with the most polygons, and against the walls, where the player really stands.
4. **The memory after the tour** (`jo_memory_usage_percent()`, `jo_memory_fragmentation()`): the same as at the start.
5. **A teleport from one end to the other**, several times.
6. **On a console, from a disc**: the reads depend on the moves of the head of the drive.
