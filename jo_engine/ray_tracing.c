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
/** @file ray_tracing.c
 *  @author Johannes Fetz
 *
 *  @brief Ray traced mirrors, glass and gold over an endless floor, by the VDP2 (RBG0)
 *  @bug No known bugs.
 */

/*
** INCLUDES
*/
#include "jo/jo.h"
#include "internal/tools.h"
#include "internal/vdp2_malloc.h"

#ifdef JO_COMPILE_WITH_FS_SUPPORT

/*
** RBG0 gives for each pixel: place on the floor = start + coefficient x way, with a coefficient for each pixel (parameters B, in a window), traced on
** the PC. Each one has also a color to add, one of 128. Parameters A: the floor around, a coefficient per line.
**
** Shapes: a ray that meets an object round around the axis from the eye to its middle stays in the plane of this axis and of its first direction,
** whatever the number of mirrors and of refractions. This plane cuts the floor along a line that goes through a fixed point, and the direction of
** this line is linear on the screen: it is the way. The coefficients do not change when the floor moves and turns: exact, with 2 matrices per frame.
** NBG1 is the sky and its reflections. An object beside the middle of the screen has another axis: another fixed point, another matrix.
**
** Scenes: the way is the same for all the pixels. The texture repeats, so the line of all the coefficients goes round it and passes near each of its
** texels: a coefficient is the address of any texel. The planes are the floor in several matters (the same cells, another palette): in the light, in
** 3 shadows, in gold, in dark gold, and black for what is not the floor. The scene moves with poses: each one has only the pixels that change, the
** slave CPU writes them during the VBLANK (the bank of the coefficients has no other free time), then its DMA copies the next one to the fast memory.
*/

/** @brief The values of Compiler/COMMON/jo_ray.py */
# define JO_RAY_MAGIC                   (0x4A525932)
# define JO_RAY_VIEW_LINES              (256)
# define JO_RAY_MIDDLE_X                (160)
# define JO_RAY_FOCAL                   (260)
# define JO_RAY_BAND_LINES              (8)
# define JO_RAY_NAME_LENGTH             (20)
# define JO_RAY_CELL_BYTES              (64)

/** @brief Shapes: a shape is made of bands. The first ones have only the sky, there is nothing under the last one */
# define JO_RAY_SHAPE_MIDDLE_Y          (110)
# define JO_RAY_SHAPE_FIRST_BAND        (4)
# define JO_RAY_SHAPE_BANDS             (27)
/** @brief The part of the screen with a coefficient for each pixel, and in it the columns of the shape */
# define JO_RAY_TABLE_LEFT              (76)
# define JO_RAY_TABLE_WIDTH             (216)
# define JO_RAY_SHAPE_WIDTH             (154)
# define JO_RAY_SHAPE_LEFT              (JO_RAY_MIDDLE_X - JO_RAY_SHAPE_WIDTH / 2 - JO_RAY_TABLE_LEFT)
/** @brief How far the shape goes from the middle of the screen (pixels), pixels for a texel on the floor */
# define JO_RAY_ASIDE_MOST              (72)
# define JO_RAY_ASIDE_STEP              JO_FLOAT_TO_FIXED(1.52f)
/** @brief A depth of the file: the floor seen as without shape, the sky */
# define JO_RAY_FLOOR_DEPTH             (-32768)
# define JO_RAY_SKY_DEPTH               (0)
/** @brief A coefficient of the floor without its light */
# define JO_RAY_DEPTH_MASK              (0x80FFFFFF)
/** @brief The floor of the shapes: a bitmap */
# define JO_RAY_TEXTURE_WIDTH           (512)
# define JO_RAY_TEXTURE_LINES           (256)
/** @brief The cells and the colors of 2 shapes in the VRAM: the one displayed, and the next one */
# define JO_RAY_SLOTS                   (2)
# define JO_RAY_MAP_SIZE                (64)
# define JO_RAY_VIEW_CELLS              (40)
# define JO_RAY_CELLS_MOST              (450)

