/** @file pc_internal.h
 *  @brief Between the files of pc/ (nothing of jo here: they don't include its headers)
 */
#ifndef PC_INTERNAL_H
#define PC_INTERNAL_H

#include <stddef.h>
#include <stdio.h>

/* Which 4 GB everything jo can point at is in: the stack, the Saturn's memories, the program. 0: the lowest, where the upper
   half of an address is 0, as jo's 32 bits have it. A Mac's Apple processor has nothing there: a window further up (0x150, which
   Macs leave free), and the upper half is put back as the program is compiled (Compiler/COMMON/jo_pc_addresses.py). The program
   is elsewhere then, and only looks to jo as if it were there */
#ifndef PC_WINDOW
# define PC_WINDOW  0
#endif

/* What the DMA is given for the sound, the VDPs: an address without its high bits. (What is lower is a variable of the program) */
static inline unsigned int pc_whole_address(unsigned int address)
{
    return address >= 0x05800000u && address < 0x06000000u ? address | 0x20000000u : address;
}

#define PC_WIDTH    320     // the usual picture, and the shape of the TV: 4 wide, 3 high, whatever the picture
#define PC_HEIGHT   240     // (a game's screen: 224 or 240 lines, the first ones)
#define PC_MOST_WIDTH   704
#define PC_MOST_PLAIN   (480 * 256)     // dots, but in the fine modes: 352 x 256, wider on a wide screen (pc_side)
#define PC_MOST_HEIGHT  512
#define PC_MOST_FINE    (PC_MOST_WIDTH * PC_MOST_HEIGHT)    // dots of a fine mode

/* The screen mode the game has set (TVMD), looked at at each VBLANK. fine: 640 or 704 dots. interlace: 448 or 480 lines,
   which a TV shows in two halves, one a VBLANK; here the whole picture is drawn each time: nothing flickers */
typedef struct { int width, height; _Bool fine, interlace; int side; } pc_screen_mode;     // side: dots of width that are beside the screen of the game, on the left and as many on the right (the setting `wide`)
extern pc_screen_mode   pc_mode;
extern _Bool            pc_card_has_3d;         // the frame that pc_card.c has just prepared
extern int              pc_side;                // the one that the engine has asked for (__jo_pc_side())
int                     pc_window_side(void);   // the same in PC_WIDTH

/* The window's title (Compiler/COMMON/jo_pc.py writes it: the makefile's JO_PC_TITLE) */
extern const char       pc_title[];

/* The game reads the frame buffer by itself (the script looks for its address in what it has compiled) */
extern const _Bool      pc_reads_frame;

/* The name of the program, without its folder nor ".exe", and what its makefile chose: "NAME=VALUE NAME=VALUE" (the same script) */
extern const char       pc_program[], pc_choices[];
/* The settings that its makefile keeps for itself (JO_PC_LOCKED): "NAME NAME" */
extern const char       pc_locked[];

/* pc_config.c: the settings, and the file that keeps them. draw_distance: times the Saturn's */
#define PC_MOST_DISTANCE 8
#define PC_MOST_SCALE   4
typedef enum { PC_BY_AUTO, PC_BY_CARD, PC_BY_PROCESSOR, PC_DRAWINGS } pc_drawn_by;
typedef enum { PC_SHARP, PC_SMOOTH, PC_SCANLINES, PC_TUBE, PC_SCREENS } pc_screen_look;
/* resolution, antialiasing: 1 to PC_MOST_SCALE. screen: pc_screen_look */
typedef struct { _Bool full_screen, smooth_mesh, smooth_colors, full_models, precise_3d, smooth_textures, smooth_motion, wide, soft_shadows, glow, lights, sunlight, water, air, reflections, sharp_details, smooth_text, fine_2d, detailed_textures, vsync, light_antialiasing, show_key, pause_away, menu_effects, wireframe; int colors, draw_distance, resolution, antialiasing, screen, volume, menu_language, drawing; } pc_settings;
#define PC_FULL_VOLUME  100
extern pc_settings      pc_set;
void                    pc_config_open(const char *asked, _Bool none);  // asked: --config, or NULL. none: no file (a hidden run)
_Bool                   pc_config_set(const char *text);                // "NAME=VALUE", for this run only
const char              *pc_config_get(const char *section, const char *name, const char *first);
void                    pc_config_put(const char *section, const char *name, const char *value);
void                    pc_config_save(void);                           // if something changed
void                    pc_config_full_screen(_Bool full);
void                    pc_config_note(const char *what, const char *why);  // something went wrong: in NAME.log, beside the settings
/* (for the menu: the settings one by one, from 0) */
const char              *pc_config_label(int k, const char *section);   // NULL: not in this section, or locked by the game
const char              *pc_config_shown(int k);
void                    pc_config_change(int k, int step);
_Bool                   pc_config_waits(int k);                 // its effect is seen once the game goes on
_Bool                   pc_config_starts_part(int k);           // of its page, in the menu
typedef enum { PC_IMAGE_DEFAULT, PC_IMAGE_SATURN, PC_IMAGE_LIGHT, PC_IMAGE_MIDDLE, PC_IMAGE_MOST, PC_IMAGE_OWN } pc_image;
void                    pc_config_image(pc_image all);
pc_image                pc_config_image_now(void);              // PC_IMAGE_OWN: none of them
_Bool                   pc_config_is_usual(int k);              // else it is for the advanced settings
int                     pc_config_count(void);                  // how many settings

/* What the same script puts after the program, in its file: read from there, it takes no memory. from_end: where it starts, before the end of the file */
typedef struct { long long from_end; unsigned int bytes; } pc_carried;
extern const pc_carried pc_disc;        // the disc image
extern const pc_carried pc_tracks[];    // its music tracks, the track 2 first: 44100 Hz, 16 bits, left and right
extern const int        pc_track_count;
/* The pictures of the makers: 3 bytes a dot, red first. width 0: none */
typedef struct { pc_carried at; int width, height; } pc_carried_picture;
extern const pc_carried_picture pc_splash_picture, pc_menu_picture;
extern const pc_carried pc_fine_file;  // see pc_fine.c
unsigned char           *pc_carried_read(const pc_carried *what);       // NULL: it can't be
#define PC_SECTOR       2048

/* pc_vdp1.c: draws the command table that starts at VDP1's address 0 in a frame buffer. A pixel: 0x8000 | BGR 5:5:5, a number
   of color for the VDP2, or 0: nothing drawn. The buffer is wider than the screen (jo draws beside it what it wants as an
   image). bytes: 1024 pixels wide, a byte each (the fine modes). dense: all the lines of an interlaced picture, that the
   chip draws in 2 times */
/* veil: what the mesh pixels put over the picture when they're smooth (the setting smooth_mesh): how much of it they cover (0 to 255) in
   the high byte, then their color, already multiplied by that. veil_priority: of the VDP2, the last one put.
   exact: the pixels of RGB with 8 bits a color, 0xRRGGBB (the setting smooth_colors). None of the three in the modes of
   bytes and of all the lines */
