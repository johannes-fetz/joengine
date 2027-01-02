/** @file pc_machine.c
 *  @brief The Saturn's memory map, VBLANK, DMA, disc and pad (see jo/pc.h)
 *
 *  Options of the program (all of them optional):
 *    --disc FILE        the disc image (default: game.iso beside the program, else in the current folder)
 *    --press V:KEY:N    KEY held for N VBLANKs from the VBLANK V (KEY: UP DOWN LEFT RIGHT A B C X Y Z L R START;
 *                       or UNPLUG: no pad for N VBLANKs, or RUMBLE: it shakes for N VBLANKs. With a number
 *                       before, 2A, 2UNPLUG...: this player's, up to 12)
 *    --saves DIR        the folder of the saves (default: the system's, pc_system_saves(); with --hidden: none, they're
 *                       forgotten at the end)
 *    --shot V:FILE.bmp  the picture of the VBLANK V, written in FILE
 *    --trace V          the VDP1 commands and the VDP2 registers of the VBLANK V, on the console
 *    --wav FILE         the sound written in FILE (and not heard)
 *    --refresh N        with --hidden, as if the screen had N Hz: the other pictures of a VBLANK are FILE.bmp.1.bmp, .2.bmp...
 *    --timing           how even the frames were, on the console at the end
 *    --only SCREENS     draw only these screens: S (the sprites, VDP1), R (RBG0), 0 1 2 3 (NBG0 to 3)
 *    --frames N         stop after N VBLANKs
 *    --keep V           the game kept in its file at the VBLANK V, as with F5 (with --saves)
 *    --give-back V      the game given back from it, as with F9
 *    --set NAME=VALUE   a setting for this run: full_screen, smooth_mesh, smooth_colors, draw_distance, full_models, resolution,
 *                       antialiasing, screen, volume (pc_config.c), port1, port2, players, language (pc_ports.c)
 *    --as-saturn        the picture of the Saturn, whatever the makefile chose
 *    --config FILE      the file of the settings (default: NAME.cfg beside the program; with --hidden: none)
 *    --full-screen      starts in full screen (Alt + Enter or F11 to change)
 *    --hidden           no window and no wait: as fast as it goes, the same pictures at each run
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../jo/pc.h"
#include "pc_internal.h"
#include "pc_saturn.h"

__jo_pc_divider_unit    __jo_pc_divider = {__builtin_bswap32(1), 0, 0};

/* The symbols of the linker script of the Saturn (jo.linker) that the game or the engine names */
unsigned int            _etext, _bend, _jo_work_start, _jo_work_end;

volatile unsigned int   pc_vblanks = 0;
static FILE             *disc = NULL;
static long long        disc_starts = 0;
static size_t           disc_bytes = SIZE_MAX;    // in its file
static bool             hidden = false;
static unsigned int     last_vblank = 0;    // --frames
static unsigned int     trace_vblank = 0;   // --trace
static unsigned int     keep_vblank = 0, give_back_vblank = 0;  // --keep, --give-back
static const char       *only = NULL;       // --only
static bool             to_wav = false;     // --wav
static struct { unsigned int at; const char *file; } shots[1024];
static int              shot_count = 0;
static struct { unsigned int from, to; unsigned short key; int player; } presses[256];
#define UNPLUG          1               // --press's: bits that aren't buttons
#define RUMBLE          2
static const char       *saves = NULL;      // --saves
static const char       *config = NULL;     // --config
static int              press_count = 0;

/* The Saturn's memories, at their addresses. Plain memory is enough for the registers: jo reads back what it wrote, and
   the few that the hardware changes are set below (hardware_status) */
static const struct { unsigned int address, size; const char *name; } map[] = {
    {0x06000000, 0x100000, "high Work RAM"},
    {0x08200000, 0x100000, "low Work RAM (0x00200000 on the Saturn)"},
    {0x20100000, 0x010000, "SMPC"},
    {0x20200000, 0x010000, "SH-2 registers"},
    {0x20300000, 0x010000, "SH-2 cache, used as memory"},
    {0x21000000, 0x010000, "slave CPU wake-up"},
    {0x25820000, 0x010000, "the modem (none)"},
    {0x25890000, 0x010000, "CD block"},
    {0x25A00000, 0x110000, "sound RAM and SCSP"},
    {0x25C00000, 0x110000, "VDP1 VRAM, frame buffer, registers"},
    {0x25D40000, 0x0C0000, "VDP1 command tables (JO_VDP1_TABLE_A_OFFSET, jo/pc.h)"},
    {0x25E00000, 0x190000, "VDP2 VRAM, color RAM, registers"},
    {0x25FE0000, 0x010000, "SCU"},
};

static void             fail(const char *what, const char *detail)
{
    char                text[PC_PATH + 100];

    snprintf(text, sizeof(text), "%s: %s", what, detail);
    fprintf(stderr, "PC: %s\n", text);
    if (!hidden)        // (started from Steam or a folder: nobody sees the line above)
        pc_window_error(text);
    exit(1);
}

