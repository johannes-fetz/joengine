/** @file pc.h
 *  @brief The PC build of the engine (JO_PC): what stands in for the Saturn's hardware. Included by jo/sega_saturn.h.
 *  @author alfanhui: the idea of a native PC build, and its first version (issue 123)
 *
 *  The idea: jo and the game stay as they are. They write VDP1 commands, registers and textures at the Saturn's own
 *  addresses, and the PC has real memory there (pc/pc_machine.c reserves it). Only what plain memory can't imitate is
 *  replaced: the division unit, the DMA, the waits, the disc and the pads. The chips are made in software from what jo
 *  wrote in their memory: the VDP1 (pc/pc_vdp1.c), the VDP2 (pc/pc_vdp2.c), the sound (pc/pc_sound.c).
 *  Two differences of the machines matter everywhere:
 *   - Pointers: 64 bits here. jo keeps addresses in 32 bits ints, so everything (program, stack, heap) is linked and
 *     reserved under 4 GB: the high half of an address is always 0, nothing is lost by the cast.
 *     (A Mac with Apple's processor has nothing under 4 GB: the high half is another one there, the same everywhere, put
 *     back when the program is compiled: PC_WINDOW, pc/pc_internal.h.)
 *   - Byte order: the SH-2 stores the high byte first, the PC the low one. The game and the engine are compiled so that the
 *     memory holds the same bytes as on the Saturn (Compiler/COMMON/jo_pc_saturn.py): their files, their textures, their
 *     registers are read as there, nothing has to be done in their code. The files of pc/ read them with pc/pc_saturn.h.
 */
#ifndef __JO_PC_H__
# define __JO_PC_H__

#ifdef JO_PC