/* (together: a line going down is far faster than with an array for each, and a width that isn't a power of 2 too) */
/* depth: from the eye, 0 for what isn't of jo's 3D or has no depth known (pc_solid.c). shines: half transparent, light more than a thing */
typedef struct { unsigned int exact, veil; float depth; unsigned short pixel; unsigned char veil_priority, shines; } pc_vdp1_pixel;
/* on_card: the graphics card has it too, as its frame `number`, with more dots, for a screen of width x height */
/* scale: so many dots for one of the Saturn, both ways (the settings resolution and antialiasing); stride: with it, of dots. serial: of what is drawn in it.
   whole: its dots are there; the card draws without them. numbers: 1 for each of the 65536 numbers of color that can be in it (on_card) */
typedef struct { pc_vdp1_pixel *dots; size_t count; int stride, scale; _Bool bytes, dense, turned, drawn, on_card, has_3d; int number, width, height; unsigned int serial; _Bool whole; const unsigned char *numbers; } pc_vdp1_frame;
void                    pc_vdp1_draw(pc_vdp1_frame *to, _Bool whole);  // whole: the processor draws it, even if the card does
_Bool                   pc_vdp2_needs_dots(const pc_vdp1_frame *sprites);
void                    pc_vdp1_empty(pc_vdp1_frame *f);    // before anything is drawn in it
const char              *pc_vdp1_report(void);
/* A shape without any area (a line, a dot, a picture 1 dot high). The VDP1 draws it a dot thick: which of its corners are on the other
   side of that dot. false: it has an area */
typedef struct { _Bool along_x, other_side[4], is_dot; } pc_vdp1_thin;
_Bool                   pc_vdp1_is_thin(const int q[4][2], pc_vdp1_thin *to);
#define PC_VDP1_VRAM    ((const unsigned char *)0x25C00000)
#define PC_VDP2_VRAM    ((const unsigned char *)0x25E00000)
#define PC_VDP2_VRAM_SIZE   0x80000u
#define PC_COLOR_RAM_SIZE   0x1000u
#define PC_VDP1_VRAM_SIZE   0x80000u
/* The command, as it is in the VRAM: 16 numbers of 16 bits */
typedef struct
{
    unsigned short      ctrl, link;
    unsigned short      pmod, colr;
    unsigned short      srca, size;
    short               p[4][2];        // x, y of A, B, C, D
    unsigned short      grda, reserved;
} pc_vdp1_command;
typedef struct { int left, top, right, bottom; } pc_rectangle;
_Bool                   pc_vdp1_texel(const pc_vdp1_command *c, int u, int v, unsigned short *color);  // false: it isn't drawn
unsigned int            pc_vdp1_shown(unsigned short color);    // 0xRRGGBB
extern _Bool            pc_vdp1_trace;

/* pc_solid.c: the polygons of jo's 3D that it knows the depth of. Made once a frame, in the order of the table, then drawn by
   each thread. -1: not one, drawn as the VDP1 does */
typedef struct pc_solid pc_solid;
void                    pc_solid_start(int scale);
void                    pc_vdp1_eye(pc_vdp1_pixel *to, unsigned int color, int seen);
int                     pc_solid_make(const pc_vdp1_command *c, int origin_x, int origin_y, int scale);
_Bool                   pc_solid_corners(const pc_vdp1_command *c, float x[4], float y[4], float z[4], float *wider);  // as jo gave them. false: it didn't. wider: how much it has to be, for no hole
void                    pc_solid_objects(const pc_vdp1_command *c, unsigned int of[4], int vertices[4]);     // the object of each corner, and which of its vertices (-1: made from others)
int                     pc_solid_window(const pc_vdp1_command *c, float middle[2]);      // of the 3D, and the middle of its view on the screen
_Bool                   pc_solid_is_sun(const pc_vdp1_command *c);      // the picture of a sun: white in its middle, less and less around
_Bool                   pc_solid_mean(const pc_vdp1_command *c, float color[3], float *part, float *even);   // the color of its bright texels (0 to 1), how bright it is as a whole, and how even (1: one brightness)
float                   pc_solid_sprite_far(const pc_vdp1_command *c);      // how far a sprite of the 3D is, 0: not one
_Bool                   pc_solid_wire(const pc_vdp1_command *c, pc_vdp1_command *to);    // the setting `wireframe`: the same with the color of its sides alone. false: it isn't of the 3D
float                   pc_solid_rim(const pc_vdp1_command *c, float *most);     // most: how bright its brightest texel of RGB is. Of a halo: how bright it is (0 to 1) where it is cut, 0: it isn't one
float                   pc_solid_scattered(const pc_vdp1_command *c);
#define PC_SOLID_TEXTURES 2048
/* Its texture, if it has been the same for some frames. number: of what keeps it, version: another one for another picture. of_rgb: no number of
   color in it */
typedef struct { int number; unsigned int version; int width, height; _Bool of_rgb; } pc_solid_picture;
_Bool                   pc_solid_colors(const pc_vdp1_command *c, pc_solid_picture *to);
void                    pc_solid_write(const pc_solid_picture *from, unsigned int *to, int stride);     // 0xAARRGGBB, 0: nothing there

/* pc_atlas.c: the textures, decoded, for the card */
#define PC_ATLAS_SIDE   2048
typedef struct { int x, y, width, height; const unsigned int *pixels; } pc_atlas_part;     // PC_ATLAS_SIDE from a row to the next
_Bool                   pc_atlas_start(void);           // a frame begins
typedef struct { int x, y, width, height; unsigned int light; } pc_atlas_place;     // light: on its colors, 10 bits each, PC_ATLAS_LIGHT is none
#define PC_ATLAS_LIGHT  256
_Bool                   pc_atlas_has(const pc_vdp1_command *c, int *x, int *y, _Bool *of_rgb, pc_atlas_place *fine);     // fine: the one of the project for it, width 0: none
/* pc_fine.c: the textures that the project gives for a PC, finer than the ones of the game */
typedef struct { int number, x, y, width, height; float light[3]; } pc_fine_part;      // of which one, and where in it. light: on its colors, red first
_Bool                   pc_fine_find(const unsigned int *texels, int stride, int width, int height, pc_fine_part *to);   // 0xAARRGGBB
void                    pc_fine_size(int number, int *width, int *height);
void                    pc_fine_write(int number, unsigned int *to, int stride);
int                     pc_atlas_parts(const pc_atlas_part **parts);
void                    pc_solid_draw(int solid, pc_vdp1_pixel *dots, int stride, pc_rectangle in);

/* pc_facets.c: the shades of the polygons of a frame, given then asked for */
void                    pc_facets_start(void);
int                     pc_facets_add(const float x[4], const float y[4], const float z[4], const float middle[2], float focal, const float color[4][3], _Bool textured);
_Bool                   pc_facets_smooth(int number, float color[4][3]);