static unsigned short   key_bit(const char *name, size_t n)
{
    static const struct { const char *name; unsigned short bit; } keys[] = {
        {"RIGHT", PC_PAD_RIGHT}, {"LEFT", PC_PAD_LEFT}, {"DOWN", PC_PAD_DOWN}, {"UP", PC_PAD_UP}, {"START", PC_PAD_START},
        {"A", PC_PAD_A}, {"C", PC_PAD_C}, {"B", PC_PAD_B}, {"R", PC_PAD_R}, {"X", PC_PAD_X}, {"Y", PC_PAD_Y}, {"Z", PC_PAD_Z},
        {"L", PC_PAD_L}, {"UNPLUG", UNPLUG}, {"RUMBLE", RUMBLE}};

    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i)
        if (strlen(keys[i].name) == n && strncmp(keys[i].name, name, n) == 0)
            return keys[i].bit;
    fail("unknown key", name);
    return 0;
}

/* The command line (the list is at the top of this file) */
static void             read_options(int argc, char **argv, const char **disc_name)
{
    for (int i = 1; i < argc; ++i)
    {
        const char *option = argv[i], *value = i + 1 < argc ? argv[i + 1] : NULL;

        if (strcmp(option, "--hidden") == 0)
        {
            hidden = true;
            continue;
        }
        if (strcmp(option, "--full-screen") == 0)
        {
            pc_set.full_screen = true;
            continue;
        }
        if (strcmp(option, "--as-saturn") == 0)
        {
            pc_config_image(PC_IMAGE_SATURN);
            continue;
        }
        if (strcmp(option, "--timing") == 0)
        {
            atexit(pc_frame_timing);
            continue;
        }
        if (value == NULL)
            fail("option without its value, or unknown", option);
        ++i;
        if (strcmp(option, "--disc") == 0)
            *disc_name = value;
        else if (strcmp(option, "--saves") == 0)
            saves = value;
        else if (strcmp(option, "--set") == 0)
        {
            if (!pc_config_set(value))
                fail("not a setting, or not a value it can have", value);
        }
        else if (strcmp(option, "--config") == 0)
            ;   // (read before the others)
        else if (strcmp(option, "--frames") == 0)
            last_vblank = (unsigned int)atoi(value);
        else if (strcmp(option, "--refresh") == 0)
            pc_frame_refresh = pc_frame_refresh_of(atoi(value));
        else if (strcmp(option, "--wav") == 0)
        {
            if (!pc_wav_open(value))
                fail("can't write", value);
            to_wav = true;
        }
        else if (strcmp(option, "--only") == 0)
            only = value;
        else if (strcmp(option, "--trace") == 0)
            trace_vblank = (unsigned int)atoi(value);
        else if (strcmp(option, "--keep") == 0)
            keep_vblank = (unsigned int)atoi(value);
        else if (strcmp(option, "--give-back") == 0)
            give_back_vblank = (unsigned int)atoi(value);
        else if (strcmp(option, "--shot") == 0 && shot_count < 1024 && strchr(value, ':'))
        {
            shots[shot_count].at = (unsigned int)atoi(value);
            shots[shot_count++].file = strchr(value, ':') + 1;
        }
        else if (strcmp(option, "--press") == 0 && press_count < 256 && strchr(value, ':'))
        {
            const char *name = strchr(value, ':') + 1, *held = strchr(name, ':');

            if (held == NULL)
                fail("--press V:KEY:N", value);
            presses[press_count].player = *name >= '1' && *name <= '9' ? atoi(name) - 1 : 0;
            name += strspn(name, "0123456789");
            presses[press_count].from = (unsigned int)atoi(value);
            presses[press_count].to = presses[press_count].from + (unsigned int)atoi(held + 1);
            presses[press_count++].key = key_bit(name, (size_t)(held - name));
        }
        else
            fail("unknown option", option);
    }
}

/* What the hardware would answer. The VDP1 here draws a whole table during the VBLANK: it has always finished */
static void             hardware_status(void)
{
    pc_put16(PC_AT(0x25D00010), 3);                                    // EDSR: ended, now and before
    pc_put16(PC_AT(0x25F8000A), PC_HEIGHT);                             // VCNT: the first line of the VBLANK
    *(volatile unsigned char *)0x20100063 = 0;                                      // SMPC: not busy
}

/* The Saturn's memories. Before all the rest: the constructors of a C++ game's global objects run before main(), and allocate */
static unsigned int     taken = 0;          // the address of the one that couldn't be there

void                    pc_machine_memories(void)
{
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); ++i)
        if (!pc_system_map(map[i].address, map[i].size))
            taken = map[i].address;
}