# ifdef __cplusplus
#  define _Bool bool
extern "C" {
# endif

/* Options of the makefile that are about the SH-2: the functions in the low work RAM (one memory here), and the sort of the
   VDP1 commands in assembly (its C code instead) */
# undef JO_COMPILE_WITH_LOW_WORK_RAM_CODE
/** @brief The command tables of the VDP1 out of its VRAM, between it and the VDP2: 12 times more commands, and no texture has
 *  to move. A link counts commands (32 bytes) there, not 8 bytes: 16 bits reach the end of the second table */
# define JO_VDP1_TABLE_A_OFFSET             (0x140000)
# define JO_VDP1_TABLE_B_OFFSET             (0x1A0000)
# define JO_VDP1_TABLE_B_END_OFFSET         (0x200000)
# define JO_VDP1_MOST_COMMANDS              (12000)
# define JO_VDP1_LINK_SHIFT                 (5)
# ifndef JO_VDP1_MAX_COMMANDS
#  define JO_VDP1_MAX_COMMANDS              (JO_VDP1_MOST_COMMANDS)
# endif
# ifndef JO_VDP1_SORT_IN_C
#  define JO_VDP1_SORT_IN_C
# endif

/** @brief The low work RAM on the Saturn (on a PC: JO_WORK_RAM_LOW, somewhere else) */
# define JO_PC_SATURN_LOW_RAM               (0x00200000)
# define JO_PC_LOW_RAM_SIZE                 (0x100000)

/** @brief The division unit: its operands kept as written, the quotient computed when it is read (JO_SH2_QUOTIENT) */
typedef struct
{
    int                 divisor;
    int                 high;
    int                 low;
}                       __jo_pc_divider_unit;
extern __jo_pc_divider_unit __jo_pc_divider;

/** @brief 64 / 32 bits signed division, saturated when the quotient doesn't fit (as the unit of the SH7604) */
static inline int       __jo_pc_div64(const int high, const int low, const int divisor)
{
    const long long     dividend = (long long)(((unsigned long long)(unsigned int)high << 32) | (unsigned int)low);
    long long           quotient;

    if (divisor == 0 || (divisor == -1 && dividend < -0x7FFFFFFFLL))
        return ((dividend < 0) != (divisor < 0) ? (int)0x80000000 : 0x7FFFFFFF);
    quotient = dividend / divisor;
    if (quotient > 0x7FFFFFFFLL)
        return (0x7FFFFFFF);
    if (quotient < -0x80000000LL)
        return ((int)0x80000000);
    return ((int)quotient);
}

/** @brief High word of a 64 bits product (dmuls.l, sts mach) */
static inline int       __jo_pc_mulh(const int a, const int b)
{
    return ((int)(((long long)a * b) >> 32));
}

/** @brief Sum of n products on 64 bits (mac.l)
 *  @param stride From a value of b to the next
 */
static inline long long __jo_pc_mac(const int *a, const int *b, const int n, const int stride)
{
    unsigned long long  sum = 0;
    int                 i;

    for (i = 0; i < n; ++i)
        sum += (unsigned long long)((long long)a[i] * b[i * stride]);
    return ((long long)sum);
}

/** @brief Toward the light of the game (the sun), in the view (x, y, z: any length): its shadows */
void                    __jo_pc_sun(int x, int y, int z);
/** @brief Toward the light of jo_3d_light(), in the view (16.16) */
void                    __jo_pc_game_light(int x, int y, int z);
/** @brief The sun of the game on the screen, in pixels (sun.h) */
void                    __jo_pc_sun_seen(int x, int y);
/** @brief Vertices are drawn with a matrix. The one of most of them in a frame is the camera's: the scenery isn't turned
 *  @param matrix Its 4 rows (16.16): the axes X, Y (down) and Z of the object in the view, its place
 *  @param points The vertices: the same object from a frame to the next
 */
void                    __jo_pc_drawn_with(const int *matrix, const void *points, int count);
/** @brief The camera of the engine: what is drawn next is seen by it
 *  @param matrix The one of the world in the view, as __jo_pc_drawn_with()
 */
void                    __jo_pc_looks_from(const int *matrix);
/** @brief The point lights of light.h: all of them again after each start
 *  @param place In the world (16.16)
 *  @param radius How far it lights (units)
 *  @param power Its intensity (/ 256) x its brightest color (0 to 255), 0: the engine makes its shadows
 */
void                    __jo_pc_point_lights_start(void);
void                    __jo_pc_point_light(const int *place, int radius, int power);
/** @brief What is drawn from now on is the surface of a water (jo_water_draw()), or not any more
 *  @param grid The one drawn, the same from a frame to the next. NULL: not a water
 *  @param x Where the points of the mesh start, in the world (units)
 *  @param z The same
 */
void                    __jo_pc_water(const void *grid, int x, int z);
/** @brief The letters of a font of the game: where they are in the VRAM of the VDP2 (jo_vdp2_set_nbg2_8bits_font()), and each one that is a
 *         sprite (jo_font_load()): its place in the VRAM of the VDP1 */
void                    __jo_pc_text_font(int screen, const void *cells, const char *letters);
void                    __jo_pc_letter(unsigned int at, int width, int height, int letter, int first);
/** @brief What is drawn from now on is under it (the objects of water.h), or not any more */
void                    __jo_pc_under_water(_Bool on);
/** @brief How far the screen is from the eye, in pixels (16.16) */
void                    __jo_pc_projection(int distance);
/** @brief A sprite that stands in the 3D: what is given to the VDP1 for it, as __jo_pc_polygon()
 *  @param points A, B, C, D from the middle of the view, in pixels (16.16)
 *  @param middle Of the view, in the coordinates of the command
 *  @return What goes in the last field of its command
 */
unsigned int            __jo_pc_sprite(const void *points, int middle_x, int middle_y, int z);
/** @brief The same for a sprite that is drawn as on the Saturn: only how far it is
 */
unsigned int            __jo_pc_sprite_far(int z);
/** @brief The polygon that is drawn next is a mirror (jo_3d_set_mesh_environment()): what it reflects is worked out for each dot, not once for
 *  all of it
 *  @param mesh Its mesh (jo_3d_polygon_data)
 *  @param index Of the polygon in it
 *  @param axes The axes of the reflection in the space of the mesh, right and down (16.16)
 *  @param corners Its 4 vertices (jo_3d_vertex)
 *  @param address, tiles, step, size The picture it reflects: tiles x tiles pieces, as jo_3d_environment keeps them
 *  @return false: as on the Saturn (the setting reflections)
 */
_Bool                   __jo_pc_shine(const void *mesh, unsigned int index, const int axes[2][3], const void *const corners[4], unsigned int address, int tiles, unsigned int step, unsigned int size);
void                    __jo_pc_shine_end(void);
/** @brief A reflected view is drawn (jo_3d_set_mirror()): the see-through polygons of the frame are over it, a polished floor */
void                    __jo_pc_mirror(void);
/** @brief The picture is for glasses (stereo.h): the colors that each eye sees (1 red, 2 green, 4 blue), 0 and 0 without glasses
 */
void                    __jo_pc_glasses(int first_eye, int second_eye);
/** @brief The bits of the draw mode of a command (free on the VDP1) for an eye: it writes the colors of this eye only, on all its dots
 */
#define JO_PC_FIRST_EYE     (0x2000)
#define JO_PC_SECOND_EYE    (0x4000)
/** @brief Whether the eyes are drawn like that, or in a mesh as on the Saturn (the setting smooth_mesh)
 */
_Bool                   __jo_pc_whole_eyes(void);
/** @brief Whether the view turns smoothly without smooth_camera.h: the 3D is drawn again for each picture between 2 frames (the setting
 *         smooth_motion), or the screen is wide and nothing is left beside it for a slide */
_Bool                   __jo_pc_turns_smoothly(void);
/** @brief The transparency layer (transparency.h): its place in the frame buffer, and the screen of the VDP2 that shows it zoomed
 *  @param screen 0: NBG0, 1: NBG1, -1: no layer
 *  @param left First dot of the layer in a line of the frame buffer
 *  @param beside Dots of the layer drawn beside it, on both sides (a wide screen)
 *  @param scale Of the screen in the layer (256: the same size)
 *  @param scroll_x Of the screen in the layer (16.16)
 */
void                    __jo_pc_layer(int screen, int left, int beside, int scale, int scroll_x, int scroll_y);
/** @brief A lamp of the frame that is made, in the view (16.16): it lights what is around it
 *  @param radius Of its halo, in units
 *  @param intensity 256: its color
 */
void                    __jo_pc_lamp(const int place[3], int radius, int r, int g, int b, int intensity);
/** @brief The program waits for the hardware: the next VBLANK happens (window, pads, interrupt handlers, VDP1) */
void                    __jo_pc_wait_vblank(void);
/** @brief A loop waits for something (jo_cpu_pause()): after many of them, it can only be the next VBLANK: it happens */
void                    __jo_pc_pause(void);
/** @brief What a game writes to purge a line of the cache goes there (see JO_SH2_CACHE_PURGE_AREA) */
extern unsigned int     __jo_pc_purged;
/** @brief The free running timer of the CPU (clock / 32) */
unsigned short          __jo_pc_frc(void);
/** @brief Do an indirect transfer of the SCU DMA now
 *  @param table Byte count, destination, source, for each transfer
 */
void                    __jo_pc_scu_dma(const unsigned int *table);
/** @brief Do a transfer of the SCU DMA now, direct or by a table (its mode says)
 *  @param level Its registers, just written
 */
void                    __jo_pc_scu_dma_started(int level);
/** @brief Read sectors of the disc image
 *  @return false if there is no disc
 */
_Bool                   __jo_pc_read_sectors(unsigned int sector, void *buffer, unsigned int bytes);
/** @brief What is in the 2 ports, as the SMPC sends it (a multitap, a mouse, a 3D pad...)
 *  @param out Its bytes: 100 at most
 *  @return How many
 */
unsigned int            __jo_pc_peripherals(unsigned char *out);
/** @brief The game reads an analog stick: it isn't the D-pad too for a moment (pc/pc_ports.c) */
void                    __jo_pc_stick_read(void);
/** @brief The light gun of a port, 0 or 1 (the SMPC says nothing of it)
 *  @param buttons Pressed: 1
 *  @param light It sees the screen, at x, y
 *  @return false if there is none
 */
_Bool                   __jo_pc_gun(int port, unsigned short *buttons, short *x, short *y, _Bool *light);
/** @brief A PC has no beam, the light has no delay (see jo_get_input_gun_position()) */
# define JO_INPUT_GUN_DELAY_320     (0)
# define JO_INPUT_GUN_DELAY_352     (0)
/** @brief The language of the player (see jo_get_current_language()) */
int                     __jo_pc_language(void);
/** @brief The one that the game sets, until the player chooses another one (see jo_set_current_language()) */
void                    __jo_pc_set_language(int language);
/** @brief See jo_input_set_player_count() */
void                    __jo_pc_set_player_count(int count);
/** @brief Shake the gamepad of a port, 0 to 11 as jo_inputs (see jo_input_rumble(), jo_input_has_rumble()) */
_Bool                   __jo_pc_rumble(int port, int strong, int weak, int vblanks);
_Bool                   __jo_pc_has_rumble(int port);
/** @brief A count of VDP1 commands or of polygons, for a game that keeps under what the Saturn can do (it draws less then): when
 *  this program draws more than the Saturn (draw_distance, full_models), the big ones as a part of the room there is here
 */
int                     __jo_pc_commands(int count);
/** @brief How many times farther than on the Saturn things are drawn (the setting draw_distance, 1: as on the Saturn) */
int                     __jo_pc_draw_distance(void);
/** @brief The detailed models at any distance (the setting full_models) */
_Bool                   __jo_pc_full_models(void);
/** @brief Dots that the 3D has more on each side of a screen of this size (a wide screen), 0: none */
int                     __jo_pc_side(int width, int height);
/** @brief What a button of the Saturn's pad is called on what is played with (see jo_input_key_name()) */
const char              *__jo_pc_key_name(int port, unsigned short key);
/** @brief The window as big as the screen or not (see jo_core_set_full_screen()) */
_Bool                   __jo_pc_has_full_screen(void);
_Bool                   __jo_pc_is_full_screen(void);
void                    __jo_pc_set_full_screen(_Bool full);
/** @brief There is a player to quit it (see jo_core_can_quit()) */
_Bool                   __jo_pc_can_quit(void);
/** @brief The end of the program (see jo_core_quit()) */
void                    __jo_pc_quit(void);
/** @brief The date and time, as the SMPC gives them (BCD, but the month)
 *  @param clock Year (2 bytes), day of the week << 4 | month, day, hour, minute, second
 */
void                    __jo_pc_clock(unsigned char clock[7]);
/** @brief The clock of the game set, not the one of the PC (see jo_setdate())
 *  @param clock As in __jo_pc_clock()
 */
void                    __jo_pc_set_clock(const unsigned char clock[7]);
/** @brief The keys of the sound chip executed (a slot's register written with KYONEX): the slots start or stop */
void                    __jo_pc_sound_keys(void);
/** @brief How far a slot is in its sound, by the sound card
 *  @param samples_a_second The rate of its sound
 *  @return Samples since it was started, -1: nothing plays them (no sound card)
 */
int                     __jo_pc_sound_played(int slot_number, unsigned int samples_a_second);
/** @brief The register of the sound chip that tells where a slot is: up to date, for the slot written in it */
void                    __jo_pc_sound_monitor(void);
/** @brief The driver of the 68000 (JO_COMPILE_WITH_AUDIO_DRIVER_MODULE): it starts; it does now what's in its queues */
void                    __jo_pc_sound_driver_start(void);
void                    __jo_pc_sound_driver(void);
/** @brief The music tracks of the CD
 *  @param fad Where to start (0: at the start of the first track)
 *  @param repeat Times the tracks are played again (15: for ever)
 */
void                    __jo_pc_cd_play(int from, int to, unsigned int fad, int repeat);
void                    __jo_pc_cd_pause(void);
_Bool                   __jo_pc_cd_playing(unsigned int *fad);
/** @brief The DSP of the SCU (jo/dsp.h): its ports, and its program run to its end */
void                    __jo_pc_dsp_program(unsigned int at);
void                    __jo_pc_dsp_instruction(unsigned int word);
void                    __jo_pc_dsp_address(unsigned int at);
unsigned int            __jo_pc_dsp_read(void);
void                    __jo_pc_dsp_write(unsigned int word);
void                    __jo_pc_dsp_start(unsigned int first);
/** @brief An error of the engine: written on the console too */
void                    __jo_pc_log(const char *message, const char *function);

/** @brief A corner of a polygon projected on the screen: what its whole dots leave out (pc/pc_solid.c)
 *  @param xy, zc As the engine keeps it (jo_3d_vertex)
 *  @param x_part, y_part The rest: 32 bits after the point
 */
void                    __jo_pc_vertex(int xy, int zc, unsigned int x_part, unsigned int y_part);
void                    __jo_pc_vertex_behind(void);      // (one that is too near to be projected)
/** @brief A polygon just written, its 4 corners (jo_3d_vertex) in the order of the command
 *  @return A number for the last 16 bits of the command, that the VDP1 doesn't read
 */
unsigned int            __jo_pc_polygon(const void *a, const void *b, const void *c, const void *d);

/** @brief Where the middle of the view of the 3D is on the screen, in the window of now
 *  @param axis 0: x, 1: y
 */
int                     __jo_pc_window_middle(const int axis);
/** @brief The frame of the engine that is on the screen (__jo_vdp1_frame_tag()) */
unsigned int            __jo_pc_shown_frame(void);
/** @brief What the VDP2 will be with the image of the frame after it (pc/pc_vdp2.c)
 *  @param registers, turned Those of now, changed to those of then: all the registers, the 2 parameters of the rotations
 *  @return false: nothing is known
 */
_Bool                   __jo_pc_next_screens(unsigned short *registers, void *turned);

/** @brief A job for the slave CPU: started now, until its end or until it waits for something (see pc/pc_slave.c) */
void                    __jo_pc_slave_job(void (*function)(void *argument), void *argument);
/** @brief The end of the job of the slave CPU */
void                    __jo_pc_slave_finish(void);

/** @brief The compiler puts these three in the code of the game, see jo_pc_saturn.py: a loop that waits for the hardware, a write in
 *  a register */
void                    __jo_pc_loop(void);
/** @brief The same, in a loop that waits for a limited time: the job of the slave CPU goes on, or the master CPU from a job */
void                    __jo_pc_turn(void);
void                    __jo_pc_written(unsigned int at);
/** @brief A distance where the game stops to draw something by itself: farther when the player asks for it (the setting
 *  draw_distance). The engine does it for its own (jo_3d_scene_set_draw_distance(), the property draw_distance) */
# define JO_FARTHER(DISTANCE)       ((DISTANCE) * __jo_pc_draw_distance())
/** @brief In a loop that waits for a flag of the hardware */
# define JO_HARDWARE_WAIT()         __jo_pc_wait_vblank()
/** @brief After the start of a transfer by the registers of the SCU DMA */
# define JO_SCU_DMA_STARTED(LEVEL)  __jo_pc_scu_dma_started(LEVEL)
/** @brief After a write of KYONEX */
# define JO_SOUND_KEYS()            __jo_pc_sound_keys()
/** @brief Before the monitor of the sound chip is read */
# define JO_SOUND_MONITOR()         __jo_pc_sound_monitor()
/** @brief After a write in the queues of the driver of the 68000 */
# define JO_SOUND_DRIVER()          __jo_pc_sound_driver()
# ifdef __cplusplus
}
# endif