/* pc_card.c: the commands for the graphics card. Its shaders know these numbers (sdl/pc_sdl_card.c) */
typedef enum { PC_CARD_REPLACE, PC_CARD_HALF, PC_CARD_SHADOW, PC_CARD_VEIL, PC_CARD_MARK, PC_CARD_DEPTH } pc_card_kind;
enum { PC_CARD_TEXTURED = 1, PC_CARD_SOLID = 2, PC_CARD_SMOOTH = 4, PC_CARD_ROUNDED = 8, PC_CARD_DULL = 16, PC_CARD_FADES = 32, PC_CARD_SHADE = 64, PC_CARD_WATER = 128, PC_CARD_UNDER = 256, PC_CARD_SHINY = 512, PC_CARD_POLISHED = 1024, PC_CARD_LETTER = 2048, PC_CARD_CLOUD = 4096, PC_CARD_DECODED = 8192, PC_CARD_NUMBERED = 16384, PC_CARD_WIRE = 32768 };      // WIRE: only its sides, u and v go from 0 to 1 between them. DECODED: its texture is in the picture of pc_atlas.c too, step is its place. Then tiles, if it isn't 0: it is a fine one of the project, with this light on its colors (see pc_atlas_place). NUMBERED: the same, with numbers of color in it: as the VDP2 shows them. CLOUD: less and less toward its sides. LETTER: of the font of the engine. POLISHED: a floor over what it reflects. SHINY: its texture is a picture in tiles, see pc_shine. WATER: its surface. UNDER: seen through it. FADES: to its rim. SHADE: a shadow on the ground
typedef struct { float x, y, z, u, v, shade[3], command; } pc_card_vertex;      // in dots of the Saturn
typedef struct { unsigned int texture[4]; int in[4], user[4], rim, under, tiles, step; } pc_card_command;        // address, size, PMOD | flags << 16, COLR; where it can draw; of what fades, 0 to 255. A letter: tiles is its code, step one of its dots
typedef struct { pc_card_kind kind; int first, quads, seen; _Bool layer, before; } pc_card_batch;    // seen: the colors of the eye that it is for. layer: it is in pc_layer. before: of the frame before, without a shadow
/* What lights the 3D of a frame. In the view, in the units of the depths of its polygons */
typedef struct { float place[3], reach, inside, part; } pc_card_bulb;       // a lamp of the engine, its light and its shadows. inside: what is nearer is the lamp itself. part: of its light
#define PC_BULBS        4               // (the same)
#define PC_LAMPS        16              // (the shaders have it too)
typedef struct { float place[3], reach, color[3]; } pc_card_lamp;       // place[2] 0: a sprite, as at the distance 1, its depth is the one of what it is on
typedef struct { pc_card_lamp lamps[PC_LAMPS]; int count; float sun[3], day, spot[3], sun_map[3][4], middle[2], focal, sky[3][4], penumbra, water[4], water_across[2][4], water_time; pc_card_bulb bulbs[PC_BULBS]; int bulb_count; int in[4]; float haze[4]; } pc_card_lights;     // sun: toward it, 0: not known. day: how much of its light there is, 0 to 1. spot: where it is on the screen, 0 to 1, and whether it is there (its rays). sky: how a direction of a picture between two frames is turned in the one the VDP2 shows; sky[0][3]: used. haze: the color of what is very far, and 1 / how far that is, in the depths of the polygons. in: the place of its view on the screen, as pc_card_command (a split screen has one of these for each view). penumbra: how wide the side of a shadow is, in dots at the distance 1. sun_map: a place of the view in the picture seen from the sun, -1 to 1
/* What a polygon reflects: the picture (where its first tile is, how many tiles there are in a row, the bytes from one to the next, the size of
   one) and the place of its 4 corners in it, in texels */
typedef struct { unsigned int address; int tiles, step, width, height; float u[4], v[4]; } pc_shine;
_Bool                   pc_solid_shine(const pc_vdp1_command *c, pc_shine *to);
void                    pc_shine_corners(const unsigned char * const vertices[4], _Bool *shiny, pc_shine *to);     // (pc_shine.c)
typedef struct { const pc_card_vertex *vertices; const pc_card_command *commands; const pc_card_batch *batches; int vertex_count, command_count, batch_count; const pc_card_lights *lights; int light_count; _Bool bytes; } pc_card_list;
/* pc_between.c. An object: a number, 0: not known */
#define PC_OF_CAMERA    65535u          // what doesn't move in the world
#define PC_OF_SKY       65536u          // so far that it only turns: the sun
void                    pc_between_drawn_with(const void *matrix, const void *points, int count, int window);
void                    pc_between_looks_from(const void *matrix);
unsigned int            pc_between_object(void);        // the last one
unsigned int            pc_between_frame(void);         // that is drawn now
void                    pc_between_turned(int view, float turn[3][3]);     // after pc_between_match(): how the axes of the view have turned since the frame before
const void              *pc_between_point(unsigned int number, int vertex);
_Bool                   pc_between_water(unsigned int number, float down[4], float across[2][4]);
float                   pc_between_under_water(unsigned int number);
_Bool                   pc_between_camera(int view, float axes[4][3]);
void                    pc_between_seen(unsigned int number);
void                    pc_between_corners(const unsigned int of[4], const int vertices[4]);
void                    pc_between_settle(const unsigned int of[4], const int vertices[4]);     // after pc_between_match(), for each polygon
_Bool                   pc_between_match(void);
/* From a view to the one of the first frame of the scene: 3 axes, a place. part: how far it is toward the frame before. It returns the
   number of the scene: with another one, nothing can be said of where the camera was */
int                     pc_between_pose(float part, float to[4][3]);
_Bool                   pc_between_poses(const float from[4][3], const float to[4][3], float way[4][3]);       // from a view to another one
/* A split screen: each window of the 3D has its own camera */
#define PC_VIEWS        4           // JO_VDP1_WINDOW_COUNT
_Bool                   pc_between_split(void);
void                    pc_between_look(int view);      // the one that the next questions are about, 0 for a whole screen
int                     pc_between_vertex(void);        // of this object: the next one, each time
void                    pc_between_go_behind(_Bool can);        // a corner behind the eye: the card cuts the polygon (else it stays in front)
void                    pc_between_move(unsigned int number, int vertex, float part, float place[3]);    // part: of the way to the frame before (less than 0: to the next one)
void                    pc_between_sky(float part, float turn[3][4]);
_Bool                   pc_between_stays(unsigned int number);          // an object that doesn't move in the world
_Bool                   pc_between_sways(unsigned int number);
void                    pc_between_map(float part, float map[3][4]);
/* The pictures between the last frame given to the card and the one before: how many there are, their numbers for the card */
#define PC_MOST_BETWEEN 7
#define PC_CARD_COMMANDS 16384         // in a frame, at most
extern int              pc_between_count;
#define PC_FIRST_BETWEEN 2              // (0 and 1: the 2 frame buffers)
extern int              pc_between_wanted;              // for the next one
extern float            pc_between_parts[PC_MOST_BETWEEN];      // where each is on the way from the one before to the last
void                    pc_card_begin(_Bool bytes);     // bytes: the frame buffer of the fine modes, without any color of RGB
void                    pc_card_add(const pc_vdp1_command *c, const int q[4][2], pc_rectangle in, pc_rectangle user, int origin_x, int origin_y, _Bool layer);
void                    pc_card_end(int frame);
/* What a dot of the VDP1 becomes on the screens of the VDP2, for each place of the Saturn's and each class of dots (the ones with the
   same priority, the same mix...): its color x part + more */