/* Before main() (pc_system.c calls it): the options, the disc */
void                    pc_machine_start(int argc, char **argv)
{
    const char  *disc_name = NULL;
    char        folder[PC_PATH] = "", beside[PC_PATH];
    int         on_stack;

    pc_start_done("system");
    setvbuf(stderr, NULL, _IONBF, 0);
    for (int i = 1; i < argc; ++i)      // (known first: an error in a hidden run opens no box, that would wait for a click)
    {
        hidden |= strcmp(argv[i], "--hidden") == 0;
        if (strcmp(argv[i], "--config") == 0 && i + 1 < argc)
            config = argv[i + 1];
    }
    /* jo keeps addresses in 32 bits: the program (its link options) and its stack must be in the same 4 GB */
    if ((unsigned long long)&on_stack >> 32 != PC_WINDOW || (unsigned long long)&pc_vblanks >> 32 != PC_WINDOW)
        fail("linked wrong", "the program or its stack isn't where jo's addresses can reach");
    if (taken != 0)
    {
        char            who[PC_PATH];

        pc_system_start_again(taken, who, sizeof(who));
        fail("this memory is taken", who);
    }
    pc_config_open(config, hidden);
    pc_ports_open();
    read_options(argc, argv, &disc_name);       // (after the file: the command line has the last word)
    if (saves != NULL || !hidden)
        pc_system_saves(saves, folder);
    pc_backup_open(folder);
    pc_state_open(folder);
    if (disc_name != NULL)
        disc = fopen(disc_name, "rb");
    else
    {
        /* Beside the program: Steam, or a shortcut, can start it from any folder */
        pc_system_beside("game.iso", beside);
        disc_name = beside;
        disc = pc_file_open(beside, "rb");
        if (disc == NULL)
            disc = fopen("game.iso", "rb");
    }
    if (disc == NULL && pc_disc.bytes > 0)
    {
        pc_system_program(beside);
        disc = pc_file_open(beside, "rb");
        if (disc != NULL && pc_file_seek(disc, -pc_disc.from_end, SEEK_END))
            disc_starts = pc_file_place(disc), disc_bytes = pc_disc.bytes;
        pc_system_beside("game.iso", beside);
    }
    if (disc == NULL)
        fail("The game's disc image is missing", disc_name);
    pc_cd_open(disc_name);
    hardware_status();
    pc_start_done("files");
    if (!hidden && pc_set.drawing != PC_BY_PROCESSOR)
        pc_system_warm_card();
    if (!hidden && !to_wav)
        pc_audio_open();
    pc_start_done("sound");
    if (!hidden)
    {
        pc_window_open();
        if (pc_set.full_screen)
            pc_window_set_full(true);
    }
    else
        pc_system_watch();
}

/* The handlers that jo put in the vector table (jo_core_get_vbr() gives the start of the high Work RAM) */
static void             interrupt(unsigned int vector)
{
    const unsigned int  handler = pc_get32(PC_AT(0x06000000 + vector * 4));

    if (handler != 0)
        ((void (*)(void))(unsigned long long)handler)();
}

/* The DMA registers of the SCU, 3 levels */
#define SCU_LEVEL(N)    PC_AT(0x25FE0000 + 0x20 * (unsigned int)(N))
enum { SCU_FROM = 0, SCU_TO = 4, SCU_BYTES = 8, SCU_STEP = 12, SCU_START = 16, SCU_MODE = 20 };

/* The SCU's DMA that starts at each HBLANK (the floor's fog changes a register for each line with it). The registers of a
   level: read address, write address, bytes, steps, enable, mode. Direct transfers, 32 bits read, 2 x 16 bits written */
#define VDP2_REGISTERS  0x25F80000u
#define VDP2_REGISTERS_SIZE 0x120

static bool             at_hblank(int level)
{
    const unsigned int  mode = pc_get32(SCU_LEVEL(level) + SCU_MODE);

    return (pc_get32(SCU_LEVEL(level) + SCU_START) & 0x100) && (mode & 7) == 2 && !(mode & (1 << 24));
}

_Bool                   pc_hblank_waited(void) { return at_hblank(0) || at_hblank(1) || at_hblank(2); }

pc_hblank_kind          pc_hblank(void)
{
    pc_hblank_kind      did = PC_HBLANK_NOTHING;

    for (int level = 0; level < 3; ++level)
    {
        volatile unsigned char *const r = SCU_LEVEL(level);
        const unsigned int  mode = pc_get32(r + SCU_MODE);
        unsigned int from = pc_get32(r + SCU_FROM), to = pc_get32(r + SCU_TO);

        if (!at_hblank(level))
            continue;
        to = pc_whole_address(to);
        if (to - VDP2_REGISTERS >= VDP2_REGISTERS_SIZE)
            did = PC_HBLANK_OTHER;
        else if (did == PC_HBLANK_NOTHING)
            did = PC_HBLANK_REGISTERS;
        for (unsigned int n = pc_get32(r + SCU_BYTES); n >= 4; n -= 4, from += 4, to += 4)
            pc_put32(PC_AT(to), pc_get32(PC_AT(from)));
        if (mode & (1 << 16))
            pc_put32(r + SCU_FROM, from);
        if (mode & (1 << 8))
            pc_put32(r + SCU_TO, to);
    }
    return did;
}

#define FRAME_BUFFER    0x25C80000u
#define FRAME_BUFFER_SIZE 0x40000u
static void             frame_for_game(void);