/** @brief Scenes */
# define JO_RAY_SCENE_MIDDLE_Y          (112)
# define JO_RAY_PITCH                   JO_DEG_TO_ANGLE(17)
/** @brief The eye behind the middle of the scene (texels, 16.16) */
# define JO_RAY_EYE_LINE                JO_FLOAT_TO_FIXED(-5.70f * 48)
# define JO_RAY_SCALE                   (4)
/** @brief The way, in texels for a coefficient of 1: a column of the matrix multiplied by JO_RAY_WAY_FOCAL */
# define JO_RAY_WAY_COLUMN              (4000)
# define JO_RAY_WAY_LINE                (8)
# define JO_RAY_WAY_FOCAL               (1024)
# define JO_RAY_AREA_LEFT               (16)
# define JO_RAY_AREA_WIDTH              (288)
# define JO_RAY_SCENE_BANDS             (28)
/** @brief The coefficients of the floor around, after the ones of the scene */
# define JO_RAY_AROUND                  (65000)
# define JO_RAY_PERIOD                  (256)
# define JO_RAY_FLOOR_CELLS             (32)
# define JO_RAY_PAGE_CELLS              (64)
# define JO_RAY_PAGE_ENTRIES            (JO_RAY_PAGE_CELLS * JO_RAY_PAGE_CELLS)
# define JO_RAY_PAGE_BYTES              (JO_RAY_PAGE_ENTRIES * 2)
# define JO_RAY_PLANE_ROWS              (4)
# define JO_RAY_PALETTE_BYTES           ((JO_PALETTE_MAX_COLORS + 1) * sizeof(jo_color))
/** @brief The matters: the last one is black (the color 255 of the first palette) */
# define JO_RAY_PALETTES                (6)
# define JO_RAY_MATTERS                 (JO_RAY_PALETTES + 1)
# define JO_RAY_GOLD                    (4)
# define JO_RAY_DARK_GOLD               (5)
/** @brief The light of the dark gold (256: the one of the gold) */
# define JO_RAY_DARK_GOLD_LIGHT         (146)
/** @brief The color of the metal in the file */
# define JO_RAY_METAL                   JO_COLOR_SATURN_RGB(30, 26, 16)
# define JO_RAY_COLOR_MOST              (31)
/** @brief A channel (R, G or B) of a color seen in the metal of the file, for another metal */
# define JO_RAY_METAL_CHANNEL(CHANNEL, OLD, METAL) \
    JO_MIN(JO_COLOR_SATURN_GET_##CHANNEL(OLD) * JO_COLOR_SATURN_GET_##CHANNEL(METAL) / JO_COLOR_SATURN_GET_##CHANNEL(JO_RAY_METAL), JO_RAY_COLOR_MOST)
# define JO_RAY_POSES_MOST              (128)
/** @brief The color to add: the first byte of a coefficient */
# define JO_RAY_CODE_MASK               (0xFF000000)
# define JO_RAY_PACK_MARGIN             (1024)
# define JO_RAY_POSE_BUFFERS            (2)
# define JO_RAY_KINDS                   (2)
/** @brief The parts of a pose of the file, and the end of the last one */
# define JO_RAY_POSE_PARTS              (8)
# define JO_RAY_NO_LIMIT                (0x10000)
/** @brief How many pixels the slave CPU writes during a VBLANK of 240 lines displayed (measured on a PAL console, computed for NTSC) */
# define JO_RAY_PIXELS_PAL              (5000)
# define JO_RAY_PIXELS_NTSC             (1500)
/** @brief The lines of a frame, the last ones where a pose may start (after them, it waits for the next VBLANK) */
# define JO_RAY_LINES_PAL               (313)
# define JO_RAY_LINES_NTSC              (263)
# define JO_RAY_LAST_START              (JO_TV_HEIGHT + 7)
/** @brief The lines kept free at the end of the VBLANK */
# define JO_RAY_LINES_KEPT              (4)
/** @brief TVSTAT: in the VBLANK. VCNT: its bits, after the synchronization it counts to 512 at the end of the frame */
# define JO_RAY_TVSTAT_VBLANK           (1 << 3)
# define JO_RAY_VCNT_MASK               (0x3FF)
# define JO_RAY_VCNT_END                (512)

/** @brief The picture leaves the floor and comes back from it: lines per tick. Between 2 files, the floor goes in a mist: levels per tick */
# define JO_RAY_OPEN_LINES              (9)
# define JO_RAY_MIST_STEP               (12)
# define JO_RAY_MIST_MOST               (255)
# define JO_RAY_MIST_SCREENS            (JO_RBG0_SCREEN | JO_NBG1_SCREEN)
/** @brief A reading stops the game: the transition does not jump after it */
# define JO_RAY_TRANSITION_TICKS_MOST   (2)
/** @brief Frames before the memory of a hidden picture changes: the screen is late on the program */
# define JO_RAY_HIDDEN_FRAMES           (3)

/** @brief The part of the speed lost at each tick: 1 / 32 */
# define JO_RAY_SPEED_LOST_SHIFT        (5)
# define JO_RAY_PAD_SPEED               JO_FLOAT_TO_FIXED(0.09f)
# define JO_RAY_PAD_TURN                (200)
/** @brief The travel by itself: its speed, the turns of the camera, the waves of the shape */
# define JO_RAY_AUTO_SPEED              JO_FLOAT_TO_FIXED(1.1f)
# define JO_RAY_AUTO_TURN               (110)
# define JO_RAY_AUTO_TURN_WAVE          (37)
# define JO_RAY_AUTO_ASIDE_WAVE         (150)
# define JO_RAY_AUTO_WAVE               (47)
/** @brief Ticks without the pad before it travels by itself again */
# define JO_RAY_PAD_IDLE                (120)

enum {JO_RAY_SHAPES, JO_RAY_SCENES};
enum {JO_RAY_BANK_RAYS, JO_RAY_BANK_RAYS_END, JO_RAY_BANK_FLOOR, JO_RAY_BANKS};
enum {JO_RAY_VRAM_CELLS = JO_RAY_BANKS, JO_RAY_VRAM_MAP, JO_RAY_VRAM_COUNT};

typedef struct
{
    char                                name[JO_RAY_NAME_LENGTH];
    /** @brief In the file (bytes) */
    unsigned int                        place;
    unsigned int                        size;
}                                       jo_ray_entry;

/** @brief The start of the file */
typedef struct
{
    unsigned int                        magic;
    short                               kind;
    short                               count;
    /** @brief Scenes: the biggest pose (bytes) */
    unsigned int                        pose_bytes;
    /** @brief Scenes: how many colors of light_colors are seen in the metal (the last ones) */
    int                                 metal_colors;
    jo_ray_entry                        entries[JO_RAY_TRACING_MOST];
    jo_color                            light_colors[JO_VDP2_DEPTH_COLORS];
    jo_color                            sky[JO_RAY_VIEW_LINES];
    /** @brief The floor around: a coefficient per line */
    unsigned int                        around[JO_RAY_VIEW_LINES];
    jo_color                            floor_colors[JO_PALETTE_MAX_COLORS + 1];
}                                       jo_ray_file;

/** @brief Shapes: after the start of the file, then the bitmap of the floor, then the shapes */
typedef struct
{
    /** @brief The way on the floor, in texels for a unit of the coefficients (16.16): for a pixel to the right, a pixel down, the focal */
    jo_fixed                            right;
    jo_fixed                            down;
    jo_fixed                            forward;
    /** @brief The fixed point, forward from the shape (texels, 16.16) */
    jo_fixed                            point;
    /** @brief For each pixel between the shape and the middle of the screen: the way of a line, the move of the fixed point to the right */
    jo_fixed                            aside_line;
    jo_fixed                            aside_point;
}                                       jo_ray_axes;

/** @brief A shape, then its bands (compressed) */
typedef struct
{
    /** @brief The shift of its depths */
    int                                 shift;
    jo_color                            colors[JO_PALETTE_MAX_COLORS + 1];
    int                                 places[JO_RAY_SHAPE_BANDS + 1];
}                                       jo_ray_shape;

/** @brief A band: its map and its new cells; from the first one with rays, its rays are before the cells */
typedef struct
{
    unsigned short                      map[JO_RAY_VIEW_CELLS];
    unsigned short                      first_cell;
    unsigned short                      cells;
}                                       jo_ray_band;

typedef struct
{
    short                               depths[JO_RAY_BAND_LINES][JO_RAY_SHAPE_WIDTH];
    unsigned char                       lights[JO_RAY_BAND_LINES][JO_RAY_TABLE_WIDTH];
}                                       jo_ray_band_rays;

/** @brief A scene: its first pose in bands (compressed), then its poses */
typedef struct
{
    int                                 poses;
    /** @brief The frames of a pose, the most pixels in one of them */
    short                               pose_frames;
    short                               pose_pixels;
    /** @brief The coefficient of the black pixels */
    unsigned int                        black;
    int                                 band_sizes[JO_RAY_SCENE_BANDS];
    int                                 pose_sizes[JO_RAY_POSES_MOST];
}                                       jo_ray_scene;

/** @brief Pixels that follow each other: their place, their number, then a coefficient per pixel, or its first byte (the rest: black) */
typedef struct
{
    unsigned short                      place;
    unsigned short                      count;
}                                       jo_ray_span;

/** @brief The start of a pose: its spans of coefficients, then its spans of codes */
typedef struct
{
    unsigned short                      spans;
    unsigned short                      black_spans;
    /** @brief Words from the end of this header to the black spans */
    unsigned short                      black_start;
    unsigned short                      unused;
    /** @brief The first place after each part (the same number of pixels to write in each one) */
    unsigned short                      limits[JO_RAY_POSE_PARTS];
}                                       jo_ray_pose;

typedef enum
{
    JO_RAY_OPEN,
    JO_RAY_READ_BANDS,
    JO_RAY_READ_POSES,
    JO_RAY_READY
}                                       jo_ray_state;

/** @brief What is loaded */
typedef struct
{
    jo_ray_file                         *file;
    jo_file                             cd;
    bool                                cd_open;
    char                                filename[JO_FS_MAX_FILENAME_LENGTH + 1];
    void                                *vram[JO_RAY_VRAM_COUNT];
    /** @brief The coefficients */
    unsigned int                        *rays;
    jo_ray_state                        state;
    int                                 current;
    /** @brief The next picture asked, -1: none */
    int                                 waiting;
    int                                 next_part;
    /** @brief The lines of the picture that are shown, from the last one. The mist on the floor, the frames without picture */
    int                                 shown_lines;
    int                                 mist;
    int                                 hidden_frames;
    jo_palette                          palettes[JO_RAY_PALETTES];
    int                                 palettes_count;
    /** @brief Scenes: the colors of the palettes, until they are in the color RAM */
    jo_color                            *colors;
    int                                 next_palette;
    void                                *buffer;

    /** @brief Shapes */
    jo_ray_axes                         axes;
    const jo_ray_shape                  *shapes[JO_RAY_TRACING_MOST];
    int                                 slot;

    /** @brief Scenes */
    jo_ray_scene                        scene;
    const jo_ray_pose                   *poses[JO_RAY_POSES_MOST];
    /** @brief The next pose and the one before, in the fast memory */
    unsigned int                        *pose_ready[JO_RAY_POSE_BUFFERS];
    void                                *pose_memory;
    int                                 ready;
    int                                 next_pose;
    /** @brief The poses are displayed: before the end of their reading, that started at this VBLANK */
    bool                                moving;
    /** @brief A pose was not started: too late in the VBLANK */
    bool                                late;
    unsigned int                        read_start;
    int                                 speed;
    int                                 wait;
    /** @brief The pose is written in 1, 2, 4 or 8 images */
    int                                 parts;
    /** @brief The parts of the file that are written (JO_RAY_POSE_PARTS), in how many images until now */
    int                                 part;
    int                                 images;
    const unsigned int                  *next_spans[JO_RAY_KINDS];
    int                                 spans_left[JO_RAY_KINDS];
}                                       jo_ray_data;

static jo_ray_data                      *__jo_ray = JO_NULL;
/** @brief The next file, and its picture (see jo_ray_tracing_change()) */
static char                             __jo_ray_next_file[JO_FS_MAX_FILENAME_LENGTH + 1] = "";
static int                              __jo_ray_next_index = 0;

/** @brief The window of the picture: its last lines, on the floor that goes on without it */
static void                             jo_ray_set_window(const int left, const int top, const int width, const int height)
{
    const int                           lines = JO_MIN(__jo_ray->shown_lines, height);

    jo_vdp2_set_window(JO_VDP2_WINDOW_0, left, top + height - lines, width, lines);
}

static void                             jo_ray_close(void)
{
    if (__jo_ray->cd_open)
        jo_fs_close(&__jo_ray->cd);
    __jo_ray->cd_open = false;
}

static bool                             jo_ray_open(void)
{
    jo_ray_close();
    __jo_ray->cd_open = jo_fs_open(&__jo_ray->cd, __jo_ray->filename);
    return (__jo_ray->cd_open);
}

static bool                             jo_ray_create_palettes(const int count)
{
    for (; __jo_ray->palettes_count < count; ++__jo_ray->palettes_count)
    {
        jo_create_palette(&__jo_ray->palettes[__jo_ray->palettes_count]);
        if (__jo_ray->palettes[__jo_ray->palettes_count].data == JO_NULL)
            return (false);
    }
    return (true);
}

/** @brief Only when no other palette was created after them (the palettes are freed from the last one) */
static void                             jo_ray_free_palettes(void)
{
    if (__jo_ray->palettes_count && __jo_ray->palettes[__jo_ray->palettes_count - 1].id == __jo_current_palette_id)
        jo_palette_free_from(__jo_ray->palettes[0].id);
}

/*
** SHAPES
*/

/** @brief A line of coefficients */
static void                             jo_ray_write_line(const jo_ray_band_rays * const band, const int line, const int y, const int shift)
{
    volatile unsigned int               *out;
    const unsigned char                 *lights;
    const short                         *depths;
    unsigned int                        floor;
    int                                 scale;
    int                                 x;

    out = __jo_ray->rays + JO_RAY_ASIDE_MOST + y * JO_RAY_TABLE_WIDTH + JO_RAY_TABLE_LEFT;
    lights = band->lights[line];
    depths = band->depths[line] - JO_RAY_SHAPE_LEFT;
    floor = __jo_ray->file->around[y] & JO_RAY_DEPTH_MASK;
    scale = (int)__jo_bits[shift];
    for (JO_ZERO(x); x < JO_RAY_TABLE_WIDTH; ++x)
        if (x < JO_RAY_SHAPE_LEFT || x >= JO_RAY_SHAPE_LEFT + JO_RAY_SHAPE_WIDTH || depths[x] == JO_RAY_FLOOR_DEPTH)
            out[x] = floor | (unsigned int)lights[x] << 24;
        else if (depths[x] == JO_RAY_SKY_DEPTH)
            out[x] = JO_VDP2_NO_LONG_DEPTH;
        else
            out[x] = JO_VDP2_LONG_DEPTH(depths[x] * scale, lights[x]);
}

static  __jo_force_inline char          *jo_ray_slot_cells(void)
{
    return ((char *)__jo_ray->vram[JO_RAY_VRAM_CELLS] + __jo_ray->slot * JO_RAY_CELLS_MOST * JO_RAY_CELL_BYTES);
}

/** @brief The next 8 lines of the shape */
static void                             jo_ray_write_band(void)
{
    const jo_ray_shape                  *shape;
    const jo_ray_band                   *band;
    const jo_ray_band_rays              *rays;
    unsigned short                      *map;
    const char                          *cells;
    int                                 number;
    int                                 i;

    number = __jo_ray->next_part;
    shape = __jo_ray->shapes[__jo_ray->current];
    jo_lz_decompress((const unsigned char *)(shape + 1) + shape->places[number], (unsigned char *)__jo_ray->buffer);
    band = (const jo_ray_band *)__jo_ray->buffer;
    rays = (const jo_ray_band_rays *)(band + 1);
    cells = (const char *)rays;
    if (number >= JO_RAY_SHAPE_FIRST_BAND)
    {
        cells = (const char *)(rays + 1);
        for (JO_ZERO(i); i < JO_RAY_BAND_LINES; ++i)
            jo_ray_write_line(rays, i, number * JO_RAY_BAND_LINES + i, shape->shift);
    }
    if (band->cells)
        jo_dma_copy(cells, jo_ray_slot_cells() + band->first_cell * JO_RAY_CELL_BYTES, band->cells * JO_RAY_CELL_BYTES);
    map = (unsigned short *)__jo_ray->vram[JO_RAY_VRAM_MAP] + number * JO_RAY_MAP_SIZE;
    for (JO_ZERO(i); i < JO_RAY_VIEW_CELLS; ++i)
        map[i] = jo_vdp2_map_entry(jo_ray_slot_cells() + band->map[i] * JO_RAY_CELL_BYTES, __jo_ray->palettes[__jo_ray->slot].id);
    if (++__jo_ray->next_part == JO_RAY_SHAPE_BANDS)
        __jo_ray->state = JO_RAY_READY;
}

static void                             jo_ray_show_shape(void)
{
    __jo_ray->slot = 1 - __jo_ray->slot;
    jo_palette_set_colors(&__jo_ray->palettes[__jo_ray->slot], 1, __jo_ray->shapes[__jo_ray->current]->colors, JO_PALETTE_MAX_COLORS);
    __jo_ray->state = JO_RAY_READ_BANDS;
}

/** @brief The places of the shapes in the VRAM, NBG1 */
static bool                             jo_ray_make_slots(void)
{
    const unsigned short                *pages[4];
    unsigned short                      *map;
    char                                *cells;
    int                                 i;

    cells = (char *)jo_vdp2_malloc(JO_VDP2_RAM_CELL_NBG2, JO_RAY_SLOTS * JO_RAY_CELLS_MOST * JO_RAY_CELL_BYTES);
    map = (unsigned short *)jo_vdp2_malloc(JO_VDP2_RAM_MAP_NBG2, JO_RAY_MAP_SIZE * JO_RAY_MAP_SIZE * sizeof(*map));
    __jo_ray->vram[JO_RAY_VRAM_CELLS] = cells;
    __jo_ray->vram[JO_RAY_VRAM_MAP] = map;
    if (cells == JO_NULL || map == JO_NULL)
        return (false);
    // (the first cell of each slot is empty)
    for (JO_ZERO(i); i < JO_RAY_SLOTS; ++i)
        jo_memset(cells + i * JO_RAY_CELLS_MOST * JO_RAY_CELL_BYTES, 0, JO_RAY_CELL_BYTES);
    for (JO_ZERO(i); i < JO_RAY_MAP_SIZE * JO_RAY_MAP_SIZE; ++i)
        map[i] = jo_vdp2_map_entry(cells, __jo_ray->palettes[0].id);
    for (JO_ZERO(i); i < JO_COUNT_OF(pages); ++i)
        pages[i] = map;
    jo_vdp2_set_screen_cells(JO_NBG1_SCREEN, cells, pages, false, __jo_ray->palettes[0].id);
    return (true);
}

/** @brief The shapes stay in the RAM: a change does not read the CD */
static bool                             jo_ray_read_shapes(void)
{
    jo_ray_shape                        *shape;
    int                                 i;

    for (JO_ZERO(i); i < __jo_ray->file->count; ++i)
    {
        jo_malloc_set_slow_memory_first(true);
        shape = (jo_ray_shape *)jo_malloc(__jo_ray->file->entries[i].size);
        jo_malloc_set_slow_memory_first(false);
        __jo_ray->shapes[i] = shape;
        if (shape == JO_NULL || !jo_fs_read_exact(&__jo_ray->cd, shape, __jo_ray->file->entries[i].size))
            return (false);
    }
    return (true);
}

static bool                             jo_ray_load_shapes(void)
{
    jo_vdp2_rotation_screen             screen;
    void                                *floor;
    bool                                done;
    int                                 i;

    floor = jo_malloc(JO_RAY_TEXTURE_WIDTH * JO_RAY_TEXTURE_LINES);
    if (floor == JO_NULL)
        return (false);
    done = jo_fs_read_exact(&__jo_ray->cd, &__jo_ray->axes, sizeof(__jo_ray->axes)) &&
           jo_fs_read_exact(&__jo_ray->cd, floor, JO_RAY_TEXTURE_WIDTH * JO_RAY_TEXTURE_LINES);
    if (done)
        jo_dma_copy(floor, __jo_ray->vram[JO_RAY_BANK_FLOOR], JO_RAY_TEXTURE_WIDTH * JO_RAY_TEXTURE_LINES);
    jo_free(floor);
    __jo_ray->buffer = jo_malloc(sizeof(jo_ray_band) + sizeof(jo_ray_band_rays) + JO_RAY_VIEW_CELLS * JO_RAY_CELL_BYTES);
    if (!done || __jo_ray->buffer == JO_NULL)
        return (false);
    if (!jo_ray_create_palettes(JO_RAY_SLOTS + 1))
        return (false);
    jo_palette_set_colors(&__jo_ray->palettes[JO_RAY_SLOTS], 1, __jo_ray->file->floor_colors, JO_PALETTE_MAX_COLORS);
    for (JO_ZERO(i); i < JO_RAY_VIEW_LINES; ++i)
        ((volatile unsigned int *)__jo_ray->rays)[i] = __jo_ray->file->around[i];
    for (; i < (JO_RAY_SHAPE_BANDS * JO_RAY_BAND_LINES + 2) * JO_RAY_TABLE_WIDTH + JO_RAY_ASIDE_MOST; ++i)
        ((volatile unsigned int *)__jo_ray->rays)[i] = JO_VDP2_NO_LONG_DEPTH;
    if (!jo_ray_make_slots() || !jo_ray_read_shapes())
        return (false);
    jo_memset(&screen, 0, sizeof(screen));
    screen.texture_a = screen.texture_b = __jo_ray->vram[JO_RAY_BANK_FLOOR];
    screen.palette_id = __jo_ray->palettes[JO_RAY_SLOTS].id;
    screen.depths = (const unsigned short *)__jo_ray->rays;
    screen.long_depths = screen.depths_in_2_banks = true;
    screen.split = JO_VDP2_ROTATION_B_IN_WINDOW_0;
    if (!jo_vdp2_enable_rotation_screen(&screen))
        return (false);
    // (the sky of the shape: hidden with it)
    jo_vdp2_enable_window(JO_NBG1_SCREEN, JO_VDP2_WINDOW_0, JO_VDP2_WINDOW_SHOW_INSIDE);
    jo_set_displayed_screens(JO_SPRITE_SCREEN | JO_NBG0_SCREEN | JO_NBG1_SCREEN | JO_RBG0_SCREEN);
    return (true);
}

static void                             jo_ray_draw_shape(const jo_ray_tracing_view * const view)
{
    const jo_ray_axes                   *axes;
    jo_vdp2_rotation_parameter          around;
    jo_vdp2_rotation_parameter          inside;
    jo_vector_fixed                     column;
    jo_vector_fixed                     row;
    jo_fixed                            sine;
    jo_fixed                            cosine;
    jo_fixed                            line;
    jo_fixed                            forward;
    jo_fixed                            point;
    int                                 pixels;

    axes = &__jo_ray->axes;
    jo_sincos_angle(view->yaw, &sine, &cosine);
    jo_vdp2_rotation_init(&around, JO_RAY_MIDDLE_X, JO_RAY_SHAPE_MIDDLE_Y, JO_RAY_FOCAL);
    pixels = JO_CLAMP(jo_fixed2int(view->aside), -JO_RAY_ASIDE_MOST, JO_RAY_ASIDE_MOST);
    line = axes->aside_line * pixels;
    forward = -axes->right * pixels / JO_RAY_FOCAL;
    column.x = jo_fixed_mult(cosine, axes->right);
    column.y = jo_fixed_mult(sine, axes->down) + jo_fixed_mult(cosine, line);
    column.z = jo_fixed_mult(sine, axes->forward) + jo_fixed_mult(cosine, forward);
    row.x = -jo_fixed_mult(sine, axes->right);
    row.y = jo_fixed_mult(cosine, axes->down) - jo_fixed_mult(sine, line);
    row.z = jo_fixed_mult(cosine, axes->forward) - jo_fixed_mult(sine, forward);
    point = axes->aside_point * pixels;
    jo_vdp2_rotation_set_axes(&around, &column, &row, view->x + jo_fixed_mult(sine, axes->point) + jo_fixed_mult(cosine, point),
                              view->y + jo_fixed_mult(cosine, axes->point) - jo_fixed_mult(sine, point));
    inside = around;
    jo_vdp2_rotation_set_long_depths(&around, __jo_ray->rays, 1, 0);
    jo_vdp2_rotation_set_long_depths(&inside, __jo_ray->rays + JO_RAY_ASIDE_MOST - pixels, JO_RAY_TABLE_WIDTH, JO_FIXED_1);
    // (the window and the sky in the shape: moved with it)
    jo_ray_set_window(JO_RAY_TABLE_LEFT + pixels, JO_RAY_SHAPE_FIRST_BAND * JO_RAY_BAND_LINES,
                      JO_MIN(JO_RAY_TABLE_WIDTH, JO_TV_WIDTH - JO_RAY_TABLE_LEFT - pixels), (JO_RAY_SHAPE_BANDS - JO_RAY_SHAPE_FIRST_BAND) * JO_RAY_BAND_LINES);
    jo_vdp2_move_nbg1(-pixels, 0);
    jo_vdp2_set_rotation(&around, &inside);
}

/*
** SCENES
*/

static void                             jo_ray_write_spans(const int limit)
{
    const unsigned int                  *in;
    volatile unsigned int               *out;
    int                                 spans;
    int                                 count;

    in = __jo_ray->next_spans[0];
    for (spans = __jo_ray->spans_left[0]; spans && ((const jo_ray_span *)in)->place < limit; --spans)
    {
        out = __jo_ray->rays + JO_RAY_AREA_LEFT + ((const jo_ray_span *)in)->place;
        count = ((const jo_ray_span *)in)->count;
        ++in;
        for (; count >= 4; count -= 4)
        {
            out[0] = in[0];
            out[1] = in[1];
            out[2] = in[2];
            out[3] = in[3];
            in += 4;
            out += 4;
        }
        for (; count; --count)
            *out++ = *in++;
    }
    __jo_ray->next_spans[0] = in;
    __jo_ray->spans_left[0] = spans;
}

static void                             jo_ray_write_black_spans(const int limit)
{
    const unsigned int                  *in;
    volatile unsigned int               *out;
    unsigned int                        codes;
    unsigned int                        black;
    int                                 spans;
    int                                 count;

    black = __jo_ray->scene.black;
    in = __jo_ray->next_spans[1];
    for (spans = __jo_ray->spans_left[1]; spans && ((const jo_ray_span *)in)->place < limit; --spans)
    {
        out = __jo_ray->rays + JO_RAY_AREA_LEFT + ((const jo_ray_span *)in)->place;
        count = ((const jo_ray_span *)in)->count;
        ++in;
        for (; count > 0; count -= 4)
        {
            codes = *in++;
            out[0] = (codes & JO_RAY_CODE_MASK) | black;
            if (count < 4)
                break;
            codes <<= 8;
            out[1] = (codes & JO_RAY_CODE_MASK) | black;
            codes <<= 8;
            out[2] = (codes & JO_RAY_CODE_MASK) | black;
            codes <<= 8;
            out[3] = codes | black;
            out += 4;
        }
        for (; count > 1; --count)
        {
            codes <<= 8;
            *++out = (codes & JO_RAY_CODE_MASK) | black;
        }
    }
    __jo_ray->next_spans[1] = in;
    __jo_ray->spans_left[1] = spans;
}

static  __jo_force_inline int           jo_ray_frame_lines(void)
{
    return (jo_core_get_refresh_rate() == 50 ? JO_RAY_LINES_PAL : JO_RAY_LINES_NTSC);
}

/** @brief The line of the VBLANK, 0 out of it. The read of EXTEN keeps it in VCNT, unless it is kept by a light gun: the first one then */
static int                              jo_ray_vblank_line(void)
{
    int                                 line;

    if (!(JO_VDP2_TVSTAT & JO_RAY_TVSTAT_VBLANK))
        return (0);
    if (JO_VDP2_EXTEN & JO_VDP2_EXTEN_EXLTEN)
        return (JO_TV_HEIGHT);
    line = JO_VDP2_VCNT & JO_RAY_VCNT_MASK;
    return (line > JO_RAY_LINES_PAL ? line + jo_ray_frame_lines() - JO_RAY_VCNT_END : line);
}

/** @brief Is it the start of the VBLANK? A frame that read the CD ends anywhere */
static bool                             jo_ray_is_vblank_start(void)
{
    const int                           line = jo_ray_vblank_line();

    return (line && line <= JO_RAY_LAST_START);
}

/** @brief The coefficients are read by the VDP2 for each pixel: they are written in the VBLANK only */
static void                             jo_ray_wait_vblank(void)
{
    if (jo_ray_is_vblank_start())
        return;
    while (JO_VDP2_TVSTAT & JO_RAY_TVSTAT_VBLANK)
        jo_cpu_pause();
    while (!(JO_VDP2_TVSTAT & JO_RAY_TVSTAT_VBLANK))
        jo_cpu_pause();
}

static void                             jo_ray_write_part(const jo_ray_pose * const pose)
{
    const int                           limit = __jo_ray->part == JO_RAY_POSE_PARTS - 1 ? JO_RAY_NO_LIMIT : pose->limits[__jo_ray->part];

    jo_ray_write_spans(limit);
    jo_ray_write_black_spans(limit);
    ++__jo_ray->part;
}

/** @brief The next pixels that change, until the end of the VBLANK. After the last ones, the DMA copies the next pose in the fast memory */
static void                             jo_ray_write_pose(void)
{
    const jo_ray_pose                   *pose;
    int                                 most;
    int                                 last;
    int                                 line;
    int                                 before;
    int                                 lines;

    jo_dma_wait();
    jo_ray_wait_vblank();
    pose = (const jo_ray_pose *)__jo_ray->pose_ready[__jo_ray->ready];
    if (!__jo_ray->part)
    {
        __jo_ray->next_spans[0] = (const unsigned int *)(pose + 1);
        __jo_ray->next_spans[1] = __jo_ray->next_spans[0] + pose->black_start;
        __jo_ray->spans_left[0] = pose->spans;
        __jo_ray->spans_left[1] = pose->black_spans;
        JO_ZERO(__jo_ray->images);
    }
    // (the same number of pixels in each image, less when there is no time: the other CPU and its DMA slow this one)
    ++__jo_ray->images;
    most = JO_MIN(__jo_ray->images * (JO_RAY_POSE_PARTS / __jo_ray->parts), JO_RAY_POSE_PARTS);
    last = jo_ray_frame_lines() - JO_RAY_LINES_KEPT;
    line = jo_ray_vblank_line();
    JO_ZERO(lines);
    do
    {
        jo_ray_write_part(pose);
        before = line;
        line = jo_ray_vblank_line();
        lines = JO_MAX(lines, line - before);
    } while (__jo_ray->part < most && line && line + lines <= last);
    if (__jo_ray->part < JO_RAY_POSE_PARTS)
        return;
    JO_ZERO(__jo_ray->part);
    if (++__jo_ray->next_pose == __jo_ray->scene.poses)
        JO_ZERO(__jo_ray->next_pose);
    __jo_ray->ready = (__jo_ray->ready + 1) % JO_RAY_POSE_BUFFERS;
    jo_dma_copy_async(__jo_ray->poses[__jo_ray->next_pose], __jo_ray->pose_ready[__jo_ray->ready], (unsigned int)__jo_ray->scene.pose_sizes[__jo_ray->next_pose]);
}

/** @brief Is the pose after the next one in the memory? (it is copied at the end of the next one) */
static  __jo_force_inline bool          jo_ray_is_next_pose_read(void)
{
    return (__jo_ray->state == JO_RAY_READY || __jo_ray->next_pose + 1 < __jo_ray->next_part);
}

static void                             jo_ray_move_scene(void)
{
    int                                 frames;

    if (!__jo_ray->moving)
        return;
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    jo_core_wait_for_slave();
#endif
    // (after a pose that waited for the VBLANK, the next one waits for it too, and the main CPU for both: a frame without pose stops it)
    __jo_ray->late = !__jo_ray->late && __jo_ray->state == JO_RAY_READY && !jo_ray_is_vblank_start();
    if (__jo_ray->late)
        return;
    ++__jo_ray->wait;
    if (!__jo_ray->part)
    {
        // (the parts of a pose follow each other)
        frames = JO_MAX(__jo_ray->scene.pose_frames, __jo_ray->parts);
        if (!__jo_ray->speed || __jo_ray->wait < JO_MAX(frames, __jo_ray->speed) || !jo_ray_is_next_pose_read())
            return;
        JO_ZERO(__jo_ray->wait);
    }
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    jo_core_exec_on_slave(jo_ray_write_pose);
#else
    jo_ray_write_pose();
#endif
}

static void                             jo_ray_free_poses(void)
{
    int                                 i;

#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    jo_core_wait_for_slave();
#endif
    for (JO_ZERO(i); i < JO_RAY_POSES_MOST; ++i)
        if (__jo_ray->poses[i] != JO_NULL)
        {
            jo_free(__jo_ray->poses[i]);
            __jo_ray->poses[i] = JO_NULL;
        }
    JO_ZERO(__jo_ray->scene.poses);
    __jo_ray->moving = false;
}

/** @brief The next 8 lines of the first pose */
static bool                             jo_ray_read_band(void)
{
    const unsigned int                  *in;
    volatile unsigned int               *out;
    unsigned char                       *packed;
    int                                 i;

    packed = (unsigned char *)__jo_ray->buffer + JO_RAY_BAND_LINES * JO_RAY_AREA_WIDTH * sizeof(unsigned int);
    if (!jo_fs_read_exact(&__jo_ray->cd, packed, (unsigned int)__jo_ray->scene.band_sizes[__jo_ray->next_part]))
        return (false);
    jo_lz_decompress(packed, (unsigned char *)__jo_ray->buffer);
    in = (const unsigned int *)__jo_ray->buffer;
    out = __jo_ray->rays + JO_RAY_AREA_LEFT + __jo_ray->next_part * JO_RAY_BAND_LINES * JO_RAY_AREA_WIDTH;
    for (JO_ZERO(i); i < JO_RAY_BAND_LINES * JO_RAY_AREA_WIDTH; ++i)
        *out++ = *in++;
    return (true);
}

static bool                             jo_ray_read_pose(void)
{
    void                                *pose;
    unsigned int                        size;

    size = (unsigned int)__jo_ray->scene.pose_sizes[__jo_ray->next_part];
    // (the fast memory is left for the game)
    jo_malloc_set_slow_memory_first(true);
    pose = jo_malloc(size);
    jo_malloc_set_slow_memory_first(false);
    __jo_ray->poses[__jo_ray->next_part] = (const jo_ray_pose *)pose;
    return (pose != JO_NULL && jo_fs_read_exact(&__jo_ray->cd, pose, size));
}

static bool                             jo_ray_open_scene(void)
{
    jo_ray_free_poses();
    return (jo_ray_open() && jo_fs_seek_forward(&__jo_ray->cd, __jo_ray->file->entries[__jo_ray->current].place) &&
            jo_fs_read_exact(&__jo_ray->cd, &__jo_ray->scene, sizeof(__jo_ray->scene)));
}

/** @brief The first pose in the fast memory, in how many parts it is written */
static void                             jo_ray_start_scene(void)
{
    int                                 pixels;

    if (__jo_ray->moving || !__jo_ray->scene.poses)
        return;
    pixels = jo_core_get_refresh_rate() == 50 ? JO_RAY_PIXELS_PAL : JO_RAY_PIXELS_NTSC;
    __jo_ray->parts = 1;
    while (__jo_ray->parts < JO_RAY_POSE_PARTS && __jo_ray->scene.pose_pixels > pixels * __jo_ray->parts)
        __jo_ray->parts *= 2;
    JO_ZERO(__jo_ray->part);
    JO_ZERO(__jo_ray->next_pose);
    JO_ZERO(__jo_ray->wait);
    JO_ZERO(__jo_ray->ready);
    jo_dma_copy(__jo_ray->poses[0], __jo_ray->pose_ready[0], (unsigned int)__jo_ray->scene.pose_sizes[0]);
    __jo_ray->moving = true;
}

/** @brief Is the end of the reading shorter than the poses to show? The scene moves before all of them are read */
static bool                             jo_ray_can_start(void)
{
    const int                           time = (int)(jo_core_get_vblank_count() - __jo_ray->read_start);
    const int                           poses = __jo_ray->scene.poses;
    const int                           read = __jo_ray->next_part;

    return (read > 1 && (poses - read) * time <= read * poses * __jo_ray->scene.pose_frames);
}

/** @brief A part of the scene per frame: the floor moves during the loading */
static void                             jo_ray_load_part(void)
{
    bool                                done;
    int                                 parts;

    if (__jo_ray->state == JO_RAY_OPEN)
    {
        done = jo_ray_open_scene();
        parts = 1;
    }
    else if (__jo_ray->state == JO_RAY_READ_BANDS)
    {
        done = jo_ray_read_band();
        parts = JO_RAY_SCENE_BANDS;
    }
    else
    {
        if (!__jo_ray->next_part)
            __jo_ray->read_start = jo_core_get_vblank_count();
        done = __jo_ray->next_part >= __jo_ray->scene.poses || jo_ray_read_pose();
        parts = __jo_ray->scene.poses;
    }
    if (!done)
    {
#ifdef JO_DEBUG
        jo_core_error("%s: not read, or not enough memory", __jo_ray->filename);
#endif
        // (the picture stays, without its moves)
        jo_ray_free_poses();
        __jo_ray->state = JO_RAY_READ_POSES;
        JO_ZERO(parts);
    }
    if (++__jo_ray->next_part < parts)
    {
        if (__jo_ray->state == JO_RAY_READ_POSES && jo_ray_can_start())
            jo_ray_start_scene();
        return;
    }
    JO_ZERO(__jo_ray->next_part);
    ++__jo_ray->state;
    if (__jo_ray->state != JO_RAY_READY)
        return;
    jo_ray_close();
    jo_ray_start_scene();
}

/** @brief The floor in its matters: the same cells, a palette per page. The last page: only black */
static bool                             jo_ray_make_planes(const char * const cells, unsigned short ** const map, const unsigned short * planes[JO_VDP2_ROTATION_PLANES])
{
    unsigned short                      *pages;
    const char                          *cell;
    int                                 k;
    int                                 i;

    pages = (unsigned short *)jo_vdp2_malloc(JO_VDP2_RAM_USER, (JO_RAY_MATTERS + 1) * JO_RAY_PAGE_BYTES);
    __jo_ray->vram[JO_RAY_VRAM_MAP] = pages;
    if (pages == JO_NULL)
        return (false);
    // (a page is aligned on its size)
    pages = (unsigned short *)(((unsigned int)pages + JO_RAY_PAGE_BYTES - 1) & ~(unsigned int)(JO_RAY_PAGE_BYTES - 1));
    for (JO_ZERO(k); k < JO_RAY_MATTERS; ++k)
        for (JO_ZERO(i); i < JO_RAY_PAGE_ENTRIES; ++i)
        {
            cell = cells + ((i / JO_RAY_PAGE_CELLS % JO_RAY_FLOOR_CELLS) * JO_RAY_FLOOR_CELLS + i % JO_RAY_FLOOR_CELLS) * JO_RAY_CELL_BYTES;
            if (k == JO_RAY_PALETTES)
                cell = cells + JO_RAY_FLOOR_CELLS * JO_RAY_FLOOR_CELLS * JO_RAY_CELL_BYTES;
            pages[k * JO_RAY_PAGE_ENTRIES + i] = jo_vdp2_map_entry(cell, __jo_ray->palettes[k % JO_RAY_PALETTES].id);
        }
    for (JO_ZERO(i); i < JO_VDP2_ROTATION_PLANES; ++i)
    {
        k = i / JO_RAY_PLANE_ROWS + (i & 1) * JO_RAY_PLANE_ROWS;
        planes[i] = pages + JO_MIN(k, JO_RAY_PALETTES) * JO_RAY_PAGE_ENTRIES;
    }
    *map = pages;
    return (true);
}

/** @brief The colors of a matter. One per frame: the ones that wait for the VBLANK are limited, the first one is enough for the floor around */
static void                             jo_ray_set_palette(void)
{
    int                                 i;

    i = __jo_ray->next_palette++;
    jo_palette_set_colors(&__jo_ray->palettes[i], 1, __jo_ray->colors + i * (JO_PALETTE_MAX_COLORS + 1), JO_PALETTE_MAX_COLORS);
    if (__jo_ray->next_palette < JO_RAY_PALETTES)
        return;
    jo_free(__jo_ray->colors);
    __jo_ray->colors = JO_NULL;
}

static bool                             jo_ray_load_scenes(void)
{
    const unsigned short                *planes[JO_VDP2_ROTATION_PLANES];
    jo_vdp2_rotation_screen             screen;
    unsigned short                      *map;
    char                                *cells;
    unsigned int                        size;
    int                                 i;

    cells = (char *)__jo_ray->vram[JO_RAY_BANK_FLOOR];
    size = JO_RAY_FLOOR_CELLS * JO_RAY_FLOOR_CELLS * JO_RAY_CELL_BYTES;
    __jo_ray->buffer = jo_malloc(size);
    // (aligned on a line of the cache)
    __jo_ray->pose_memory = jo_malloc_aligned(JO_RAY_POSE_BUFFERS * __jo_ray->file->pose_bytes + sizeof(int), JO_SH2_CACHE_LINE_SIZE);
    __jo_ray->colors = (jo_color *)jo_malloc(JO_RAY_PALETTES * JO_RAY_PALETTE_BYTES);
    if (__jo_ray->buffer == JO_NULL || __jo_ray->pose_memory == JO_NULL || __jo_ray->colors == JO_NULL || !jo_ray_create_palettes(JO_RAY_PALETTES))
        return (false);
    for (JO_ZERO(i); i < JO_RAY_POSE_BUFFERS; ++i)
        __jo_ray->pose_ready[i] = (unsigned int *)((unsigned int)__jo_ray->pose_memory + (unsigned int)i * __jo_ray->file->pose_bytes);
    if (!jo_fs_read_exact(&__jo_ray->cd, __jo_ray->colors, JO_RAY_PALETTES * JO_RAY_PALETTE_BYTES) || !jo_fs_read_exact(&__jo_ray->cd, __jo_ray->buffer, size))
        return (false);
    jo_ray_set_palette();
    jo_ray_close();
    jo_dma_copy(__jo_ray->buffer, cells, size);
    // (then: a band, and the same one compressed)
    jo_free(__jo_ray->buffer);
    __jo_ray->buffer = jo_malloc(2 * JO_RAY_BAND_LINES * JO_RAY_AREA_WIDTH * sizeof(unsigned int) + JO_RAY_PACK_MARGIN);
    if (__jo_ray->buffer == JO_NULL)
        return (false);
    for (JO_ZERO(i); i < JO_RAY_CELL_BYTES / 2; ++i)
        ((volatile unsigned short *)(cells + size))[i] = 0xFFFF;
    for (JO_ZERO(i); i < JO_RAY_VIEW_LINES; ++i)
        ((volatile unsigned int *)__jo_ray->rays)[JO_RAY_AROUND + i] = __jo_ray->file->around[i];
    for (JO_ZERO(i); i < JO_RAY_AREA_WIDTH * JO_RAY_SCENE_BANDS * JO_RAY_BAND_LINES; ++i)
        ((volatile unsigned int *)__jo_ray->rays)[JO_RAY_AREA_LEFT + i] = JO_VDP2_NO_LONG_DEPTH;
    if (!jo_ray_make_planes(cells, &map, planes))
        return (false);
    jo_memset(&screen, 0, sizeof(screen));
    screen.texture_a = cells;
    screen.map = map;
    screen.map_pages = 1;
    screen.depths = (const unsigned short *)__jo_ray->rays;
    screen.long_depths = screen.depths_in_2_banks = true;
    screen.split = JO_VDP2_ROTATION_B_IN_WINDOW_0;
    if (!jo_vdp2_enable_rotation_screen(&screen))
        return (false);
    jo_vdp2_set_rotation_planes(1, planes);
    // (no memory and no access left for the other screens)
    jo_set_displayed_screens(JO_SPRITE_SCREEN | JO_RBG0_SCREEN);
    return (true);
}

static void                             jo_ray_draw_scene(const jo_ray_tracing_view * const view)
{
    jo_vdp2_rotation_parameter          around;
    jo_vdp2_rotation_parameter          inside;
    jo_vector_fixed                     column;
    jo_vector_fixed                     row;
    jo_fixed                            sine;
    jo_fixed                            cosine;

    jo_sincos_angle(JO_RAY_PITCH, &sine, &cosine);
    column.x = JO_INT_TO_FIXED(JO_RAY_SCALE);
    column.y = column.z = row.x = 0;
    row.y = -JO_RAY_SCALE * sine;
    row.z = JO_RAY_SCALE * cosine;
    jo_vdp2_rotation_init(&around, JO_RAY_MIDDLE_X, JO_RAY_SCENE_MIDDLE_Y, JO_RAY_FOCAL);
    jo_vdp2_rotation_set_axes(&around, &column, &row, view->x, view->y + JO_RAY_EYE_LINE);
    jo_vdp2_rotation_set_long_depths(&around, __jo_ray->rays + JO_RAY_AROUND, 1, 0);
    column.x = row.y = 0;
    column.z = JO_RAY_WAY_COLUMN * (JO_FIXED_1 / JO_RAY_WAY_FOCAL);
    row.z = JO_RAY_WAY_LINE * (JO_FIXED_1 / JO_RAY_WAY_FOCAL);
    jo_vdp2_rotation_init(&inside, 0, 0, JO_RAY_WAY_FOCAL);
    jo_vdp2_rotation_set_axes(&inside, &column, &row, view->x, view->y);
    jo_vdp2_rotation_set_long_depths(&inside, __jo_ray->rays, JO_RAY_AREA_WIDTH, JO_FIXED_1);
    jo_ray_set_window(JO_RAY_AREA_LEFT, 0, JO_RAY_AREA_WIDTH, JO_RAY_SCENE_BANDS * JO_RAY_BAND_LINES);
    jo_vdp2_set_rotation(&around, &inside);
}

/*
** ALL TOGETHER
*/

/** @brief Another picture is asked, in this file or in another one */
static  __jo_force_inline bool          jo_ray_is_leaving(void)
{
    return (__jo_ray->waiting >= 0 || __jo_ray_next_file[0]);
}

/** @brief The screens of the picture. The filter B: the A is the one of the flashes and of the fades of the game */
static void                             jo_ray_set_mist(const int mist)
{
    if (mist)
        jo_set_screen_color_filter_b(JO_RAY_MIST_SCREENS, (short)mist, (short)mist, (short)mist);
    else if (__jo_ray->mist)
        jo_disable_screen_color_filter(JO_RAY_MIST_SCREENS);
    __jo_ray->mist = mist;
}

/** @brief The picture is hidden while its memory changes: only the floor is seen */
static void                             jo_ray_move_transition(void)
{
    int                                 ticks;
    int                                 step;
    bool                                shown;

    ticks = JO_MIN(jo_core_get_frame_ticks(), JO_RAY_TRANSITION_TICKS_MOST);
    shown = __jo_ray->state >= JO_RAY_READ_POSES && !jo_ray_is_leaving();
    step = shown ? ticks * JO_RAY_OPEN_LINES : -ticks * JO_RAY_OPEN_LINES;
    __jo_ray->shown_lines = JO_CLAMP(__jo_ray->shown_lines + step, 0, JO_RAY_SCENE_BANDS * JO_RAY_BAND_LINES);
    step = __jo_ray_next_file[0] ? ticks * JO_RAY_MIST_STEP : -ticks * JO_RAY_MIST_STEP;
    step = JO_CLAMP(__jo_ray->mist + step, 0, JO_RAY_MIST_MOST);
    if (__jo_ray->shown_lines || (__jo_ray_next_file[0] && step < JO_RAY_MIST_MOST))
        JO_ZERO(__jo_ray->hidden_frames);
    else
        ++__jo_ray->hidden_frames;
    jo_ray_set_mist(step);
}

void                                    jo_ray_tracing_show(const int index)
{
    int                                 count;

    if (__jo_ray == JO_NULL)
        return;
    count = __jo_ray->file->count;
    __jo_ray->waiting = index < 0 ? count - 1 : index >= count ? 0 : index;
}

/** @brief The next part of the picture, or the next picture */
static void                             jo_ray_continue(void)
{
    if (__jo_ray->colors != JO_NULL)
    {
        jo_ray_set_palette();
        return;
    }
    // (asked during the reading of the poses: the rest of them is not read)
    if (__jo_ray->state >= JO_RAY_READ_POSES && jo_ray_is_leaving())
    {
        if (__jo_ray->hidden_frames < JO_RAY_HIDDEN_FRAMES || __jo_ray_next_file[0])
            return;
        __jo_ray->current = __jo_ray->waiting;
        __jo_ray->waiting = -1;
        JO_ZERO(__jo_ray->next_part);
        __jo_ray->state = JO_RAY_OPEN;
    }
    if (__jo_ray->state == JO_RAY_READY)
        return;
    if (__jo_ray->file->kind == JO_RAY_SCENES)
        jo_ray_load_part();
    else if (__jo_ray->state == JO_RAY_OPEN)
        jo_ray_show_shape();
    else
        jo_ray_write_band();
}

/** @brief The other file, when nothing of this one is seen
 *  @return true if a file was read
 */
static bool                             jo_ray_change_file(void)
{
    char                                filename[JO_FS_MAX_FILENAME_LENGTH + 1];

    if (!__jo_ray_next_file[0] || (__jo_ray != JO_NULL && __jo_ray->hidden_frames < JO_RAY_HIDDEN_FRAMES))
        return (false);
    jo_snprintf(filename, sizeof(filename), "%s", __jo_ray_next_file);
    if (jo_ray_tracing_load(filename))
        jo_ray_tracing_show(__jo_ray_next_index);
    return (true);
}

static void                             jo_ray_draw_floor(const jo_ray_tracing_view * const view)
{
    if (__jo_ray->file->kind == JO_RAY_SCENES)
        jo_ray_draw_scene(view);
    else
        jo_ray_draw_shape(view);
}

void                                    jo_ray_tracing_draw(const jo_ray_tracing_view * const view)
{
    const bool                          changed = jo_ray_change_file();

    if (__jo_ray == JO_NULL)
        return;
    jo_ray_move_scene();
    jo_ray_move_transition();
    jo_ray_draw_floor(view);
    // (its first colors wait for the VBLANK, there is no place for more of them)
    if (!changed)
        jo_ray_continue();
}

void                                    jo_ray_tracing_change(const char * const filename, const int index)
{
    jo_snprintf(__jo_ray_next_file, sizeof(__jo_ray_next_file), "%s", filename);
    __jo_ray_next_index = index;
}

/** @brief What is behind everything: the sky without its reflections */
static void                             jo_ray_show_sky(void)
{
    static jo_color                     colors[JO_TV_HEIGHT];
    int                                 i;

    for (JO_ZERO(i); i < JO_TV_HEIGHT; ++i)
        colors[i] = __jo_ray->file->sky[JO_MIN(i, JO_RAY_VIEW_LINES - 1)];
    jo_set_background_line_colors(colors);
}

static bool                             jo_ray_read_file(const char * const filename)
{
    int                                 i;

    jo_snprintf(__jo_ray->filename, sizeof(__jo_ray->filename), "%s", filename);
    __jo_ray->file = (jo_ray_file *)jo_malloc(sizeof(*__jo_ray->file));
    if (__jo_ray->file == JO_NULL || !jo_ray_open())
        return (false);
    if (!jo_fs_read_exact(&__jo_ray->cd, __jo_ray->file, sizeof(*__jo_ray->file)) || __jo_ray->file->magic != JO_RAY_MAGIC)
        return (false);
    for (JO_ZERO(i); i < JO_RAY_BANKS; ++i)
        if ((__jo_ray->vram[i] = jo_vdp2_malloc_bank(i)) == JO_NULL)
            return (false);
    __jo_ray->rays = (unsigned int *)__jo_ray->vram[JO_RAY_BANK_RAYS];
    __jo_ray->state = JO_RAY_READY;
    __jo_ray->speed = 1;
    __jo_ray->hidden_frames = JO_RAY_HIDDEN_FRAMES;
    jo_ray_set_mist(JO_RAY_MIST_MOST);
    jo_ray_show_sky();
    if (!jo_vdp2_set_depth_colors(__jo_ray->file->light_colors))
        return (false);
    return (__jo_ray->file->kind == JO_RAY_SCENES ? jo_ray_load_scenes() : jo_ray_load_shapes());
}

bool                                    jo_ray_tracing_load(const char * const filename)
{
    static const jo_ray_tracing_view    start = {0};

    JO_ZERO(__jo_ray_next_file[0]);
    jo_ray_tracing_free();
    __jo_ray = (jo_ray_data *)jo_malloc(sizeof(*__jo_ray));
    if (__jo_ray == JO_NULL)
        return (false);
    jo_memset(__jo_ray, 0, sizeof(*__jo_ray));
    if (!jo_ray_read_file(filename))
    {
        jo_ray_tracing_free();
        return (false);
    }
    jo_ray_close();
    jo_ray_draw_floor(&start);
    return (true);
}

void                                    jo_ray_tracing_free(void)
{
    int                                 i;

    if (__jo_ray == JO_NULL)
        return;
    jo_vdp2_disable_rotation_screen();
    jo_ray_set_mist(0);
    jo_vdp2_disable_window(JO_NBG1_SCREEN);
    // (without the sky of the shapes: its cells are freed)
    jo_set_displayed_screens(JO_SPRITE_SCREEN | JO_NBG0_SCREEN);
    jo_ray_free_poses();
    jo_dma_wait();
    jo_ray_close();
    jo_ray_free_palettes();
    for (JO_ZERO(i); i < JO_RAY_TRACING_MOST; ++i)
        if (__jo_ray->shapes[i] != JO_NULL)
            jo_free(__jo_ray->shapes[i]);
    for (JO_ZERO(i); i < JO_RAY_VRAM_COUNT; ++i)
        if (__jo_ray->vram[i] != JO_NULL)
            jo_vdp2_free(__jo_ray->vram[i]);
    if (__jo_ray->colors != JO_NULL)
        jo_free(__jo_ray->colors);
    if (__jo_ray->pose_memory != JO_NULL)
        jo_free(__jo_ray->pose_memory);
    if (__jo_ray->buffer != JO_NULL)
        jo_free(__jo_ray->buffer);
    if (__jo_ray->file != JO_NULL)
        jo_free(__jo_ray->file);
    jo_free(__jo_ray);
    __jo_ray = JO_NULL;
}

int                                     jo_ray_tracing_get_count(void)
{
    return (__jo_ray == JO_NULL ? 0 : __jo_ray->file->count);
}

const char                              *jo_ray_tracing_get_name(const int index)
{
    return (index < 0 || index >= jo_ray_tracing_get_count() ? "" : __jo_ray->file->entries[index].name);
}

int                                     jo_ray_tracing_get_current(void)
{
    if (__jo_ray == JO_NULL)
        return (0);
    return (__jo_ray->waiting >= 0 ? __jo_ray->waiting : __jo_ray->current);
}

bool                                    jo_ray_tracing_is_ready(void)
{
    return (__jo_ray != JO_NULL && __jo_ray->state == JO_RAY_READY && !jo_ray_is_leaving());
}

void                                    jo_ray_tracing_set_pose_frames(const int frames)
{
    if (__jo_ray != JO_NULL)
        __jo_ray->speed = JO_MAX(frames, 0);
}

/** @brief What the metal reflects, but the floor: the sky, the light, the other things */
static void                             jo_ray_set_metal_colors(const jo_color color)
{
    static jo_color                     colors[JO_VDP2_DEPTH_COLORS];
    jo_color                            old;
    int                                 i;

    for (JO_ZERO(i); i < JO_VDP2_DEPTH_COLORS - __jo_ray->file->metal_colors; ++i)
        colors[i] = __jo_ray->file->light_colors[i];
    for (; i < JO_VDP2_DEPTH_COLORS; ++i)
    {
        old = __jo_ray->file->light_colors[i];
        colors[i] = JO_COLOR_SATURN_RGB(JO_RAY_METAL_CHANNEL(R, old, color), JO_RAY_METAL_CHANNEL(G, old, color), JO_RAY_METAL_CHANNEL(B, old, color));
    }
    jo_vdp2_set_depth_colors(colors);
}

void                                    jo_ray_tracing_set_metal(const jo_color color)
{
    static jo_color                     colors[JO_PALETTE_MAX_COLORS];
    jo_color                            pixel;
    int                                 light;
    int                                 k;
    int                                 i;

    // (hidden: the colors of the file may still wait for the VBLANK)
    if (__jo_ray == JO_NULL || __jo_ray->file->kind != JO_RAY_SCENES || !__jo_ray->shown_lines)
        return;
    light = 256;
    for (k = JO_RAY_GOLD; k <= JO_RAY_DARK_GOLD; ++k)
    {
        for (JO_ZERO(i); i < JO_PALETTE_MAX_COLORS; ++i)
        {
            pixel = __jo_ray->file->floor_colors[i];
            colors[i] = JO_COLOR_SATURN_RGB((pixel & 31) * (color & 31) / 31 * light >> 8, (pixel >> 5 & 31) * (color >> 5 & 31) / 31 * light >> 8,
                                            (pixel >> 10 & 31) * (color >> 10 & 31) / 31 * light >> 8);
        }
        jo_palette_set_colors(&__jo_ray->palettes[k], 1, colors, JO_PALETTE_MAX_COLORS);
        light = JO_RAY_DARK_GOLD_LIGHT;
    }
    jo_ray_set_metal_colors(color);
}

/*
** THE CAMERA
*/

void                                    jo_ray_tracing_move(jo_ray_tracing_view * const view, const jo_fixed right, const jo_fixed forward, const int turn)
{
    jo_fixed                            sine;
    jo_fixed                            cosine;
    jo_fixed                            speed;
    jo_fixed                            left;
    jo_fixed                            width;
    bool                                shapes;
    int                                 ticks;
    int                                 i;

    ticks = jo_core_get_frame_ticks();
    shapes = __jo_ray != JO_NULL && __jo_ray->file->kind == JO_RAY_SHAPES;
    // (the floor of the scenes: farther, it is in another matter)
    width = JO_INT_TO_FIXED(shapes ? JO_RAY_TEXTURE_WIDTH : JO_RAY_PERIOD);
    // (the camera of the scenes does not turn)
    if (shapes)
        view->yaw = (jo_angle)(view->yaw + ticks * turn);
    else
        JO_ZERO(view->yaw);
    jo_sincos_angle(view->yaw, &sine, &cosine);
    for (JO_ZERO(i); i < ticks; ++i)
    {
        view->speed_x += jo_fixed_mult(right, cosine) + jo_fixed_mult(forward, sine) - (view->speed_x >> JO_RAY_SPEED_LOST_SHIFT);
        view->speed_y += jo_fixed_mult(forward, cosine) - jo_fixed_mult(right, sine) - (view->speed_y >> JO_RAY_SPEED_LOST_SHIFT);
        JO_ZERO(speed);
        if (shapes)
        {
            // (to the right or to the left: on the screen, then the camera follows)
            speed = jo_fixed_mult(view->speed_x, cosine) - jo_fixed_mult(view->speed_y, sine);
            view->aside += jo_fixed_mult(speed, JO_RAY_ASIDE_STEP);
            left = view->aside - JO_CLAMP(view->aside, -JO_INT_TO_FIXED(JO_RAY_ASIDE_MOST), JO_INT_TO_FIXED(JO_RAY_ASIDE_MOST));
            view->aside -= left;
            speed -= jo_fixed_div(left, JO_RAY_ASIDE_STEP);
        }
        view->x = (view->x + view->speed_x - jo_fixed_mult(speed, cosine)) & (width - 1);
        view->y = (view->y + view->speed_y + jo_fixed_mult(speed, sine)) & (JO_INT_TO_FIXED(JO_RAY_PERIOD) - 1);
    }
}

void                                    jo_ray_tracing_move_with_pad(jo_ray_tracing_view * const view)
{
    jo_fixed                            right;
    jo_fixed                            forward;
    int                                 turn;

    right = JO_RAY_PAD_SPEED * (jo_is_pad1_key_pressed(JO_KEY_RIGHT) - jo_is_pad1_key_pressed(JO_KEY_LEFT));
    forward = JO_RAY_PAD_SPEED * (jo_is_pad1_key_pressed(JO_KEY_UP) - jo_is_pad1_key_pressed(JO_KEY_DOWN));
    turn = JO_RAY_PAD_TURN * (jo_is_pad1_key_pressed(JO_KEY_R) - jo_is_pad1_key_pressed(JO_KEY_L));
    if (right || forward || turn)
        view->idle = JO_RAY_PAD_IDLE;
    else
        view->idle = JO_MAX(view->idle - jo_core_get_frame_ticks(), 0);
    if (!view->manual && !view->idle)
    {
        view->ticks += (unsigned int)jo_core_get_frame_ticks();
        if (__jo_ray != JO_NULL && __jo_ray->file->kind == JO_RAY_SHAPES)
        {
            right = jo_fixed_mult(JO_RAY_AUTO_SPEED, jo_cos_angle((jo_angle)(view->ticks * JO_RAY_AUTO_ASIDE_WAVE))) >> JO_RAY_SPEED_LOST_SHIFT;
            forward = JO_RAY_AUTO_SPEED >> JO_RAY_SPEED_LOST_SHIFT;
            turn = jo_fixed_mult(JO_RAY_AUTO_TURN, jo_sin_angle((jo_angle)(view->ticks * JO_RAY_AUTO_TURN_WAVE)));
        }
        else
        {
            right = jo_fixed_mult(JO_RAY_AUTO_SPEED, jo_sin_angle((jo_angle)(view->ticks * JO_RAY_AUTO_WAVE))) >> JO_RAY_SPEED_LOST_SHIFT;
            forward = jo_fixed_mult(JO_RAY_AUTO_SPEED, jo_cos_angle((jo_angle)(view->ticks * JO_RAY_AUTO_WAVE))) >> JO_RAY_SPEED_LOST_SHIFT;
        }
    }
    jo_ray_tracing_move(view, right, forward, turn);
}

#endif /* !JO_COMPILE_WITH_FS_SUPPORT */

/*
** END OF FILE
*/