#define PC_CLASSES      15              // (the shaders of sdl/pc_sdl_card.c have it too)
#define PC_CARD_MORE    32              // of a level of 255 (the shaders have it too)
#define PC_CARD_WHOLE   32767
typedef struct { short more[3], part; } pc_card_change;
/* A screen of the VDP2 that turns (a floor, a wall): where each dot of the Saturn is in its map, for the card to look between them */
typedef struct { int bitmap, width, height, base, palette, pattern, pages_x, pages_y, side, colors, big, opaque, offset, planes[16], end_u, end_v, beside; } pc_card_map;       // end: of a map that isn't repeated, 0: it is. beside: 1 + the character that is all around it, 0: none
typedef struct { float u, v, map, unused; } pc_card_place;      // map: 0 or 1, less: nothing there. (4 numbers: a card has no texture of 3)
/* What is left of the scroll of a dot, in 256ths of a dot of the Saturn, and which screen it is of: the card shows it where it really is */
typedef struct { unsigned char x, y, screen, unused; } pc_card_shift;
#define PC_TURN_SIZE    0x80        // the parameters of a rotation in the memory
/* What a class of the dots of the VDP1 becomes, when it is the same all over the picture: so much of its color, and of the one under it.
   Where the priority of what is there is higher, it is hidden */
typedef struct { float priority, part, under, unused; } pc_card_class;
/* The text of jo_printf(): the cells of a screen that hold a letter of the font of the engine. They aren't in `empty`, the card draws them
   with real outlines */
#define PC_TEXT_LAYERS  3
#define PC_TEXT_SHADES  16
#define PC_TEXT_SHADE_ROWS 8
#define PC_TEXT_COLUMNS (PC_MOST_WIDTH / 8 + 2)
#define PC_TEXT_LINES   (PC_MOST_HEIGHT / 8 + 2)
typedef struct
{
    _Bool               on;
    int                 screen, priority, first_column, first_line;     // first: the cell of the map at the top left
    float               left, top, wide, high;                          // where it is, and the size of a cell, in dots
#define PC_TEXT_BORDER  0xFFu
#define PC_TEXT_SHADOW  0x80u
    unsigned int        cells[PC_TEXT_LAYERS][PC_TEXT_LINES][PC_TEXT_COLUMNS];     // 0xLLRRGGBB, L: the letter, 0: none. Then its border or its shadow, L: which one, 0: none. Then 0xSSWWTT, S: its shade + 1, 0: one color, W: its weight, T: pc_font.turn
    unsigned int        shades[PC_TEXT_SHADES][PC_TEXT_SHADE_ROWS];     // 0xRRGGBB: of a font of the game, the colors from the top of a letter to its foot
} pc_card_text;
typedef struct
{
    unsigned int        empty[PC_MOST_FINE];      // without the VDP1: 0xPPRRGGBB, P: the priority of what is there
    pc_card_change      change[PC_CLASSES + 1][PC_MOST_FINE];     // the last one: what the veil adds more
    unsigned int        numbers[0x10000];       // a number of the frame buffer: 0xCCRRGGBB, C: its class, PC_CLASSES: not drawn
    int                 ground;                 // not 0: the 3 next ones are used. 2: the places jump from a dot to the next (a table of the game)
    pc_card_place       places[PC_MOST_FINE];
    pc_card_change      seen[PC_MOST_FINE];       // what its color becomes there: 0, 0: it isn't seen
    pc_card_map         maps[2];
    unsigned int        colors[2048];
    unsigned char       priority[PC_CLASSES];
    _Bool               even;                   // `classes` tells it all, `change` isn't made
    pc_card_class       classes[PC_CLASSES + 1];
    _Bool               layered;                // the layer of the frame is to be put over it all, as here:
    int                 layer_priority;
    float               layer_part, under_part, layer_more[3];      // of its color, of the one under it; added then
    _Bool               used[PC_CLASSES];
    _Bool               shifted;                // `shifts` says something
    pc_card_shift       shifts[PC_MOST_FINE];
    pc_card_text        text;
    _Bool               turned;                 // the rotations are already those of between two frames
    _Bool               same;                   // nothing has changed since the last ones
} pc_card_screens;
/* sdl/pc_sdl_card.c */
_Bool                   pc_card_there(void);            // it can, and it is asked to
const char              *pc_card_name(void);
/* pc_frames.c: what the processor does for a picture. How long each part takes is told when the program closes */
typedef enum { PC_PART_COMMANDS, PC_PART_SPRITES, PC_PART_SCREENS, PC_PART_CARD, PC_PART_SEND, PC_PART_WAIT, PC_PART_WINDOW, PC_PARTS } pc_part;     // SEND, WAIT: in CARD
void                    pc_part_done(pc_part part, double started);     // started: pc_milliseconds() before it
const char              *pc_part_times(void);
/* How long each step of the start of the program takes, for its .log. what: the one that is done, since the one before */
void                    pc_start_done(const char *what);
const char              *pc_start_times(void);
void                    pc_system_start_again(unsigned int address, char *who, int room);        // a memory of the Saturn is taken. It comes back when that can't help: what has taken it
void                    pc_system_warm_card(void);      // the system loads what drives the graphics card, while the rest starts
double                  pc_system_age(void);            // of the program, in ms: before its first line, the system has loaded it. 0: not known

const char              *pc_card_times(void);                    // how long each part of its work takes, in ms. Empty: it has drawn nothing
void                    pc_card_draw(int frame, const pc_card_list *list);
void                    pc_card_pose(int frame, int scene, const float pose[4][3]);     // after it: see pc_between_pose()
void                    pc_card_forget(void);           // the last picture isn't the one of the card any more
void                    pc_card_bring(unsigned int *picture);   // the last one, if it has stayed on the card
_Bool                   pc_card_picture(int frame, const pc_card_screens *screens, unsigned int *picture, int dots);

/* pc_effects.c: on the picture of the VDP1. pc_glow: what is added to the picture, 4 times more than it is */
void                    pc_effects(pc_vdp1_frame *f);
#define PC_GLOW_WIDTH   (PC_MOST_WIDTH / 2)
#define PC_GLOW_HEIGHT  (PC_MOST_HEIGHT / 2)
extern unsigned char    pc_glow[PC_GLOW_HEIGHT][PC_GLOW_WIDTH][4];
extern _Bool            pc_glows;