/* A transfer between the memories: what's 16 bits stays so (the pixels) */
static void             copy(unsigned int to, unsigned int from, unsigned int bytes)
{
    to = pc_whole_address(to);
    from = pc_whole_address(from);
    if (from - FRAME_BUFFER < FRAME_BUFFER_SIZE)
        frame_for_game();
    memcpy((void *)(size_t)to, (const void *)(size_t)from, bytes);
}

/* The DMA that starts when the VDP1 has finished its drawing: jo takes a part of the frame buffer with it (an image, the
   transparent layer) */
static bool             at_sprite_end(int level)
{
    const unsigned int  mode = pc_get32(SCU_LEVEL(level) + SCU_MODE);

    return (pc_get32(SCU_LEVEL(level) + SCU_START) & 0x100) && (mode & 7) == 6 && (mode & (1 << 24));
}

static void             sprite_end(void)
{
    for (int level = 0; level < 2; ++level)
        if (at_sprite_end(level))
            __jo_pc_scu_dma((const unsigned int *)PC_AT(pc_get32(SCU_LEVEL(level) + SCU_TO)));
}

/* The memories as they were before a picture was drawn. In the menu the game is stopped: a setting that changes is seen on the
   same picture, drawn again from them */
typedef struct { unsigned int at, bytes; } memory;
#define SPRITES_KEPT    (0x80000 + 0xC0000 + 0x18)
#define SCREENS_KEPT    (0x80000 + 0x1000 + VDP2_REGISTERS_SIZE + 0x60)
static const memory     of_sprites[] = {{0x25C00000, 0x80000}, {0x25C00000 + JO_VDP1_TABLE_A_OFFSET, 0xC0000}, {0x25D00000, 0x18}, {0, 0}};
static const memory     of_screens[] = {{0x25E00000, 0x80000}, {0x25F00000, 0x1000}, {VDP2_REGISTERS, VDP2_REGISTERS_SIZE}, {0x25FE0000, 0x60}, {0, 0}};
static unsigned char    kept_sprites[2][SPRITES_KEPT], kept_screens[SCREENS_KEPT];

static void             keep(unsigned char *to, const memory *m)
{
    for (; m->bytes != 0; to += m->bytes, ++m)
        memcpy(to, (const void *)(size_t)m->at, m->bytes);
}

static void             put_back(const unsigned char *from, const memory *m)
{
    for (; m->bytes != 0; from += m->bytes, ++m)
        memcpy((void *)(size_t)m->at, from, m->bytes);
}

/* The VDP1's 2 frame buffers: one is shown while the other is drawn. jo asks for the change (FBCR: 3), or lets them change
   at each VBLANK (0). What a table draws is shown from the next change: the VDP2 changes with it, so it matters. The one
   drawn is where the CPU sees it too (not the pixels of 8 bits: nobody reads them) */
static pc_vdp1_frame    buffers[2] = {{.number = 0}, {.number = 1}};
static int              shown = 0;

static int              since_change = 0, vblanks_shown = 1;     // of the frame on the screen; of the one before it

#define A_LITTLE        0.001       // of a VBLANK
#define MOST_VBLANKS    4           // for a frame: slower, nothing is made between them

/* What is shown until the next frame: this one, then the pictures between them (pc_between.c), one for each refresh of the screen, or for
   one in 2, in 3... when they would be too many */
static double           between_times[PC_MOST_BETWEEN];     // in VBLANKs, from the first one of the frame

static int              between_for(int vblanks)
{
    int                 count, refresh;

    if (!pc_set.smooth_motion || vblanks < 1 || vblanks > MOST_VBLANKS)
        return 0;
    for (int one_in = 1; ; ++one_in)
    {
        count = refresh = 0;
        for (int i = 0; i < vblanks; ++i)
            for (int k = 0; k < pc_frame_pictures(pc_vblanks + (unsigned int)i); ++k, ++refresh)
            {
                const double time = i + pc_frame_picture_time(pc_vblanks + (unsigned int)i, k);

                if (time <= 0 || refresh % one_in != 0)
                    continue;
                if (count < PC_MOST_BETWEEN)
                {
                    between_times[count] = time;
                    pc_between_parts[count] = (float)(time / vblanks);
                }
                ++count;
            }
        if (count <= PC_MOST_BETWEEN)
            return count;
    }
}

static const pc_vdp1_frame *shown_now(const pc_vdp1_frame *frame, int picture_of_vblank, float *part)
{
    static pc_vdp1_frame between;
    const pc_vdp1_frame *next = &buffers[shown ^ 1];
    const double        time = since_change + pc_frame_picture_time(pc_vblanks, picture_of_vblank) + A_LITTLE;
    int                 n = 0;

    while (n < pc_between_count && between_times[n] <= time)
        ++n;
    if (n == 0 || !frame->on_card || !next->on_card || pc_menu_open || frame->width != next->width || frame->height != next->height ||
        !pc_vdp2_moves_between())
        return frame;
    *part = pc_between_parts[n - 1];
    between = *next;
    between.number = PC_FIRST_BETWEEN + n - 1;
    return &between;
}

