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
/** @file core.h
 *  @author Johannes Fetz
 *
 *  @brief Jo Engine core function prototypes
 *  @bug No known bugs.
 */

#ifndef __JO_CORE_H__
# define __JO_CORE_H__

#ifdef __cplusplus
extern "C" {
#endif

#ifdef JO_DEBUG

/** @brief Error handling (Internal usage)
 *  @warning MC Hammer: don't touch this
 */
extern char		__jo_last_error[JO_PRINTF_BUF_SIZE];
/** @brief The message formatted, then __jo_core_error() (Internal usage): one call at each of the hundreds of
 *  jo_core_error() (the formatting at each of them was about 4 KB of code), out of the hot code (cold) */
void    __jo_core_errorf(const char *function, const char *format, ...) __attribute__((cold, noinline));
# define jo_core_error(...)		__jo_core_errorf(__FUNCTION__, __VA_ARGS__)

/** @brief Check an index given to a function of the engine (Internal usage, JO_DEBUG)
 *  @param INDEX Index (int)
 *  @param COUNT Size of the table: the index must be in [0, COUNT)
 *  @param WHAT What the index is (a string, in the error)
 *  @return true with the error (in the function that uses it) if it is not
 */
# define __JO_INDEX_IS_WRONG(INDEX, COUNT, WHAT) \
    ((unsigned int)(INDEX) >= (unsigned int)(COUNT) && \
     (jo_core_error("Wrong %s: %d (max=%d)", (WHAT), (int)(INDEX), (int)(COUNT) - 1), true))

#endif

/** @brief Jo Engine version: the year, then the revision of the engine in this year. Plain numbers (no parentheses):
 *  JO_ENGINE_VERSION_STRING is made of them */
# define JO_ENGINE_VERSION_YEAR         2026
# define JO_ENGINE_VERSION_REVISION     15
/** @brief Jo Engine version as one number, for the tests of a game that builds with several versions:
 *  year x 1000 + revision (2026015)
 *  @code
 *  #if JO_ENGINE_VERSION_NUMBER >= 2026013
 *      jo_3d_scene_draw(time);
 *  #endif
 *  @endcode
 */
# define JO_ENGINE_VERSION_NUMBER       (JO_ENGINE_VERSION_YEAR * 1000 + JO_ENGINE_VERSION_REVISION)
# define __JO_ENGINE_VERSION_TEXT(X)    #X
# define __JO_ENGINE_VERSION_PART(X)    __JO_ENGINE_VERSION_TEXT(X)
/** @brief Jo Engine version as a text: "2026.15" */
# define JO_ENGINE_VERSION_STRING       __JO_ENGINE_VERSION_PART(JO_ENGINE_VERSION_YEAR) "." __JO_ENGINE_VERSION_PART(JO_ENGINE_VERSION_REVISION)
/** @brief The mark of the version in the program of a game ("Jo Engine 2026.15"): search game.bin, game.iso or cd/0.bin
 *  for "Jo Engine " to know the version a game was built with */
# define JO_ENGINE_VERSION_MARK         "Jo Engine " JO_ENGINE_VERSION_STRING
/** @brief Jo Engine version as year.revision (kept for the games that read it; a floating point number: not for the tests of
 *  the preprocessor and not in the code of a game, see JO_ENGINE_VERSION_NUMBER and JO_ENGINE_VERSION_STRING) */
# define JO_ENGINE_VERSION  (2026.15)

/** @brief The version of the engine a game was built with (an about screen, a bug report, a save)
 *  @return JO_ENGINE_VERSION_STRING: "2026.15"
 *  @remarks The same text is in the program after "Jo Engine " (see JO_ENGINE_VERSION_MARK) and on the error screens
 */
const char      *jo_core_get_engine_version(void);

/*
** TYPEDEFS
*/
/** @brief Function prototype for jo_core_add_callback() */
typedef void	(*jo_event_callback)(void);

#ifdef JO_PC
# define interrupt_handler      used
#endif
/** @brief Function prototype for interrupt handlers (Internal usage) */
typedef void	(*jo_interrupt_handler)(void);

#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT

/** @brief Function prototype for jo_core_exec_on_slave() */
typedef void	(*jo_slave_callback)(void);

#endif

/** @brief The entry point of the game: defined by the game, called by the engine (C linkage: a game in C++ defines it
 *  after including jo/jo.h, without extern "C")
 */
void	jo_main(void);

/** @brief Init the engine
 *  @param back_color Default background color (colors.h)
 *  @warning Must be the first function called in jo_main()
 *  @remarks With JO_DEBUG, a NULL pointer trap of the master CPU (its user break controller) stops each data access to
 *  the first 4 KB of the memory after this call: the error screen shows the PC (the instruction after the access) and the
 *  PR (return address of its function), to find in the map file. The emulators (Mednafen, Yabause) do not emulate it
 *  @remarks With JO_DEBUG and the printf module, a CPU exception of the master or the slave CPU (an illegal instruction, an illegal instruction
 *  after a delayed branch, an address error of the CPU: a 16 or 32 bits access to an unaligned address, or of its DMA
 *  controller) shows an error screen with the registers of the CPU (PC, PR, SR, R0 to R15...) and the code at the PC, to
 *  find in the map file. The PC is the illegal instruction, the destination of the branch (illegal slot instruction), or
 *  an instruction after the access (address error). The program stops there: the console must be reset (the handler of
 *  jo_core_set_error_handler() is not called)
 */
void	jo_core_init(const jo_color back_color);

/** @brief Run the game
 *  @warning Must be the last function called in jo_main()
 */
void	jo_core_run(void);

/** @brief Run one frame of jo_core_run(): the callbacks (jo_core_add_callback(), the slave callbacks), then the sprites
 *  and the 3D sent to the VDP1 and the wait for the VBLANK
 *  @remarks For a game with its own main loop (a port of a game of another platform): instead of jo_core_run()
 *  @code
 *  while (game_running())
 *  {
 *      game_update_and_draw();
 *      jo_core_run_frame();
 *  }
 *  @endcode
 *  @remarks The same frame as jo_core_run() (its rate: JO_FRAMERATE, the pads read, the VDP2 changes of the frame with its
 *  image): jo_core_run() calls it in a loop. Never in a callback
 */
void	jo_core_run_frame(void);

/** @brief Add a callback during VBLANK interruption
 *  @param callback Function name with no parameters and no return value
 *  @return VBLANK Event Id (useful for jo_core_remove_vblank_callback())
 */
int     jo_core_add_vblank_callback(const jo_event_callback callback);

/** @brief Remove a callback during VBLANK interruption
 *  @param vblank_event_id Value returned by jo_core_add_vblank_callback()
 */
void    jo_core_remove_vblank_callback(const int vblank_event_id);

/** @brief Add a callback in the game loop on main CPU
 *  @param callback Function name with no parameters and no return value
 *  @remarks The callbacks run in the order they were added, once per frame. A frame of jo_core_run(): the storyboards, the
 *  start of the callbacks of the slave CPU, the music and the reads of the CD in the background, the callbacks of the
 *  master CPU, the wait for the slave CPU, then the end of the frame (the VDP1 draws the commands, the VBLANK)
 *  @warning Must be called before jo_core_run()
 *  @return Event Id (useful for jo_core_remove_callback())
 */
int     jo_core_add_callback(const jo_event_callback callback);

/** @brief Remove a callback in the game loop from on main CPU
 *  @param event_id Value returned by jo_core_add_callback()
 */
void    jo_core_remove_callback(const int event_id);

#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT

/** @brief Add a callback in the game loop on slave CPU
 *  @param callback Function name with no parameters and no return value
 *  @warning Must be called before jo_core_run()
 *  @return Event Id (useful for jo_core_remove_slave_callback())
 */
int     jo_core_add_slave_callback(const jo_event_callback callback);

/** @brief Remove a callback in the game loop from on slave CPU
 *  @param event_id Value returned by jo_core_add_slave_callback()
 *  @remarks Called while the slave CPU runs its callbacks (from a callback of either CPU), the callback is removed
 *  after they are done
 */
void    jo_core_remove_slave_callback(const int event_id);

#endif

/** @brief Add a callback when A+B+C+Start is pressed on the first control pad (called at each frame while they are pressed)
 *  @param callback Function name with no parameters and no return value (JO_NULL: back to the multiplayer screen of the
 *  BIOS, see jo_core_exit_to_multiplayer())
 */
void    jo_core_set_restart_game_callback(const jo_event_callback callback);

/** @brief Add a callback when the tray of the CD is opened
 *  @param callback Function name with no parameters and no return value (JO_NULL, by default: back to the multiplayer
 *  screen of the BIOS, see jo_core_exit_to_multiplayer())
 */
void    jo_core_set_cd_tray_open_callback(const jo_event_callback callback);

/** @brief Return to the boot menu
 */
void    jo_goto_boot_menu(void);

#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT

/** @brief Execute a callback on the slave CPU
 *  @param callback Function name with no parameters and no return value
 *  @remarks The callback is added to the jobs of the slave CPU: the master CPU doesn't wait (unless 8 jobs are waiting).
 *           The slave CPU may first finish a job of the engine (the VDP1 commands of the previous frame are sorted and
 *           copied by the slave CPU, see JO_COMPILE_WITH_DUAL_CPU_SUPPORT)
 *  @remarks If the slave CPU didn't start, the callback is executed on the master CPU
 */
void    jo_core_exec_on_slave(jo_slave_callback callback);

/** @brief Wait until all the callbacks given to jo_core_exec_on_slave() are completed
 *  @remarks Then the master CPU can read the data written by the slave CPU (its cache is purged)
 */
void    jo_core_wait_for_slave(void);

/** @brief Balance of the CPUs in the last frame (between the 2 last calls of jo_core_wait_for_slave())
 *  @return Microseconds the slave CPU spent waiting for a job (it can take more work), negative: microseconds the
 *  master CPU waited for the slave CPU in jo_core_wait_for_slave() (the slave CPU has too much work)
 *  @remarks To move the drawing of some objects from a CPU to the other: the frame takes the time of the slowest CPU
 */
int     jo_core_slave_idle_time(void);

/** @brief The time the master CPU waited for the slave CPU in the last jo_core_wait_for_slave()
 *  @return Microseconds (0: the slave CPU was done first)
 *  @remarks With several jobs of the slave CPU per frame (a split screen: a view after the other), the balance of each
 *  one: jo_core_slave_idle_time() also counts the time the slave CPU waited before the job (the master CPU prepared it)
 */
int     jo_core_master_wait_time(void);

/** @brief A share of the work of a frame given to the slave CPU (the first objects of a list drawn by it, the others by the
 *  master CPU), moved frame after frame from the balance of the CPUs (see jo_core_balance_share()) */
typedef struct
{
    /** @brief What the slave CPU takes (items) */
    int     share;
    /** @brief Frames since its last move (Internal usage) */
    int     calm;
}           jo_core_balance;

/** @brief Move the share of the slave CPU from the balance of the CPUs in the frame that ends (jo_core_master_wait_time(),
 *  jo_core_slave_idle_time()): one item less when the master CPU waited for it, one more when it waited for its work, then
 *  nothing for a few frames (the measures follow)
 *  @param balance The share (zeroed before the first call: the slave CPU starts with nothing, or its share set by the game)
 *  @param max The most items the slave CPU can take
 *  @return The share of the next frame (0 to max)
 *  @remarks Call it once per frame, after jo_core_wait_for_slave()
 */
int     jo_core_balance_share(jo_core_balance * const balance, const int max);

/** @brief Function of a job of the slave CPU (Internal usage) */
typedef void	(*jo_slave_job_function)(void *argument);

#endif

/** @brief The work of jo_core_split_rows() on rows (lines of a picture, lines of blocks, any list of items)
 *  @param first_row First row
 *  @param end_row Row after the last one (first_row == end_row: no row)
 *  @param data The data given to jo_core_split_rows()
 */
typedef void	(*jo_core_rows_function)(const int first_row, const int end_row, void *data);

/** @brief A work shared by the 2 CPUs (see jo_core_split_rows()): keep it from a call to the next (zeroed at the start: the
 *  first split is the half) */
typedef struct
{
    /** @brief Part of the rows given to the master CPU (x 65536, 0: the half), learned at each call */
    unsigned int            master_share;
    /** @brief The time of each CPU on its rows at the last call (ticks of its free running timer: 32 cycles) */
    unsigned int            master_ticks;
    unsigned int            slave_ticks;
    /** @brief The rows of the slave CPU and the work (internal) */
    int                     slave_first;
    int                     slave_end;
    jo_core_rows_function   function;
    void                    *data;
}                           jo_core_split;

/** @brief Share a work on rows between the 2 CPUs: the master CPU takes the first rows, the slave CPU the last ones, the
 *  split moves at each call to give the same time to the 2 CPUs (the time per row of each CPU measured at the last call)
 *  @param split The state of this work (the same for each call of the same work: zero it once)
 *  @param function The work on rows (called on each CPU, at the same time: it writes only the data of its rows)
 *  @param data Given to function
 *  @param rows Row count
 *  @remarks Returns when both CPUs are done (jo_core_wait_for_slave(): the master CPU reads the data written by the slave
 *  CPU). The slave CPU purges its cache before its rows: it reads the data written by the master CPU before the call
 *  @remarks Without the slave CPU (it didn't start, or JO_COMPILE_WITH_DUAL_CPU_MODULE = 0), the master CPU does all the rows
 *  @remarks For a work whose cost moves slowly (a software renderer, a video decoder, a 2D effect drawn by the CPU): a
 *  sudden change of the cost of some rows is balanced at the next call
 */
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT

void    jo_core_split_rows(jo_core_split * const split, const jo_core_rows_function function, void *data, const int rows);

#else

static  __jo_force_inline void  jo_core_split_rows(jo_core_split * const split, const jo_core_rows_function function, void *data, const int rows)
{
    (void)split;
    function(0, rows, data);
}

#endif

/** @brief Disable reset button
 *  @remarks The calls are nested: the reset button is enabled again when each call has its jo_core_enable_reset(). The backup
 *  functions disable it while they write (a reset would corrupt the backup)
 */
static  __jo_force_inline void jo_core_disable_reset(void)
{
    __jo_smpc_set_reset_button(false);
}

/** @brief Enable reset button (see jo_core_disable_reset())
 */
static  __jo_force_inline void jo_core_enable_reset(void)
{
    __jo_smpc_set_reset_button(true);
}

/** @brief Turn OFF scroll drawing processing in the monitor
 */
void    jo_core_tv_off(void);

/** @brief Turn ON scroll drawing processing in the monitor
 */
void    jo_core_tv_on(void);

/** @brief The screen now (Internal usage, see jo_core_set_screen_resolution()) */
typedef struct
{
    short   width;
    short   height;
    short   width_2;
    short   height_2;
    /** @brief The size of the screen in pixels of NBG0 and NBG1 (jo_printf(), the NBG1 bitmap): they are zoomed 2 times
     *  in the hi-res and interlace modes */
    short   background_width;
    short   background_height;
    /** @brief 640 or 704 pixels: the frame buffer of the VDP1 has 8 bits per pixel */
    bool    hires;
    /** @brief 448 to 512 lines: double density interlace */
    bool    interlace;
    /** @brief 352 or 704 pixels: the system clock is 28.6 MHz (26.8 MHz otherwise) */
    bool    clock_352;
    /** @brief Single density interlace (see jo_core_set_screen_single_interlace()) */
    bool    single_interlace;
}           __jo_screen_mode;

/** @brief The screen now (Internal usage) */
extern __jo_screen_mode     __jo_screen;
#ifdef JO_PC
/** @brief The screen of the 3D (Internal usage): on a wide one, it goes on at both sides of the screen of the game */
extern __jo_screen_mode     __jo_3d_screen;
void                        __jo_pc_widen(void);
static  __jo_force_inline int       __jo_pc_beside(void) { return (__jo_3d_screen.width_2 - __jo_screen.width_2); }
/** @brief The player has changed it: from this frame */
void                        __jo_pc_widen_again(void);
#endif

/** @brief Change the resolution of the screen while the game runs
 *  @param width 320, 352, 640 or 704 pixels
 *  @param height 224 or 240 lines (256 in PAL), or 448 or 480 (512 in PAL): double density interlace
 *  @return true if succeed, false if the resolution is not supported
 *  @remarks The text (jo_printf()) and the NBG1 bitmap keep their size: they are zoomed 2 times in the 640 and 704 pixels
 *  modes and in the interlace modes. The sprites and the 3D are drawn with all the pixels of the screen
 *  @remarks In the 640 and 704 pixels modes, the VDP1 draws 8 bits per pixel: only the palette sprites (8 bits images) and
 *  the colors of a palette (see jo_core_set_screen_palette()) are displayed, not the RGB colors
 *  @remarks The 3D has one projection distance for the 2 axes (from the width): in the modes 640 x 224 / 240 and 320 x 448 /
 *  480, whose pixels are not square, the 3D is stretched 2 times vertically or horizontally
 *  @remarks 320 and 640 pixels use the 26.8 MHz clock, 352 and 704 pixels the 28.6 MHz clock: the clock is chosen at the
 *  start by JO_SCREEN_WIDTH (makefile) and the width can only change inside its family (false otherwise)
 *  @remarks The windows (jo_3d_window()) and the VDP2 windows (jo_vdp2_set_window()) are reset to the whole screen
 *  @remarks The screen is black during 4 fields. The VDP2 registers set in the frame before the change (a color filter
 *  black for a loading, the screens displayed) are applied with it, not with the image of the frame: the frame buffer of
 *  the VDP1 keeps the images of the previous mode until the next image is drawn
 */
bool    jo_core_set_screen_resolution(const int width, const int height);

/** @brief Single density interlace: the image of 224 to 256 lines is displayed in the 2 fields, the second one half a
 *  line lower (the look of the games that use it on a CRT: no dark lines between the lines, a slight flicker)
 *  @param enabled true to enable it, false for the progressive display (default)
 *  @remarks Only in the modes of 224 to 256 lines: the 448 to 512 lines modes are always double density interlace
 */
void    jo_core_set_screen_single_interlace(const bool enabled);

/** @brief Get the width of the screen
 *  @return Width in pixels (JO_TV_WIDTH at the start, see jo_core_set_screen_resolution())
 */
static  __jo_force_inline int      jo_core_get_screen_width(void)
{
    return (__jo_screen.width);
}

/** @brief Get the height of the screen
 *  @return Height in lines (JO_TV_HEIGHT at the start, see jo_core_set_screen_resolution())
 */
static  __jo_force_inline int      jo_core_get_screen_height(void)
{
    return (__jo_screen.height);
}

/** @brief The borders of the screen hidden by the TV (Internal usage, see jo_core_set_safe_borders()) */
extern short                __jo_safe_border_x;
extern short                __jo_safe_border_y;

/** @brief Set the safe area: the part of the screen left once the TV of the player has hidden its borders (overscan)
 *  @param border_x Pixels hidden at the left, and as many at the right, for a screen of 320 or 352 pixels
 *  @param border_y Lines hidden at the top, and as many at the bottom, for a screen of 224 to 256 lines
 *  @remarks No TV shows the whole screen: a CRT hides its borders behind the frame, and many flat TVs cut them too (the
 *  composite and S-Video inputs above all). The console cannot know how much: the player says it once, and
 *  the game keeps it with jo_backup_save(). See the sample "demo - safe area"
 *  @remarks Nothing is moved or made smaller by the engine: draw the world on the whole screen as before, and place what
 *  the player has to read with jo_core_get_safe_left() and the functions after it
 *  @remarks 0 and 0 at the start: the safe area is the whole screen
 */
void    jo_core_set_safe_borders(const int border_x, const int border_y);

/** @brief Get the first column of pixels of the safe area (see jo_core_set_safe_borders())
 *  @return Pixels from the left of the screen (2 times the border in the 640 and 704 pixels modes)
 */
static  __jo_force_inline int      jo_core_get_safe_left(void)
{
    return (__jo_screen.hires ? __jo_safe_border_x * 2 : __jo_safe_border_x);
}

/** @brief Get the last column of pixels of the safe area
 *  @return Pixels from the left of the screen
 */
static  __jo_force_inline int      jo_core_get_safe_right(void)
{
    return (__jo_screen.width - 1 - jo_core_get_safe_left());
}

/** @brief Get the first line of the safe area
 *  @return Lines from the top of the screen (2 times the border in the 448 to 512 lines modes)
 */
static  __jo_force_inline int      jo_core_get_safe_top(void)
{
    return (__jo_screen.interlace ? __jo_safe_border_y * 2 : __jo_safe_border_y);
}

/** @brief Get the last line of the safe area
 *  @return Lines from the top of the screen
 */
static  __jo_force_inline int      jo_core_get_safe_bottom(void)
{
    return (__jo_screen.height - 1 - jo_core_get_safe_top());
}

/** @brief Get the first column of text (jo_printf()) that is not cut
 *  @return Column (8 pixels, 16 in the 640 and 704 pixels modes: the text is zoomed with the screen)
 */
static  __jo_force_inline int      jo_core_get_safe_column(void)
{
    return ((int)((unsigned int)(__jo_safe_border_x + 7) >> 3));
}

/** @brief Get the first row of text (jo_printf()) that is not cut
 *  @return Row
 *  @remarks jo_printf(jo_core_get_safe_column(), jo_core_get_safe_row(), "%d FPS  ", jo_core_get_fps());
 */
static  __jo_force_inline int      jo_core_get_safe_row(void)
{
    return ((int)((unsigned int)(__jo_safe_border_y + 7) >> 3));
}

/** @brief Choose the palette of the sprites in the 640 and 704 pixels modes (the frame buffer of the VDP1 has 8 bits per
 *  pixel: one palette of 256 colors for all the sprites)
 *  @param palette_id Palette (jo_create_palette())
 *  @remarks A polygon of color palette_id * 256 + k (k from 1 to 255) has the color k of the palette in all the modes
 */
void    jo_core_set_screen_palette(const int palette_id);

/** @brief Get the refresh rate of the console
 *  @return 50 for a PAL console, 60 for a NTSC console
 *  @remarks This is the number of VBLANK per second (see jo_core_add_vblank_callback())
 */
static  __jo_force_inline int      jo_core_get_refresh_rate(void)
{
    extern int                      __jo_core_refresh_rate;

    // (read once: a CPU must not read the VDP2 while the SCU DMA writes there)
    if (__jo_core_refresh_rate == 0)
        __jo_core_refresh_rate = (JO_VDP2_TVSTAT & JO_VDP2_TVSTAT_PAL) ? 50 : 60;
    return (__jo_core_refresh_rate);
}

/** @brief Check if the game can be in full screen or in a window (to show the option in a menu or not)
 *  @return true on a PC (JO_PC). false on the Saturn: a TV is always full
 */
static  __jo_force_inline bool     jo_core_has_full_screen(void)
{
#ifdef JO_PC
    return (__jo_pc_has_full_screen());
#else
    return (false);
#endif
}

/** @brief Check if the game is in full screen now
 *  @return true in full screen
 *  @remarks The player can change it without the game (Alt + Enter): a menu asks here for what to show
 */
static  __jo_force_inline bool     jo_core_is_full_screen(void)
{
#ifdef JO_PC
    return (__jo_pc_is_full_screen());
#else
    return (true);
#endif
}

/** @brief Full screen, or a window (PC only: nothing happens on the Saturn)
 *  @param enabled true: full screen, false: a window
 */
static  __jo_force_inline void     jo_core_set_full_screen(const bool enabled)
{
#ifdef JO_PC
    __jo_pc_set_full_screen(enabled);
#else
    (void)enabled;
#endif
}

/** @brief Exit program and return to the Saturn multiplayer (CD player) screen
 *  @remarks Routine of the Boot ROM (SYS_EXECDMP). Called when the tray of the CD is opened and on A+B+C+Start by default
 *  (see jo_core_set_cd_tray_open_callback() and jo_core_set_restart_game_callback())
 */
static  __jo_force_inline void jo_core_exit_to_multiplayer(void)
{
#ifdef JO_PC
    // (no Boot ROM: the end of the program)
    __jo_pc_quit();
#else
    // (the NULL pointer trap of JO_DEBUG off: the Boot ROM reads its own data, see jo_core_init())
    *(volatile unsigned short *)JO_SH2_REGISTER(0xFF48) = 0;
    (**(void(**)(void))0x600026C)();
#endif
}

/** @brief Check if a menu should offer to quit the game
 *  @return true on a PC (JO_PC), in a window. false on the Saturn: it is switched off
 */
static  __jo_force_inline bool     jo_core_can_quit(void)
{
#ifdef JO_PC
    return (__jo_pc_can_quit());
#else
    return (false);
#endif
}

/** @brief Quit the game: the end of the program on a PC, the CD player screen on the Saturn
 */
static  __jo_force_inline void     jo_core_quit(void)
{
    jo_core_exit_to_multiplayer();
}

/** @brief Restart the Saturn
 *  @warning Doesn't work in Yabause
 */
static  __jo_force_inline void jo_core_restart_saturn(void)
{
    // (after the INTBACK of the frame: a command sent during an INTBACK is lost)
    __jo_smpc_command(SystemReset);
}

/** @brief Set scroll screen order between them
 *  @param screen1 First screen (high priority)
 *  @param args Other screens
 *  @remarks Default Jo Engine screen priority : NBG0 > SPR0 > SPR1 > RBG0 > NBG1 > NBG2 > NBG3
 */
#define                             jo_core_set_screens_order(screen1, args...) __jo_core_set_screens_order(screen1, ## args, ~0);

#ifdef JO_DEBUG

/** @brief Stop the execution until someone press Start
 */
void    jo_core_suspend(void);

#ifdef JO_DEBUG
/** @brief The words that were not what had been copied, in the memory of the VDP1 and of the VDP2 (some of them are checked after each copy by the SCU DMA or
 *  by jo_dma_copy()), since the start of the game. Not 0: something else used the bus during a copy (see jo_vdp2_begin_access()), or the VDP2 was reading
 *  the bank (see jo_vdp2_rotation_show_depth_bank())
 *  @remarks With JO_DEBUG only. jo_log() has the address
 */
unsigned int    jo_core_get_vram_copy_errors(void);
#endif

/** @brief Function called by jo_core_error() (see jo_core_set_error_handler())
 *  @param message The error
 *  @param function The function of the error
 */
typedef void    (*jo_core_error_handler)(const char *message, const char *function);

/** @brief Call a function instead of the error screen (JO_DEBUG): automated tests count the errors and go on
 *  @param handler Function, JO_NULL: the error screen (the default)
 *  @remarks An error of the slave CPU, of an interrupt (a VBLANK callback) or of code with the interrupts masked is shown
 *  (or given to the handler) by the master CPU at its next frame: the first one, with the count of the next ones
 */
void    jo_core_set_error_handler(const jo_core_error_handler handler);

/** @brief Get last error
 *  @return Formatted error
 */
static  __jo_force_inline char * jo_get_last_error(void)
{
    return (__jo_last_error);
}

/** @brief Dump VDP1 registers
 */
void                jo_dump_vdp1_registers(void);

/** @brief Dump VDP2 registers
 */
void                jo_dump_vdp2_registers(void);

#else

/** @brief Get last error (without JO_DEBUG, the errors are not recorded)
 *  @return An empty string
 */
static  __jo_force_inline char * jo_get_last_error(void)
{
    return ((char *)"");
}

#endif

/** @brief Screen order (Internal usage)
 *  @warning Use jo_core_set_screens_order instead
 */
void                                __jo_core_set_screens_order(jo_scroll_screen screen1, ...);

/*
** Internal usage
*/

/** @brief Number of VBLANK since startup (Internal usage) */
extern volatile unsigned int        __jo_core_vblank_count;

/** @brief Get the number of VBLANK since startup (60 per second in NTSC, 50 in PAL)
 *  @return VBLANK count (it is incremented by the VBLANK interrupt)
 *  @remarks Measure the time of a frame or the frames per second without a timer
 */
static  __jo_force_inline unsigned int  jo_core_get_vblank_count(void)
{
    return (__jo_core_vblank_count);
}

/** @brief The steps of a simulation at the rate of the VBLANKs, whatever the frame rate (a race at 60 steps per second in
 *  NTSC): the VBLANKs since the last call
 *  @param most Steps at most (a frame much too late: the game slows down rather than taking many steps at once)
 *  @return The steps to take now (1 at least)
 */
int                                 jo_core_get_steps(const int most);

/** @brief Frames per second shown (Internal usage, see jo_core_get_fps()) */
extern int                          __jo_core_fps;

/** @brief Count of late frames (Internal usage, see jo_core_get_late_frame_count()) */
extern unsigned int                 __jo_core_late_frames;

/** @brief The highest frame rate value of jo_core_set_framerate() (VBLANKs per frame: 10 images per second in NTSC) */
# define JO_CORE_MAX_FRAMERATE              (6)

/** @brief Change the frame rate while the program runs (60 images per second in some scenes, 30 in others)
 *  @param framerate VBLANKs per frame (1: 60 images per second in NTSC, 50 in PAL; 2: 30, 25; up to JO_CORE_MAX_FRAMERATE)
 *  @return false if it can't change: JO_FRAMERATE_DYNAMIC in the makefile, 1 with the transparency layer running (see
 *  jo/transparency.h)
 *  @remarks JO_FRAMERATE of the makefile is the frame rate at the start. As JO_FRAMERATE: at 1 the VDP1 changes and erases
 *  its frame buffers by itself at each VBLANK (a whole field to draw an image); from 2 the frame buffers change when the
 *  VDP1 finished an image (it has the whole frame to draw it, the transparency layer works), each image shown 2 fields
 *  @remarks At once, in a frame too: it waits until the VDP1 drew the frames already sent (up to 2 fields). The first
 *  change to 2 or more after a change of the resolution (or since the start at 1) measures the VBLANK erase of the VDP1:
 *  a field of the screen shows a black image. Change it in a scene change (a fade, a loading)
 *  @remarks The times of the game counted in frames go twice as fast at 1 as at 2: count them in VBLANKs
 *  (jo_core_get_vblank_count()), or multiply them by jo_core_get_framerate()
 */
bool                                jo_core_set_framerate(const int framerate);

/** @brief The frame rate (see jo_core_set_framerate())
 *  @return VBLANKs per frame (1: 60 images per second in NTSC), JO_FRAMERATE at the start
 */
static  __jo_force_inline int       jo_core_get_framerate(void)
{
    extern unsigned int             __jo_core_framerate;

    return ((int)__jo_core_framerate);
}

/** @brief Ticks in a second of jo_core_get_frame_ticks() (the time of the animations, see jo/model.h) */
# define JO_CORE_TICKS_PER_SECOND           (60)

/** @brief Ticks of the last frame (Internal usage, see jo_core_get_frame_ticks()) */
extern int                          __jo_core_frame_ticks;

/** @brief The time of the last frame in ticks of 1/60 s (JO_CORE_TICKS_PER_SECOND), the same in PAL and in NTSC: the time
 *  to add to the animations at each frame (jo_3d_model_get_pose(), jo_3d_model_draw_morph())
 *  @return Ticks: the VBLANKs of the frame in NTSC (1 at 60 images per second, 2 at 30, more for a late frame); in PAL 6
 *  for 5 VBLANKs, the rest kept for the next frames
 */
static  __jo_force_inline int       jo_core_get_frame_ticks(void)
{
    return (__jo_core_frame_ticks);
}

/** @brief Get the frames per second really shown, measured over the last 2 seconds
 *  @return Frames per second (60 / jo_core_get_framerate() in NTSC when no frame is late), 0 during the first 2 seconds
 *  @remarks jo_printf(0, 27, "%d FPS  ", jo_core_get_fps());
 */
static  __jo_force_inline int       jo_core_get_fps(void)
{
    return (__jo_core_fps);
}

/** @brief Get the count of the late frames since startup
 *  @return Frames that took more VBLANK than jo_core_get_framerate() (the game missed the end of a frame: it slows down)
 *  @remarks The first frame is not counted (the loading before it)
 *  @remarks As the images of the VDP1: a frame of 1.2 field followed by a frame of 0.5 field is not late (the table of
 *  the second frame waits for its VBLANK: each image stays one field, 60 images per second). Measured: the count is the
 *  fields that showed the image before again
 */
static  __jo_force_inline unsigned int  jo_core_get_late_frame_count(void)
{
    return (__jo_core_late_frames);
}

#ifdef __cplusplus
}
#endif

#endif /* !__JO_CORE_H__ */

/*
** END OF FILE
*/