/* pc_vdp2.c: the color of a pixel of the VDP1, 0xRRGGBB, and its priority. false: it isn't a color (a shadow, nothing) */
void                    pc_vdp2_colors(void);   // the color RAM as it is now
_Bool                   pc_vdp2_sprite_color(unsigned int pixel, unsigned int *color, int *priority);

/* The VDP2 makes the 3D darker (a night), and a number of the frame buffer isn't: a lamp, a window. As in the last picture of the card */
float                   pc_vdp2_sky(void);              // how bright the top of the last picture is, without the 3D: 0 to 1
void                    pc_vdp2_far_color(float color[3]);
_Bool                   pc_vdp2_painted_sun(float *x, float *y);    // a sun in the picture of the sky: its middle, in dots
_Bool                   pc_vdp2_night(void);
_Bool                   pc_vdp2_layer_adds(void);       // the colors of the transparency layer are lights, added to what is under it

/* How many dots of the picture for one of the Saturn, both ways, and samples for each of them (the settings; 1 in the fine modes) */
int                     pc_vdp2_scale(int *samples);

/* The picture of the TV, 0xRRGGBB a pixel, pc_mode.width x pc_mode.height of them, times pc_vdp2_scale(). only: the screens to draw, of
   "SR0123" (NULL: all) */
void                    pc_vdp2_mode(void);     // reads pc_mode
const unsigned char     *pc_glyph(int letter);          // of the font of the engine, FIRST to LAST: a byte a line
#define PC_GLYPH        8           // dots of a side
#define PC_FIRST_GLYPH  33
#define PC_LAST_GLYPH   126
/* pc_fonts.c: the fonts of the games */
#define PC_FONT_LETTERS 128
#define PC_FONT_MOST_WIDE 8         // (wider or higher, a font has enough dots by itself)
#define PC_FONT_MOST_HIGH 12
#define PC_FONT_WEIGHTS 8
#define PC_CELL_FONTS   4           // one for each screen of the VDP2
#define PC_CELL_UNIT    32u         // bytes: what the numbers of the characters count
typedef enum { PC_FONT_ALONE, PC_FONT_BORDER, PC_FONT_SHADOW } pc_font_second;
typedef struct
{
    _Bool               good;
    int                 sure;                   // how much more its letters are like ours than like others
    pc_font_second      seconds;                // the other color: what it draws
    unsigned char       second, rows[PC_FONT_MOST_HIGH], letters[PC_FONT_LETTERS];     // the number of this color, of the one of each row, and what is drawn for each letter (0: it stays as it is)
    unsigned short      second_color;           // of the sprites: as they have it
    unsigned char       weights[PC_FONT_LETTERS];       // how much thicker than our shapes, for each one: 0 to PC_FONT_WEIGHTS - 1
    int                 height, turn;           // turn: quarters of a turn, clockwise (jo_tate_set())
    float               left, top, across, down;        // a place of ours: left + across times the place in the picture of the letter
} pc_font;
_Bool                   pc_font_has_cells(int screen);  // jo_vdp2_set_nbg2_8bits_font()
const pc_font           *pc_font_of_cell(int screen, _Bool of_16, unsigned int number, int *letter);
const pc_font           *pc_font_of_sprite(const pc_vdp1_command *c, int *letter);
void                    pc_fonts_state(void);

#define PC_COPYRIGHT    127         // the last shape of pc_text_letters
_Bool                   pc_vdp2_moves_between(void);
void                    pc_vdp2_draw(const pc_vdp1_frame *sprites, float part, unsigned int *picture, const char *only);     // part: of the way to the next frame
void                    pc_vdp2_trace(void);

/* pc_machine.c: the Saturn's memories (before all the rest), the start (before main()), the VBLANKs since then, the end of a line of the TV (the DMA that starts there) */
void                    pc_machine_memories(void);
void                    pc_machine_start(int argc, char **argv);
extern volatile unsigned int pc_vblanks;
const unsigned int      *pc_picture_again(int *width, int *height);      // the last one, with the settings as they are now
/* What the DMA did: nothing, registers of the VDP2, or something else */
typedef enum { PC_HBLANK_NOTHING, PC_HBLANK_REGISTERS, PC_HBLANK_OTHER } pc_hblank_kind;
pc_hblank_kind          pc_hblank(void);
_Bool                   pc_hblank_waited(void);         // something is to happen at each one

/* pc_sound.c: the next samples of the sound chip, left and right */
#define PC_SOUND_RATE   44100
void                    pc_sound_render(short *out, int count);
_Bool                   pc_sound_plays(void);
/* (these ones with the sound card's lock held) */
void                    pc_sound_keys(void);
typedef void            (*pc_sound_clock)(int samples);
extern pc_sound_clock   pc_sound_driver;        // NULL without jo's driver for the 68000. pc_sound_driver.c
_Bool                   pc_sound_dsp(float (*in)[16], float (*out)[2], int count);     // pc_sound_dsp.c
/* pc_cd_audio.c: the CD's music tracks. image: the disc's; the cue sheet is beside it */
void                    pc_cd_open(const char *image);
_Bool                   pc_cd_audio(short *out, int count);
_Bool                   pc_cd_plays(void);
void                    pc_cd_stop(void);               // (both: with the lock of the sound)
void                    pc_cd_goes_on(void);            // from the place that pc_cd_state() has given back
void                    pc_cd_state(void);

/* pc_wav.c */
#define PC_VBLANKS_A_SECOND 59.826      // the Saturn's: 263 lines of the NTSC timing
_Bool                   pc_wav_open(const char *file);
void                    pc_wav_vblank(void);

/* The buttons of the Saturn's pad, as the SMPC reports them */
#define PC_PAD_RIGHT    (1 << 15)
#define PC_PAD_LEFT     (1 << 14)
#define PC_PAD_DOWN     (1 << 13)
#define PC_PAD_UP       (1 << 12)
#define PC_PAD_START    (1 << 11)
#define PC_PAD_A        (1 << 10)
#define PC_PAD_C        (1 << 9)
#define PC_PAD_B        (1 << 8)
#define PC_PAD_R        (1 << 7)
#define PC_PAD_X        (1 << 6)
#define PC_PAD_Y        (1 << 5)
#define PC_PAD_Z        (1 << 4)
#define PC_PAD_L        (1 << 3)

/* pc_gamepad_map.c. A stick or a trigger as a button: value 0 to 32767, on: how far it has to go (0 to 100), before: whether
   it was pressed */
_Bool                   pc_axis_pressed(int value, int on, _Bool before);
/* The buttons of the Saturn's pad: their names in the settings, and what they are at first on a keyboard and on a gamepad */
typedef struct { unsigned short key; const char *name, *keyboard, *gamepad; } pc_button;
#define PC_BUTTONS      13
extern const pc_button  pc_buttons[PC_BUTTONS];
unsigned short          pc_pad_possible(unsigned short buttons);