/* What is drawn again: with the memories as they were then */
static void             draw_again(int which)
{
    static unsigned char now[SPRITES_KEPT];

    keep(now, of_sprites);
    put_back(kept_sprites[which], of_sprites);
    pc_vdp1_draw(&buffers[which], true);
    put_back(now, of_sprites);
}

#define FRAME_WIDTH     512
#define FRAME_HEIGHT    256

/* Where the game sees it */
static void             copy_frame(int part, int parts, const void *data)
{
    const pc_vdp1_frame * const from = data;
    const pc_vdp1_pixel * const first = from->dots + from->scale / 2 * from->stride + from->scale / 2;

    for (unsigned int y = FRAME_HEIGHT * (unsigned int)part / (unsigned int)parts; y < FRAME_HEIGHT * (unsigned int)(part + 1) / (unsigned int)parts; ++y)
        for (unsigned int x = 0; x < FRAME_WIDTH; ++x)
            pc_put16(PC_AT(FRAME_BUFFER + (y * FRAME_WIDTH + x) * 2), first[(y * (unsigned int)from->stride + x) * (unsigned int)from->scale].pixel);
}

static void             frame_for_game(void)
{
    if (buffers[shown ^ 1].drawn && !buffers[shown ^ 1].whole)
    {
        draw_again(shown ^ 1);
        pc_parallel(copy_frame, &buffers[shown ^ 1]);
    }
}

/* The processor has to draw what the card draws only for a game that looks at it: by itself, by a DMA at the end of the drawing, or the
   engine when a screen mode starts (how fast the frame buffer is erased) */
#define LOOKS_AT_FIRST  120         // VBLANKs

static bool             is_looked_at(void)
{
    static pc_screen_mode mode;
    static unsigned int since = 0;

    if (memcmp(&mode, &pc_mode, sizeof(mode)) != 0)
        since = pc_vblanks;
    mode = pc_mode;
    if (pc_reads_frame || pc_vblanks - since < LOOKS_AT_FIRST)
        return true;
    for (int level = 0; level < 2; ++level)
        if (at_sprite_end(level))
            return true;
    return false;
}

static const pc_vdp1_frame *vdp1_frame(void)
{
    volatile unsigned char *const fbcr = PC_AT(0x25D00002);
    const unsigned int      change = pc_get16(fbcr) & 3;

    if (change == 3 || change == 0)
    {
        if (change != 0)
            pc_put16(fbcr, 2);         // (done, once)
        shown ^= 1;
        vblanks_shown = since_change;
        since_change = 0;
        pc_between_wanted = between_for(vblanks_shown);
        keep(kept_sprites[shown ^ 1], of_sprites);
        pc_vdp1_draw(&buffers[shown ^ 1], is_looked_at());
        if (buffers[shown ^ 1].whole && !buffers[shown ^ 1].bytes && !buffers[shown ^ 1].dense)
            pc_parallel(copy_frame, &buffers[shown ^ 1]);
        sprite_end();
    }
    pc_vdp1_empty(&buffers[shown]);
    return &buffers[shown];
}

/* The game given back is somewhere else at once: what is between the frame before and its first one, or drawn from what the engine had
   said of its polygons, means nothing. The old picture stays until 2 frames are whole */
#define FRAMES_HIDDEN   2
#define LONGEST_HIDDEN  12          // VBLANKs: it can show the same frame for long
static int              hidden_frames = 0, hidden_vblanks = 0;

static bool             is_hidden(void)
{
    if (hidden_vblanks == 0)
        return false;
    --hidden_vblanks;
    if (since_change == 0)
        --hidden_frames;
    if (hidden_frames < 0)
        hidden_vblanks = 0;
    return hidden_vblanks > 0;
}

void                    pc_machine_given_back(void)
{
    pc_vdp2_mode();
    draw_again(0);
    draw_again(1);
    hidden_frames = FRAMES_HIDDEN;
    hidden_vblanks = LONGEST_HIDDEN;
}

double                  pc_drawing_time = 0;
static unsigned int     picture[PC_MOST_PLAIN * PC_MOST_SCALE * PC_MOST_SCALE];    // (the fine modes: never bigger)

const unsigned int      *pc_picture_again(int *width, int *height)
{
    static unsigned char screens_now[SCREENS_KEPT];
    int                 samples;

    keep(screens_now, of_screens);
    put_back(kept_screens, of_screens);
    if (buffers[shown].drawn)
        draw_again(shown);
    pc_vdp2_draw(&buffers[shown], 0, picture, only);
    put_back(screens_now, of_screens);
    *width = pc_mode.width * pc_vdp2_scale(&samples);
    *height = pc_mode.height * pc_vdp2_scale(&samples);
    return picture;
}