#else

/* On the Saturn, what the engine tells a PC is nothing: no code, no time */
# define JO_FARTHER(DISTANCE)               (DISTANCE)
# define JO_HARDWARE_WAIT()                 ((void)0)
# define JO_SCU_DMA_STARTED(LEVEL)          ((void)0)
# define JO_SOUND_KEYS()                    ((void)0)
# define JO_SOUND_MONITOR()                 ((void)0)
# define JO_SOUND_DRIVER()                  ((void)0)
# define __jo_pc_commands(COUNT)            (COUNT)
# define __jo_pc_full_models()              (0)
# define __jo_pc_looks_from(MATRIX)         ((void)0)
# define __jo_pc_drawn_with(MATRIX, POINTS, COUNT)  ((void)0)
# define __jo_pc_projection(DISTANCE)       ((void)0)
# define __jo_pc_game_light(X, Y, Z)        ((void)0)
# define __jo_pc_lamp(PLACE, RADIUS, R, G, B, INTENSITY)    ((void)0)
# define __jo_pc_layer(SCREEN, LEFT, BESIDE, SCALE, SCROLL_X, SCROLL_Y) ((void)0)
# define __jo_pc_water(GRID, X, Z)            ((void)0)
# define __jo_pc_text_font(SCREEN, CELLS, LETTERS)          ((void)0)
# define __jo_pc_letter(AT, WIDTH, HEIGHT, LETTER, FIRST)   ((void)0)
# define __jo_pc_under_water(ON)            ((void)0)
# define __jo_pc_glasses(FIRST_EYE, SECOND_EYE)     ((void)0)
# define __jo_pc_shine_end()                 ((void)0)
# define __jo_pc_mirror()                   ((void)0)
# define __jo_pc_stick_read()               ((void)0)
# define __jo_pc_sound_driver_start()       ((void)0)
# define __jo_pc_widen()                    ((void)0)
# define __jo_pc_widen_again()              ((void)0)

#endif

#endif