const char              *pc_saturn_name(unsigned short key);    // what's printed on the Saturn's

/* Who plays, and what they press. One player: the gamepad last pressed, or the keyboard; any of them plays. Several: each
   keeps their own. The first player goes on with what they played with, and each other one pressed joins as the next.
   When a player's gamepad goes, their Saturn's pad is unplugged, until one is plugged back in, or anything that isn't
   another player's is pressed. Another one going (a spare, its battery empty) changes nothing */
#define PC_KEYBOARD     -1
#define PC_MOUSE        -2
#define PC_PADS         12
#define PC_SLOTS        12
typedef struct
{
    int                 who;        // a gamepad's number, or PC_KEYBOARD
    _Bool               joined;     // something was pressed: who is really theirs
    _Bool               away;       // their gamepad is gone
    unsigned short      pressed;    // 1: pressed, since pc_players_read()
} pc_player;
typedef struct { pc_player player[PC_SLOTS]; int count; } pc_players;
void                    pc_players_count(pc_players *p, int count);
void                    pc_players_read(pc_players *p);         // the buttons are about to be read again: none so far
void                    pc_players_pressed(pc_players *p, int who, unsigned short buttons);
void                    pc_players_gone(pc_players *p, int gamepad);
void                    pc_players_plugged(pc_players *p, int gamepad);
_Bool                   pc_players_there(const pc_players *p, int player);

/* A gamepad or the keyboard, now. buttons: PC_PAD_xxx, by the settings of its controls; plain: without those that the analog
   stick presses. x, y: this stick, -32768 to 32767, right and down positive; other_y: the other one. left, right: the
   triggers, 0 to 255. keys: no stick nor triggers, buttons only */
/* sticks: it has analog ones */
typedef struct { _Bool there, keys, sticks; unsigned short buttons, plain; int x, y, other_y, left, right; } pc_device;
void                    pc_device_read(int who, pc_device *d);
void                    pc_controls_read(int who, pc_device *d);    // pc_sdl_controls.c
_Bool                   pc_shot_near(void);         // or there is a window
_Bool                   pc_device_script(void);     // a hidden run: the devices are what --press says
/* The mouse. dx, dy: since the last time; x, y: in PC_WIDTH x PC_HEIGHT */
typedef struct { int dx, dy, x, y; _Bool left, right, middle, start, inside; } pc_mouse;
void                    pc_mouse_read(pc_mouse *m);
/* The keyboard as the Saturn's. false: no key pressed nor released since the last time */
_Bool                   pc_keyboard_read(unsigned short *buttons, unsigned char *code, _Bool *pressed);

/* pc_ports.c: what is plugged in the ports of the Saturn */
void                    pc_ports_open(void);
_Bool                   pc_ports_set(const char *text, _Bool game);
void                    pc_ports_plugged(int gamepad);
void                    pc_ports_gone(int gamepad);
void                    pc_ports_shake(unsigned int speeds[PC_PADS]);   // each VBLANK
_Bool                   pc_ports_aim(int port, int *x, int *y);
typedef enum { PC_MOUSE_FREE, PC_MOUSE_AIMS, PC_MOUSE_HELD } pc_mouse_use;
pc_mouse_use            pc_ports_mouse(void);
#define PC_PORT_ROWS    14
int                     pc_ports_rows(int rows[PC_PORT_ROWS]);
const char              *pc_ports_kind(int n);
const char              *pc_ports_now(int n);
const char              *pc_ports_by(int n);
void                    pc_ports_change_kind(int n, int step);
void                    pc_ports_change_by(int n, int step);
const char              *pc_ports_language(void);
void                    pc_ports_change_language(int step);
void                    pc_ports_reset(void);

/* What the two motors play (0: the strong one, 1: the weak one), each 0 to 255, for so many VBLANKs. A weaker one asked
   doesn't cut a stronger one short */
typedef struct { int level[2], left[2]; } pc_rumble;
void                    pc_rumble_ask(pc_rumble *r, int strong, int weak, int vblanks);
unsigned int            pc_rumble_step(pc_rumble *r);   // each VBLANK: the strong motor's speed << 8 | the weak one's

/* pc_window_map.c: where the picture goes in a window of this size; whether Enter, held, is START */
typedef struct { int x, y, width, height; } pc_place;
pc_place                pc_window_fit(int width, int height);
_Bool                   pc_enter_is_start(_Bool enter, _Bool alt, _Bool *used);

/* pc_frames.c */
void                    pc_frame_wait(void);            // until the next one, 60 a second
#define PC_MOST_REFRESH 240
int                     pc_frame_refresh_of(int refresh);
extern int              pc_frame_refresh;                       // of the screen, in Hz: 60 to PC_MOST_REFRESH
int                     pc_frame_pictures(unsigned int vblank); // how many refreshes it has in this VBLANK, 1 or more: 2, 2, 1, 2, 2, 1... at 100 Hz
double                  pc_frame_picture_time(unsigned int vblank, int number);  // when, from the start of the VBLANK (0 to 1)
void                    pc_frame_picture(int number);   // (from 1) this one of the same frame can be drawn: the one before is on the screen
/* The transparency layer of transparency.c: a small picture beside the screen in the frame buffer, that a screen of the VDP2 shows
   bigger. The card draws it as fine as the rest. screen: 0, 1 or -1 (none); a dot (x, y) of it: ((x, y) - (x0, y0)) * bigger */
typedef struct { int screen, left; float x0, y0, bigger; } pc_layer_place;
extern pc_layer_place   pc_layer;
extern unsigned char    pc_eyes[2];                     // glasses: the colors each eye sees (1 red, 2 green, 4 blue)
extern _Bool            pc_no_light;                    // the game shows a picture for glasses
#define PC_EYES         0x6000                          // of the draw mode of a command: JO_PC_FIRST_EYE, JO_PC_SECOND_EYE
#define PC_SEEN_SHIFT   4                               // in `shines`: the colors that the eyes have drawn (0: a dot of all the colors)
static inline int       pc_seen_by(unsigned int pmod) { return (pmod & 0x2000) ? pc_eyes[0] : (pmod & 0x4000) ? pc_eyes[1] : 0; }
static inline unsigned int pc_seen_bits(unsigned int seen) { return (seen & 1 ? 0xFF0000 : 0) | (seen & 2 ? 0xFF00 : 0) | (seen & 4 ? 0xFF : 0); }
extern double           pc_drawing_time;                // of the last picture, in ms
double                  pc_frame_started(void);         // when the last one did, in pc_milliseconds()
void                    pc_frame_timing(void);          // --timing: how even the frames were, on the console
void                    pc_write_bmp(const char *file, const unsigned int *picture, int width, int height);