static void             write_shots(int number, int scale)
{
    char                name[1024];

    for (int i = 0; i < shot_count; ++i)
        if (shots[i].at == pc_vblanks)
        {
            snprintf(name, sizeof(name), number > 0 ? "%s.%d.bmp" : "%s", shots[i].file, number);
            pc_card_bring(picture);
            pc_write_bmp(name, picture, pc_mode.width * scale, pc_mode.height * scale);
            fprintf(stderr, "PC: VBLANK %u: %s, %s\n", pc_vblanks, name, pc_vdp1_report());
        }
}

/* A screen faster than 60 Hz: the other pictures of this 1/60 s, for what moves. The game knows nothing of it */
static void             show_more(const pc_vdp1_frame *sprites, int shown_number)
{
    int                 samples, scale, number = shown_number;

    for (int i = 1; i < pc_frame_pictures(pc_vblanks) && !pc_menu_open; ++i)
    {
        const double    started = pc_milliseconds();
        float           part = 0;
        const pc_vdp1_frame *next = shown_now(sprites, i, &part);
        const bool      moves = next->number != number;

        if (!hidden)
            pc_frame_picture(i);
        number = next->number;
        if (moves)
            pc_vdp2_draw(next, part, picture, only);
        scale = pc_vdp2_scale(&samples);
        if (!hidden)
            pc_window_show_more(moves ? picture : NULL, pc_mode.width * scale, pc_mode.height * scale);
        else
            write_shots(i, scale);
        pc_drawing_time += pc_milliseconds() - started;
    }
}

/* All that happens in 1/60 s, in the Saturn's order: the interrupts (the game's work is given to the VDP1), the VDP1's drawing,
   then the picture. jo comes here from each loop that waits for the hardware: nothing moves in between */
void                    __jo_pc_wait_vblank(void)
{
    const pc_vdp1_frame *frame, *sprites;
    int                 number;
    int                 scale, samples;
    double              started, drawn;
    float               part = 0;       // of the way to the next frame
    bool                old_picture;

    if (pc_slave_turn())
        return;
    ++pc_vblanks;
    if (!hidden)
    {
        if (!pc_window_waits_first() || pc_sound_plays())     // (nothing seen nor heard yet: no reason to wait for a clock)
            pc_frame_wait();
        pc_window_events();
    }
    if (pc_vblanks == keep_vblank || pc_vblanks == give_back_vblank)
        pc_state_ask(pc_vblanks == keep_vblank ? PC_STATE_KEEP : PC_STATE_GIVE_BACK);
    pc_state_turn();
    interrupt(0x40);        // VBLANK-IN: jo gives the last command table to the VDP1
    interrupt(0x41);        // VBLANK-OUT
    pc_vdp1_trace = trace_vblank != 0 && pc_vblanks == trace_vblank;
    pc_vdp2_mode();
    started = pc_milliseconds();
    frame = vdp1_frame();
    old_picture = is_hidden();
    if (!old_picture && frame->drawn && !frame->whole && pc_vdp2_needs_dots(frame))
        draw_again(shown);
    sprites = shown_now(frame, 0, &part);
    number = sprites->number;
    drawn = pc_milliseconds() - started;
    if (pc_vdp1_trace)
        pc_vdp2_trace();
    /* The lines of the VBLANK left, then the picture: 263 lines (NTSC) */
    for (int i = pc_mode.height >> pc_mode.interlace; i < 263; ++i)
        pc_hblank();
    if (pc_menu_open)
        keep(kept_screens, of_screens);
    started = pc_milliseconds();
    if (pc_vblanks == 1)
        pc_start_done("game");
    if (!old_picture)
        pc_vdp2_draw(sprites, part, picture, only);
    if (pc_vblanks == 1)
        pc_start_done("first drawing");
    scale = pc_vdp2_scale(&samples);
    pc_drawing_time = drawn + pc_milliseconds() - started;
    pc_wav_vblank();
    hardware_status();
    if (!hidden && !pc_window_show(old_picture ? NULL : picture, pc_mode.width * scale, pc_mode.height * scale))
        exit(0);
    write_shots(0, scale);
    if (!old_picture)
        show_more(frame, number);
    ++since_change;
    if (last_vblank != 0 && pc_vblanks >= last_vblank)
        exit(0);
}

unsigned int            __jo_pc_purged;

/* 26.87 MHz / 32: 13994 ticks a VBLANK (28.64 MHz in the modes of 352 and 704 dots: 14912). Between two of them, the time
   that has really passed on this computer: what jo's profiler shows. In a hidden run it stays at the VBLANK's: the same at
   each run */
unsigned short          __jo_pc_frc(void)
{
    static unsigned int counted = 0, at = 0;    // (the ticks up to the last VBLANK)
    const unsigned int  ticks = pc_get32(PC_AT(0x06000324)) ? 14912 : 13994;
    double              since;

    at += (pc_vblanks - counted) * ticks;
    counted = pc_vblanks;
    if (hidden)
        return (unsigned short)at;
    since = (pc_milliseconds() - pc_frame_started()) * PC_VBLANKS_A_SECOND / 1000;
    return (unsigned short)(at + (since <= 0 ? 0 : since >= 1 ? ticks - 1 : (unsigned int)(since * ticks)));
}

void                    __jo_pc_scu_dma(const unsigned int *t)
{
    for (;; t += 3)
    {
        const unsigned int last = pc_get32(t + 2);     // (the source, and in the top bit: the last transfer)

        copy(pc_get32(t + 1), last & 0x7FFFFFFFu, pc_get32(t));
        if (last & 0x80000000u)
            return;
    }
}

/* (the registers of a level: read address, write address (or a table's), bytes, the step, start, the mode) */
void                    __jo_pc_scu_dma_started(int level)
{
    volatile unsigned char *const r = SCU_LEVEL(level);

    if (pc_get32(r + SCU_MODE) & 1u << 24)
        __jo_pc_scu_dma((const unsigned int *)PC_AT(pc_get32(r + SCU_TO)));
    else
        copy(pc_get32(r + SCU_TO), pc_get32(r + SCU_FROM), pc_get32(r + SCU_BYTES));
}

_Bool                   __jo_pc_read_sectors(unsigned int sector, void *buffer, unsigned int bytes)
{
    const size_t        at = (size_t)sector * PC_SECTOR;
    size_t              n = at >= disc_bytes ? 0 : disc_bytes - at < bytes ? disc_bytes - at : bytes;

    if (!pc_file_seek(disc, disc_starts + (long long)at, SEEK_SET))
        return false;
    n = fread(buffer, 1, n, disc);
    memset((char *)buffer + n, 0, bytes - n);
    pc_splash_read(bytes);
    return n > 0 || bytes == 0;
}

/* A hidden run: the keyboard and the gamepads are what --press says, a gamepad for each player */
/* (a hidden run is often on a computer without a graphics card: only what is looked at is drawn as by a card) */
#define BEFORE_A_SHOT   16

_Bool                   pc_shot_near(void)
{
    for (int i = 0; i < shot_count; ++i)
        if (shots[i].at >= pc_vblanks && shots[i].at - pc_vblanks < BEFORE_A_SHOT)
            return true;
    return !hidden;
}

_Bool                   pc_device_script(void)
{
    return hidden;
}

static void             scripted(int who, pc_device *d)
{
    memset(d, 0, sizeof(*d));
    for (int i = 0; i < press_count; ++i)
        d->there |= who >= 0 && presses[i].player >= who;
    d->there |= who == 0;
    d->keys = true;
    for (int i = 0; i < press_count; ++i)
        if (presses[i].player == who && pc_vblanks >= presses[i].from && pc_vblanks < presses[i].to)
            d->buttons |= presses[i].key;
    if (d->buttons & UNPLUG)
        d->there = false;
    if ((d->buttons & RUMBLE) && !hidden)
        __jo_pc_rumble(who * PC_SLOTS / 2, 255, 255, 1);
    d->buttons &= (unsigned short)~(UNPLUG | RUMBLE);
    d->plain = d->buttons;
}

void                    pc_device_read(int who, pc_device *d)
{
    pc_device           more;

    if (hidden)
    {
        scripted(who, d);
        return;
    }
    pc_controls_read(who, d);
    if (who == PC_KEYBOARD)
    {
        scripted(0, &more);
        d->buttons |= more.buttons;
        d->plain |= more.plain;
    }
}

int                     __jo_pc_draw_distance(void)
{
    return pc_set.draw_distance;
}

int                     pc_side = 0;
#define WIDER           6           // 16 / 9 for a TV of 4 / 3: a sixth of its width more, on each side

int                     __jo_pc_side(int width, int height)
{
    pc_side = pc_set.wide && pc_set.precise_3d && width <= 352 && height <= 256 && pc_set.drawing != PC_BY_PROCESSOR ? width / WIDER : 0;
    return pc_side;
}

pc_layer_place          pc_layer = {.screen = -1};

void                    __jo_pc_layer(int screen, int left, int beside, int scale, int scroll_x, int scroll_y)
{
    const float         whole = 65536.0f;

    const float         bigger = scale > 0 ? 256.0f / (float)scale : 1;

    pc_layer = (pc_layer_place){screen, left - beside, (float)left + (float)scroll_x / whole - (float)pc_side / bigger, (float)scroll_y / whole, bigger};
}

unsigned char           pc_eyes[2] = {0, 0};
_Bool                   pc_no_light = false;

void                    __jo_pc_glasses(int first_eye, int second_eye)
{
    pc_eyes[0] = (unsigned char)first_eye;
    pc_eyes[1] = (unsigned char)second_eye;
    pc_no_light = first_eye != 0 || second_eye != 0;
}

_Bool                   __jo_pc_whole_eyes(void) { return pc_set.smooth_mesh; }
_Bool                   __jo_pc_turns_smoothly(void) { return pc_set.wide || (pc_set.smooth_motion && pc_set.precise_3d && pc_card_there()); }

#define SATURN_COMMANDS 1000
#define AS_COUNTED      500         // up to there it is the count itself: some games show it, or check it