/* pc_backup.c */
void                    pc_backup_open(const char *in);

/* pc_state.c: the whole game kept in a file, and given back */
typedef enum { PC_STATE_NOTHING, PC_STATE_KEEP, PC_STATE_GIVE_BACK } pc_state_wish;
void                    pc_state_open(const char *in);          // the folder of the saves, "": none
void                    pc_state_ask(pc_state_wish what);       // done at the next VBLANK
void                    pc_state_turn(void);                    // each VBLANK
void                    pc_state_part(void *at, size_t bytes);  // for pc_..._state(): what a file of pc/ knows of the game, that isn't in the memories of the Saturn
void                    pc_machine_state(void);
void                    pc_machine_given_back(void);
void                    pc_ports_state(void);
#define PC_BUILD_LENGTH 32
extern const char       pc_build[];                             // another one for each other program (jo_pc.py)

/* A date of the Saturn, its year from 1980 (0 to 119), and the minutes since the start of 1980 */
typedef struct { unsigned char year, month, day, hour, minute, week; } pc_date;
void                    pc_date_of(unsigned int minutes, pc_date *d);
unsigned int            pc_minutes_of(pc_date *d);

/*
** What each system does its own way: pc/windows or pc/posix (Linux, a Mac)
** (and pc/sdl: the window, the keyboard, the gamepads and the sound card, the same on all of them)
*/

/* pc_slave.c */
_Bool                   pc_slave_busy(void);            // a job isn't finished
_Bool                   pc_slave_turn(void);            // before a VBLANK. In a job: it has happened, true. Else the job goes on a bit

#define PC_PATH         1024

/* pc_screenshot.c */
_Bool                   pc_screenshot(const unsigned int *picture, int width, int height, char name[PC_PATH]);     // name: of its file, without the folder

/* pc_system.c. Paths: UTF-8 */
_Bool                   pc_system_map(unsigned int address, unsigned int size);     // memory there, all zeros
void                    pc_system_change(void (*second)(void));     // the program has two stacks: goes on with the other one, where it was (first in second(), that never ends)
/* The stack of the game: always at the same place. Calls work() on another one, while the registers wait on this one, from pc_stack_now to
   its end: then both can be copied, or put back, and the game goes on from there. false: this system can't */
extern char             *pc_stack_now;
char                    *pc_system_stack_start(void);
char                    *pc_system_stack_end(void);
_Bool                   pc_system_aside(void (*work)(void));
void                    pc_system_watch(void);          // hidden runs: says where the program is stuck
void                    pc_system_clock(int now[7]);    // year, month, day, day of the week, hour, minute, second
void                    pc_system_saves(const char *asked, char folder[PC_PATH]);   // asked: --saves, or NULL
void                    pc_system_beside(const char *name, char path[PC_PATH]);     // a file in the program's folder
void                    pc_system_program(char path[PC_PATH]);                      // the file of the program
double                  pc_milliseconds(void);
void                    pc_sleep_1ms(void);
FILE                    *pc_file_open(const char *path, const char *mode);
_Bool                   pc_file_seek(FILE *f, long long at, int from);              // as fseek(), in files of any size
long long               pc_file_place(FILE *f);
_Bool                   pc_file_to_disk(FILE *f);       // written on the disk itself, not kept for later
_Bool                   pc_file_replace(const char *from, const char *to);          // at once: never half of one
_Bool                   pc_file_delete(const char *path);                           // true: it isn't there any more
void                    pc_folder_make(const char *path);
void                    pc_folder_list(const char *path, void (*each)(const char *name));

/* A work cut in parts, each on a core; back when all of them are done. pc_sdl_threads.c */
typedef void            (*pc_job)(int part, int parts, const void *data);
#define PC_MOST_PARTS   16
int                     pc_parallel_helped(void);           // percent of the parts that the other cores have done
void                    pc_parallel(pc_job to_do, const void *data);

/* The sound card */
_Bool                   pc_window_waits_first(void);    // the game has shown nothing yet
void                    pc_audio_open(void);
extern _Bool            pc_audio_live;          // a sound card asks for the samples, at its own pace
void                    pc_audio_lock(void);
void                    pc_audio_unlock(void);

/* The gamepads */
_Bool                   pc_gamepad_shakes(int gamepad);     // it can (PC_KEYBOARD: no)
/* What a button of the Saturn's is called on the screen, by what's played with: the key of the keyboard, the button of this
   gamepad (PC_KEYBOARD: none) */
const char              *pc_gamepad_key_name(int gamepad, unsigned short key);
void                    pc_gamepad_stop(void);      // the motors, as the program ends

/* The window. Full screen: one the size of the screen, with no edges (the screen's own size and rate stay as they are). Also
   Alt + Enter or F11 (a Mac: Command + F too), and Escape out of it */
void                    pc_window_open(void);
void                    pc_window_error(const char *text);  // in a box of its own (the game's window not needed)
void                    pc_window_set_full(_Bool full);
_Bool                   pc_window_is_full(void);
/* false: the window was closed. scale: the picture has so many dots for one of pc_mode, both ways */
_Bool                   pc_window_show(const unsigned int *picture, int width, int height);     // NULL: the same picture
int                     pc_window_language(void);   // of the computer, as jo_language
const char              *pc_window_locale(void);    // of the computer: "fr_FR", "pt_BR"; "": not known
void                    pc_window_show_more(const unsigned int *picture, int width, int height);  // of the same frame, at the next pc_window_present(). NULL: the same picture
void                    pc_window_present(void);
_Bool                   pc_window_follows(_Bool fast, int *refresh);    // the rhythm of its screen, more than 60 Hz only when fast. refresh: what it has, 60 when it isn't used
void                    pc_window_wait_screen(double expected);              // until the screen is refreshed
void                    pc_window_events(void);     // the controls as they are now, and the menu
void                    pc_window_quit(void);       // as if it was closed

/* pc_sdl_controls.c, for the menu. device: PC_KEYBOARD or a gamepad */
_Bool                   pc_controls_there(int device);
const char              *pc_controls_name(int device);
const char              *pc_controls_text(int device, int button);      // what presses this button of the Saturn's (pc_buttons)
#define PC_MENU_BUTTON  PC_BUTTONS      // what opens the menu, as a button more
void                    pc_controls_listen(int device, int button);     // the next thing pressed is this button; -1: no more
_Bool                   pc_controls_listening(void);
void                    pc_controls_reset(int device);
int                     pc_controls_stick(int device, int step);        // percent of the way before it is a direction; changed by step
int                     pc_controls_dead_zone(int device, int step);    // percent around the middle that is nothing
int                     pc_controls_rumble(int device, _Bool change);   // -1: it can't
const char              *pc_controls_menu_key(void);

typedef enum { PC_COLORS_NATURAL, PC_COLORS_VIVID, PC_COLORS_WARM, PC_COLORS_FILM, PC_COLORS } pc_colors_kind;     // (the last program of sdl/pc_sdl_card.c has them too)
/* pc_texts.c: a text of the menu in the language of the player */
_Bool                   pc_text_is_chinese(void);
const char              *pc_text(const char *english);