int                     __jo_pc_commands(int count)
{
    if (count <= AS_COUNTED || (pc_set.draw_distance <= 1 && !pc_set.full_models))
        return count;
    return AS_COUNTED + (count - AS_COUNTED) * (SATURN_COMMANDS - AS_COUNTED) / (JO_VDP1_MOST_COMMANDS - AS_COUNTED);
}

_Bool                   __jo_pc_full_models(void)
{
    return pc_set.full_models;
}

_Bool                   __jo_pc_has_full_screen(void)
{
    return !hidden;
}

_Bool                   __jo_pc_is_full_screen(void)
{
    return !hidden && pc_window_is_full();
}

void                    __jo_pc_set_full_screen(_Bool full)
{
    if (!hidden)
    {
        pc_window_set_full(full);
        pc_config_full_screen(pc_window_is_full());
    }
}

_Bool                   __jo_pc_can_quit(void)
{
    return !hidden;
}

/* (as when the window's closed: what atexit() was given is done, the gamepad's motors stopped) */
void                    __jo_pc_quit(void)
{
    exit(0);
}

#define FIRST_YEAR      1980
#define LAST_YEAR       2099
#define MINUTE          60          // in seconds
static long long        clock_ahead;    // seconds that the clock of the game has more than the one of the PC

void                    pc_machine_state(void)
{
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); ++i)
        pc_state_part((void *)PC_AT(map[i].address), map[i].size);
    pc_state_part(kept_sprites, sizeof(kept_sprites));
    pc_state_part(&shown, sizeof(shown));
    pc_state_part(&since_change, sizeof(since_change));
    pc_state_part(&vblanks_shown, sizeof(vblanks_shown));
    pc_state_part(&pc_side, sizeof(pc_side));
    pc_state_part(&pc_layer, sizeof(pc_layer));
    pc_state_part(pc_eyes, sizeof(pc_eyes));
    pc_state_part(&pc_no_light, sizeof(pc_no_light));
    pc_state_part(&clock_ahead, sizeof(clock_ahead));
}

/* The clock of the PC, in seconds since the start of 1980 (hidden: always the same moment, as jo's random numbers start from it) */
static long long        seconds_of_pc(void)
{
    int                 t[7] = {2026, 1, 1, 4, 12, 0, 0};   // year, month, day, day of the week, hour, minute, second
    pc_date             d;

    if (!hidden)
        pc_system_clock(t);
    d = (pc_date){(unsigned char)(t[0] - FIRST_YEAR), (unsigned char)t[1], (unsigned char)t[2], (unsigned char)t[4], (unsigned char)t[5], 0};
    return (long long)pc_minutes_of(&d) * MINUTE + t[6];
}

void                    __jo_pc_clock(unsigned char clock[7])
{
    const long long     seconds = seconds_of_pc() + clock_ahead;
    pc_date             d;

    pc_date_of((unsigned int)(seconds / MINUTE), &d);
#define BCD(N) ((unsigned char)(((N) / 10 % 10) << 4 | (N) % 10))
#define NOT_BCD(N) (((N) >> 4) * 10 + ((N) & 15))
    clock[0] = BCD((FIRST_YEAR + d.year) / 100);
    clock[1] = BCD(FIRST_YEAR + d.year);
    clock[2] = (unsigned char)(d.week << 4 | d.month);
    clock[3] = BCD(d.day);
    clock[4] = BCD(d.hour);
    clock[5] = BCD(d.minute);
    clock[6] = BCD((int)(seconds % MINUTE));
}

void                    __jo_pc_set_clock(const unsigned char clock[7])
{
    const int           year = NOT_BCD(clock[0]) * 100 + NOT_BCD(clock[1]);
    pc_date             d = {(unsigned char)(year - FIRST_YEAR), clock[2] & 15, (unsigned char)NOT_BCD(clock[3]), (unsigned char)NOT_BCD(clock[4]),
                             (unsigned char)NOT_BCD(clock[5]), 0};

    if (year >= FIRST_YEAR && year <= LAST_YEAR && d.day > 0)
        clock_ahead = (long long)pc_minutes_of(&d) * MINUTE + NOT_BCD(clock[6]) - seconds_of_pc();
}

void                    __jo_pc_log(const char *message, const char *function)
{
    fprintf(stderr, "JO ERROR (VBLANK %u, %s): %s\n", pc_vblanks, function ? function : "?", message);
}

/* The game itself has written in a register of the hardware: what starts something is done now (the engine says it by itself) */
void                    __jo_pc_written(unsigned int at)
{
    const unsigned int  scu = at - 0x25FE0000, slot = at - 0x25B00000;

    if (scu < 3 * 0x20 && scu % 0x20 == SCU_START)
    {
        const unsigned int start = pc_get32(PC_AT(at)), mode = pc_get32(SCU_LEVEL(scu / 0x20) + SCU_MODE);

        if ((start & 0x101) == 0x101 && (mode & 7) == 7)
            __jo_pc_scu_dma_started((int)(scu / 0x20));
    }
    else if (slot < 32 * 0x20 && slot % 0x20 == 0 && (pc_get16(PC_AT(at)) & 0x1000))
        __jo_pc_sound_keys();
}