/* pc_menu.c: over the game's picture. What is pressed in it, a bit each: only as it starts, or repeated when held */
enum { PC_MENU_UP = 1, PC_MENU_DOWN = 2, PC_MENU_LEFT = 4, PC_MENU_RIGHT = 8, PC_MENU_OK = 16, PC_MENU_BACK = 32, PC_MENU_KEY = 64 };
#define PC_KEY_SCREENSHOT "F12"
#define PC_KEY_KEEP     "F5"
#define PC_KEY_GIVE_BACK "F9"
#ifdef __APPLE__                    // (a Mac keeps F11 for itself)
# define PC_KEY_FULL_SCREEN "Cmd F"
#else
# define PC_KEY_FULL_SCREEN "F11"
#endif
#define PC_MENU_ACROSS  640         // its places, whatever the dots it is drawn with
#define PC_MENU_DOWN_TO 480
/* Of the menu and of what is said over the game: ARGB (jo_pc.py: of the makefile, else found in the picture of the game). text and soft are on
   the panel, ink is on the accent */
typedef struct { unsigned int panel, accent, text, soft, ink; } pc_menu_palette;
extern const pc_menu_palette pc_menu_colors;
extern const _Bool      pc_menu_slanted;                        // its letters and its side
int                     pc_menu_aside(void);                    // places to the right, for the picture of the game to be seen beside the menu
extern _Bool            pc_menu_open;
void                    pc_menu_step(unsigned int pressed);     // each turn
extern _Bool            pc_menu_glass;                          // the window draws the slab and the bar with its effects: pc_menu_draw() gives the texts only
_Bool                   pc_menu_draw(unsigned int *to, int width, int height);  // 0xAARRGGBB, as many dots as it has on the screen. false: the same as before
void                    pc_menu_splash(unsigned int *to, int width, int height, float part);    // the name of the game, and a bar: part is 0 to 1
void                    pc_splash_read(unsigned int bytes);     // of the disc: the bar goes on
_Bool                   pc_menu_changed_picture(void);          // since the last time: it is to be drawn again
void                    pc_menu_say(const char *english, const char *detail);   // over the game, for a moment. detail: a line more, not translated, or NULL
extern _Bool            pc_menu_waits;                          // the game waits for its window to be in front: this is said too
_Bool                   pc_menu_shows(void);                    // something to draw: the menu, or its key as the game starts
/* pc_letters.c (made by Compiler/COMMON/jo_pc_letters.py): the letters of the menu. dots: how far from the outline, from
   PC_LETTER_REACH dots outside to as much inside, in PC_LETTER_LEVELS steps, as characters (pc_menu.c reads them) */
#define PC_LETTER_SIDE  40
#define PC_LETTER_EM    32          // the size of the font, in these dots
#define PC_LETTER_LEFT  4           // where a letter starts, and its baseline
#define PC_LETTER_BASELINE 31
#define PC_LETTER_REACH 3
#define PC_LETTER_LEVELS 63
#define PC_LETTER_FIRST 40          // the character of the first step; 'z' takes the place of '\\'
typedef struct { unsigned short code; unsigned char chinese, width; char dots[PC_LETTER_SIDE * PC_LETTER_SIDE + 1]; } pc_letter;
extern const pc_letter  pc_letters[];
/* What pc_menu_draw() has just drawn, in places. still: the settings of the picture, nothing moves beside them */
typedef struct { float above, below, bar_left, bar_top, bar_width, bar_height, title_x, title_y, title_width, title_height; int page, chosen; _Bool has_picture, still; } pc_menu_shape;
const pc_menu_shape     *pc_menu_shape_now(void);
_Bool                   pc_menu_strip(int n, float *top, _Bool *is_chosen);     // its texts, from the top: each goes down to the next one. false: no more
int                     pc_menu_behind(unsigned int *to, int width, int height);    // the picture of the makers, if there is one. Gives where it starts
float                   pc_menu_fine(int width, int height);    // dots of a place
/* pc_glass.c: what moves in the menu. The window draws its triangles, from the first part to the last one, then the texts */
typedef enum { PC_GLASS_FLAT, PC_GLASS_BLUR, PC_GLASS_SOFT } pc_glass_look;     // colors alone; with what is behind, blurred; with a soft spot
#define PC_GLASS_PARTS  8
typedef struct { float x, y, u, v; unsigned int color; } pc_corner;
typedef struct { pc_glass_look look; int first, count; } pc_glass_part;         // of the corners, 3 for a triangle
void                    pc_glass_close(void);                   // the menu is closed: it will come from the side again
void                    pc_glass_step(const pc_menu_shape *wanted);
float                   pc_glass_aside(void);                   // places to the right, as pc_menu_aside()
float                   pc_glass_nearer(void);                  // 1: the picture at its own size
float                   pc_glass_picture_seen(void);            // the one of the makers: 0 to 1
void                    pc_glass_strip(int n, _Bool is_chosen, float *aside, float *alpha);
const pc_corner         *pc_glass_make(float places_across, float places_down, float dot, float shift, const pc_glass_part **made, int *count);
/* pc_canvas.c: what the menu is drawn with. Everything is in places: the canvas is `down` of them high */
typedef struct { float size, bold; _Bool slanted; } pc_writing;     // bold: dots of a letter of PC_LETTER_EM, all around it
void                    pc_canvas_start(unsigned int *to, int width, int height, float dots_of_place);
void                    pc_canvas_clear(void);
void                    pc_canvas_box(float x, float y, float width, float height, unsigned int color);
void                    pc_canvas_slab(float y, float height, float right_above, float right_below, unsigned int color);   // from the left side
void                    pc_canvas_arrow(float x, float y, float side, int way_x, int way_y, unsigned int color);    // x, y: its middle
void                    pc_canvas_picture(const pc_carried_picture *picture, float left);   // over all that is on the right of left
int                     pc_canvas_width_of(const char *text, const pc_writing *how);
void                    pc_canvas_write(float x, float baseline, const char *text, float room, unsigned int color, const pc_writing *how);  // narrower if the room is too small
extern const int        pc_letter_count;

/* pc_text_letters.c (made by it too): the letters of the texts of the games, from PC_FIRST_GLYPH. Each one in its cell of 8 x 8 dots of the
   Saturn, with some room around */
#define PC_TEXT_LETTER_SIDE 56
#define PC_TEXT_LETTER_DOT 5        // a dot of the Saturn, in these ones
#define PC_TEXT_LETTER_AROUND 8     // the room around the cell
#define PC_TEXT_LETTER_REACH 4      // as PC_LETTER_REACH
extern const char       pc_text_letters[][PC_TEXT_LETTER_SIDE * PC_TEXT_LETTER_SIDE + 1];

#endif
