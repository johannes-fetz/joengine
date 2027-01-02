/** @file pc_sdl.c
 *  @brief The window and the sound card by SDL2 (the controls: pc_sdl_controls.c)
 *
 *  SDL is a library that does these on any system. Steam has it on each Linux computer and Steam Deck; for Windows it's
 *  compiled in the program (Compiler/COMMON/jo_pc.py, pc_sdl_config.h).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pc_sdl.h"
#include <SDL_opengl.h>

SDL_Renderer            *pc_renderer;
static SDL_Window       *window;
static SDL_Texture      *screen;        // the game's picture
static SDL_Texture      *over;          // the menu
static bool             closed = false;
static bool             shot_asked = false;
static bool             follow = false; // the screen's rhythm (pc_window_follows())
static volatile bool    paused = false; // (read by the thread of the sound)

/*
** The window
*/
void                    pc_window_error(const char *text)
{
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Error", text, NULL);
}

static void             draw_all(void);

/* With the driver that the card shares its pictures with: only then */
static void             open_shared_renderer(void)
{
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengl");
    SDL_SetHint(SDL_HINT_RENDER_BATCHING, "1");
    pc_renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_PRESENTVSYNC);
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, NULL);
}

static void             check(bool ok, const char *what)
{
    if (ok)
        return;
    fprintf(stderr, "PC: %s: %s\n", what, SDL_GetError());
    exit(1);
}

/* The mouse: free, aiming a light gun (its arrow is in the way, a cross takes its place), or held by the game as the Saturn's */
static void             show_cursor(void)
{
    static SDL_Cursor   *cross = NULL;
    const pc_mouse_use  use = pc_menu_open ? PC_MOUSE_FREE : pc_ports_mouse();
    const bool          held = use == PC_MOUSE_HELD && (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS);

    if (cross == NULL)
        cross = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_CROSSHAIR);
    if (held != (SDL_GetRelativeMouseMode() == SDL_TRUE))
        SDL_SetRelativeMouseMode(held ? SDL_TRUE : SDL_FALSE);
    SDL_SetCursor(use == PC_MOUSE_AIMS ? cross : SDL_GetDefaultCursor());
    SDL_ShowCursor(use == PC_MOUSE_AIMS || (!pc_window_is_full() && !held) ? SDL_ENABLE : SDL_DISABLE);
}

/* (SDL_WINDOW_FULLSCREEN_DESKTOP: a window as big as the screen. The screen's own mode isn't touched) */
void                    pc_window_set_full(_Bool on)
{
    if (on != pc_window_is_full() && SDL_SetWindowFullscreen(window, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) == 0)
        show_cursor();
}

_Bool                   pc_window_is_full(void)
{
    return (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
}

/* (hidden until there is a picture in it: an empty frame would flash as the game starts) */
static void             show_window(void)
{
    if (SDL_GetWindowFlags(window) & SDL_WINDOW_SHOWN)
        return;
    SDL_RenderPresent(pc_renderer);
    SDL_ShowWindow(window);
    SDL_RaiseWindow(window);
    pc_splash_close();
    draw_all();
    pc_start_done("first picture");
}

/* A game reads its files with nothing on the screen: until there is something, what is seen is pc_sdl_splash.c. Not longer than that: it
   can start with a black screen */
#define LONGEST_BLACK   180         // pictures
#define LOOKED_AT       61          // one dot in so many

static bool             is_empty(const unsigned int *picture, int width, int height)
{
    static int          empty = 0;

    if (!pc_splash_shows() || ++empty > LONGEST_BLACK)
        return false;
    pc_card_bring((unsigned int *)picture);
    for (int i = LOOKED_AT; i < width * height; i += LOOKED_AT)
        if ((picture[i] ^ picture[0]) & 0xFFFFFF)
            return false;
    pc_splash_wait();
    return true;
}

_Bool                   pc_window_waits_first(void) { return pc_splash_shows(); }

/* A key that's the window's own, not the game's */
static void             window_key(const SDL_KeyboardEvent *k)
{
    const SDL_Keycode   key = k->keysym.sym;
    bool                change = key == SDLK_F11 || (key == SDLK_RETURN && (k->keysym.mod & KMOD_ALT));

#ifdef __APPLE__
    change |= key == SDLK_f && (k->keysym.mod & KMOD_GUI);      // (a Mac keeps F11 for itself)
#endif
    if (k->repeat)
        return;
    if (key == SDLK_F12)
        shot_asked = true;
    if (key == SDLK_F5 || key == SDLK_F9)
        pc_state_ask(key == SDLK_F5 ? PC_STATE_KEEP : PC_STATE_GIVE_BACK);
    if (!change)
        return;
    pc_window_set_full(!pc_window_is_full());
    pc_config_full_screen(pc_window_is_full());
}

#define FIRST_SIZE      3       // times the picture's
#define MOST_OF_SCREEN  90      // percent, without the taskbar

void                    pc_window_open(void)
{
    SDL_Rect            free;
    pc_place            size = {0, 0, PC_WIDTH * FIRST_SIZE, PC_HEIGHT * FIRST_SIZE};

    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_SCALING, "1");     // (a window as big on any screen, and its dots sharp)
    check(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) == 0, "no screen");
    pc_start_done("SDL");
    pc_splash_open();
    pc_start_done("first window");
    if (SDL_GetDisplayUsableBounds(0, &free) == 0 && size.height > free.h * MOST_OF_SCREEN / 100)
        size = pc_window_fit(free.w * MOST_OF_SCREEN / 100, free.h * MOST_OF_SCREEN / 100);
    window = SDL_CreateWindow(pc_title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, size.width, size.height,
                              SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_HIDDEN | (pc_set.full_screen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    check(window != NULL, "no window");
    pc_start_done("window");
    pc_card_open_window(open_shared_renderer);
    pc_start_done("its drawing");
    if (pc_renderer == NULL)
        pc_renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_PRESENTVSYNC);
    if (pc_renderer == NULL)
        pc_renderer = SDL_CreateRenderer(window, -1, 0);
    check(pc_renderer != NULL, "no way to draw in the window");
    SDL_RenderSetLogicalSize(pc_renderer, PC_WIDTH, PC_HEIGHT);    // (a TV's shape in any window, black beside it: a Steam Deck's)
    pc_controls_open();
    pc_config_save();
    pc_start_done("controls");
    atexit(pc_gamepad_stop);
}

#define LEAST_REFRESH   59      // Hz
#define MOST_REFRESH    61      // (of a screen of 60 Hz)

_Bool                   pc_window_follows(_Bool fast, int *refresh)
{
    SDL_DisplayMode     mode;
    SDL_RendererInfo    info;
    const bool          known = SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(window), &mode) == 0;

    SDL_RenderSetVSync(pc_renderer, pc_set.vsync);
    *refresh = pc_frame_refresh_of(known && fast ? mode.refresh_rate : 0);
    follow = pc_set.vsync && known && mode.refresh_rate >= LEAST_REFRESH && mode.refresh_rate <= (fast ? PC_MOST_REFRESH : MOST_REFRESH) && SDL_GetRendererInfo(pc_renderer, &info) == 0 && (info.flags & SDL_RENDERER_PRESENTVSYNC);
    if (!follow)
        SDL_RenderSetVSync(pc_renderer, pc_set.vsync && known && mode.refresh_rate > MOST_REFRESH);    // (a faster one: its next refresh is near)
    return follow;
}

/* Following the screen: SDL shows a picture when the screen is refreshed, and waits for that. So it's asked to here, as the
   next frame is waited for, and not when the picture is drawn: the pad is read after the wait, as late as can be */
/* OpenGL doesn't wait by itself: it keeps some pictures to show, and the game would answer the gamepad late. When the pictures don't
   come in time, better let the processor go on while the card draws */
#define ON_TIME         1.2     // of the time that it should take
#define SOME_LATE       8       // pictures
#define VERY_LATE       200

void                    pc_window_wait_screen(double expected)
{
    static double       last = 0;
    static int          late = 0;
    const double        now = pc_milliseconds();

    late = now - last > expected * ON_TIME ? SDL_min(late + SOME_LATE, VERY_LATE) : SDL_max(late - 1, 0);
    last = now;
    SDL_RenderPresent(pc_renderer);
    if (late < 2 * SOME_LATE)
        pc_card_finish();
}

/* The dark lines of a TV: one in two of the picture's, darker between them */
#define LINE_SHADE      110     // of 255

static void             scanlines(void)
{
    SDL_Rect            place;
    float               x, y;

    SDL_RenderGetViewport(pc_renderer, &place);
    SDL_RenderGetScale(pc_renderer, &x, &y);
    if (y < 2)          // (no room for them)
        return;
    SDL_SetRenderDrawBlendMode(pc_renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(pc_renderer, 0, 0, 0, LINE_SHADE);
    for (int line = 0; line < PC_HEIGHT; ++line)
    {
        const SDL_FRect dark = {0, (float)line + 0.62f, (float)(PC_WIDTH + 2 * pc_window_side()), 0.38f};

        SDL_RenderFillRectF(pc_renderer, &dark);
    }
    SDL_SetRenderDrawColor(pc_renderer, 0, 0, 0, 255);
}

/* The curved screen of an old TV: the picture on a grid whose sides bend, darker near them, then its lines, bent as well */
#define ACROSS          24
#define DOWN            18
#define BEND_X          0.030f
#define BEND_Y          0.045f
#define DARK_SIDES      0.30f
#define LINE_ROWS       8           // of the picture of the lines, for a line of the TV
#define DARKEST_LINE    120         // of 255

static float            bend(float v, float other, float how) { return v * (1 - how * other * other); }

static void             tube(void)
{
    static SDL_Texture  *lines = NULL;
    static SDL_Vertex   grid[(ACROSS + 1) * (DOWN + 1)];
    static int          order[ACROSS * DOWN * 6];
    static int          had = -1;
    const int           width = PC_WIDTH + 2 * pc_window_side();
    float               x, y;

    if (lines == NULL)
    {
        static Uint32   rows[PC_HEIGHT * LINE_ROWS];

        for (int i = 0; i < PC_HEIGHT * LINE_ROWS; ++i)
        {
            const float from_middle = SDL_fabsf(((float)(i % LINE_ROWS) + 0.5f) / LINE_ROWS * 2 - 1);

            rows[i] = (Uint32)(from_middle * from_middle * DARKEST_LINE) << 24;
        }
        for (int i = 0; i < ACROSS * DOWN; ++i)
        {
            static const int corners[6] = {0, 1, ACROSS + 2, 0, ACROSS + 2, ACROSS + 1};

            for (int k = 0; k < 6; ++k)
                order[i * 6 + k] = i / ACROSS * (ACROSS + 1) + i % ACROSS + corners[k];
        }
        lines = SDL_CreateTexture(pc_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 1, PC_HEIGHT * LINE_ROWS);
        if (lines == NULL)
            return;
        SDL_UpdateTexture(lines, NULL, rows, sizeof(*rows));
        SDL_SetTextureBlendMode(lines, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(lines, SDL_ScaleModeLinear);
    }
    for (int i = 0; width != had && i < (ACROSS + 1) * (DOWN + 1); ++i)
    {
        const float     u = (float)(i % (ACROSS + 1)) / ACROSS, v = (float)(i / (ACROSS + 1)) / DOWN, px = u * 2 - 1, py = v * 2 - 1;
        const Uint8     shade = (Uint8)(255 * (1 - DARK_SIDES * (px * px * px * px + py * py * py * py) / 2));

        grid[i] = (SDL_Vertex){{(bend(px, py, BEND_X) + 1) / 2 * (float)width, (bend(py, px, BEND_Y) + 1) / 2 * PC_HEIGHT}, {shade, shade, shade, 255}, {u, v}};
    }
    had = width;
    SDL_RenderGeometry(pc_renderer, screen, grid, (int)SDL_arraysize(grid), order, (int)SDL_arraysize(order));
    SDL_RenderGetScale(pc_renderer, &x, &y);
    if (y >= 2)
        SDL_RenderGeometry(pc_renderer, lines, grid, (int)SDL_arraysize(grid), order, (int)SDL_arraysize(order));
}

/* Where a light gun played with a gamepad aims */
static void             crosses(void)
{
    int                 x, y;

    SDL_SetRenderDrawColor(pc_renderer, 255, 255, 255, 255);
    for (int port = 0; port < 2; ++port)
        if (pc_ports_aim(port, &x, &y))
        {
            x += pc_window_side();
            SDL_RenderDrawLine(pc_renderer, x - 5, y, x + 5, y);
            SDL_RenderDrawLine(pc_renderer, x, y - 5, x, y + 5);
        }
    SDL_SetRenderDrawColor(pc_renderer, 0, 0, 0, 255);
}

/* F12: the game as it is in the window, written by a thread for the game not to wait. A short flash tells that it is done */
#define FLASH           8           // pictures
#define FLASH_LIGHT     160         // of 255
static struct { unsigned int *dots; int width, height; SDL_Thread *thread; char name[PC_PATH]; bool good; SDL_atomic_t written; } shot;
static int              flash = 0;

static int              write_shot(void *unused)
{
    (void)unused;
    shot.good = pc_screenshot(shot.dots, shot.width, shot.height, shot.name);
    SDL_AtomicSet(&shot.written, 1);
    return 0;
}

static void             end_shot(void)
{
    if (shot.thread != NULL)
        SDL_WaitThread(shot.thread, NULL);
    shot.thread = NULL;
    SDL_free(shot.dots);
    shot.dots = NULL;
}

/* Its name, once it is on the disk */
static void             tell_shot(void)
{
    if (!SDL_AtomicCAS(&shot.written, 1, 0))
        return;
    end_shot();
    pc_menu_say(shot.good ? "Screenshot" : "No screenshot: the file can't be written", shot.good ? shot.name : NULL);
}

static void             take_shot(void)
{
    SDL_Rect            place;
    float               x, y;

    end_shot();
    SDL_AtomicSet(&shot.written, 0);
    shot_asked = false;
    SDL_RenderGetViewport(pc_renderer, &place);
    SDL_RenderGetScale(pc_renderer, &x, &y);
    shot.width = (int)((float)place.w * x);
    shot.height = (int)((float)place.h * y);
    shot.dots = SDL_malloc((size_t)shot.width * (size_t)shot.height * sizeof(*shot.dots));
    if (shot.dots == NULL || SDL_RenderReadPixels(pc_renderer, NULL, SDL_PIXELFORMAT_ARGB8888, shot.dots, shot.width * (int)sizeof(*shot.dots)) != 0)
        return;
    shot.thread = SDL_CreateThread(write_shot, "screenshot", NULL);
    flash = FLASH;
}

static void             draw_flash(void)
{
    SDL_SetRenderDrawBlendMode(pc_renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(pc_renderer, 255, 255, 255, (Uint8)(FLASH_LIGHT * flash-- / FLASH));
    SDL_RenderFillRect(pc_renderer, NULL);
    SDL_SetRenderDrawColor(pc_renderer, 0, 0, 0, 255);
}

static void             draw_menu(void);

/* The picture of the game, to the right: the menu is on the left of the window. Gives what is left to move, less than the dot of a TV */
static float            move_aside(void)
{
    const float         by = (pc_menu_glass ? pc_glass_aside() : (float)pc_menu_aside()) * PC_HEIGHT / PC_MENU_DOWN_TO;
    SDL_Rect            place;

    SDL_RenderGetViewport(pc_renderer, &place);
    place.x += (int)by;
    SDL_RenderSetViewport(pc_renderer, &place);
    return pc_menu_glass ? by - SDL_floorf(by) : 0;
}

static void             draw_game(int width, float aside)
{
    const float         size = pc_menu_open && pc_menu_glass ? pc_glass_nearer() : 1;
    const SDL_FRect     place = {aside - (float)width * (size - 1) / 2, -PC_HEIGHT * (size - 1) / 2, (float)width * size, PC_HEIGHT * size};

    if (size > 1)
        SDL_SetTextureScaleMode(screen, SDL_ScaleModeLinear);
    SDL_RenderCopyF(pc_renderer, screen, NULL, &place);
}

static void             draw_all(void)
{
    const int           side = pc_window_side();
    float               aside = 0;

    pc_menu_glass = pc_glass_can();
    if (!pc_menu_open)
        pc_glass_close();
    SDL_GL_UnbindTexture(screen);       // (OpenGL is for the window again, not for the card's pictures: SDL_SetTextureScaleMode() doesn't look)
    SDL_RenderClear(pc_renderer);
    SDL_RenderSetLogicalSize(pc_renderer, PC_WIDTH + 2 * side, PC_HEIGHT);
    if (pc_menu_open)
        aside = move_aside();
    SDL_SetTextureScaleMode(screen, pc_set.screen == PC_SHARP ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
    if (pc_set.screen == PC_TUBE)
        tube();
    else
        draw_game(PC_WIDTH + 2 * side, aside);
    if (pc_set.screen == PC_SCANLINES)
        scanlines();
    crosses();
    if (shot_asked)     // (the game, without the menu)
        take_shot();
    else if (flash > 0)
        draw_flash();
    tell_shot();
    if (pc_menu_shows())
        draw_menu();
}

/* As many dots as it takes on the screen: its letters stay sharp */
static unsigned int     *room_for_menu(int width, int height)
{
    static unsigned int *menu = NULL;
    static int          had_width = 0, had_height = 0;

    if (width == had_width && height == had_height)
        return menu;
    if (over != NULL)
        SDL_DestroyTexture(over);
    over = SDL_CreateTexture(pc_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, width, height);
    menu = SDL_realloc(menu, (size_t)width * (size_t)height * sizeof(*menu));
    check(over != NULL && menu != NULL, "no picture for the menu");
    SDL_SetTextureBlendMode(over, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(over, SDL_ScaleModeNearest);
    had_width = width;
    had_height = height;
    return menu;
}

static void             draw_menu(void)
{
    const SDL_Rect      middle = {pc_window_side(), 0, PC_WIDTH, PC_HEIGHT};
    unsigned int        *menu;
    float               x, y;
    int                 width, height;

    if (pc_menu_open)                   // (in the whole window, over its black sides too)
    {
        SDL_RenderSetLogicalSize(pc_renderer, 0, 0);
        if (SDL_GetRendererOutputSize(pc_renderer, &width, &height) != 0)
            return;
        menu = room_for_menu(width, height);
        if (pc_menu_draw(menu, width, height))
            SDL_UpdateTexture(over, NULL, menu, width * (int)sizeof(*menu));
        if (pc_menu_glass)
            pc_glass_draw(screen, over, width, height);
        else
            SDL_RenderCopy(pc_renderer, over, NULL, NULL);
        return;
    }
    SDL_RenderGetScale(pc_renderer, &x, &y);
    width = SDL_max((int)(PC_WIDTH * x + 0.5f), 1);
    height = SDL_max((int)(PC_HEIGHT * y + 0.5f), 1);
    menu = room_for_menu(width, height);
    if (pc_menu_draw(menu, width, height))
        SDL_UpdateTexture(over, NULL, menu, width * (int)sizeof(*menu));
    SDL_RenderCopy(pc_renderer, over, NULL, &middle);
}

/* The events, the controls, the menu */
void                    pc_window_events(void)
{
    SDL_Event           e;

    while (SDL_PollEvent(&e))
        /* (SDL_QUIT comes with the last window only: the one of OpenGL, never shown, is still there) */
        if (e.type == SDL_QUIT || (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE))
            closed = true;
        else if (!pc_controls_event(&e) && e.type == SDL_KEYDOWN)
            window_key(&e.key);
    /* (another window in front: what's pressed isn't for the game, nor does the gamepad shake for it) */
    pc_controls_update((SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0);
    pc_menu_step(pc_controls_menu());
    show_cursor();
}

void                    pc_window_quit(void) { closed = true; }

const char              *pc_window_locale(void)
{
    static char         text[16] = "";
    SDL_Locale * const  asked = SDL_GetPreferredLocales();

    if (asked != NULL && asked[0].language != NULL)
        snprintf(text, sizeof(text), "%s_%s", asked[0].language, asked[0].country != NULL ? asked[0].country : "");
    SDL_free(asked);
    return text;
}

int                     pc_window_language(void)
{
    static const char   known[][3] = {"en", "de", "fr", "es", "it", "ja"};
    SDL_Locale * const  asked = SDL_GetPreferredLocales();
    int                 language = 0;

    for (int i = 0; asked != NULL && i < (int)SDL_arraysize(known); ++i)
        if (asked[0].language != NULL && strcmp(asked[0].language, known[i]) == 0)
            language = i;
    SDL_free(asked);
    return language;
}

#define MENU_WAIT       15      // ms, a turn of the menu when the screen doesn't give the time
#define GLASS_TURN      7       // (what moves in it: as often as the screen)

/* The name of a texture for OpenGL. 0: the window is drawn by something else */
static unsigned int     name_of(SDL_Texture *t)
{
    void                (APIENTRY *get)(unsigned int, int *) = (void (APIENTRY *)(unsigned int, int *))SDL_GL_GetProcAddress("glGetIntegerv");
    SDL_RendererInfo    info;
    int                 name = 0;

    if (get == NULL || SDL_GetRendererInfo(pc_renderer, &info) != 0 || strcmp(info.name, "opengl") != 0 || SDL_GL_BindTexture(t, NULL, NULL) != 0)
        return 0;
    get(GL_TEXTURE_BINDING_2D, &name);
    SDL_GL_UnbindTexture(t);
    return (unsigned int)name;
}

/* The picture for the window, 1 x 1: as many dots as it has there */
static SDL_Point        dots_of_window(void)
{
    SDL_Rect            place;
    float               x, y;

    SDL_RenderSetLogicalSize(pc_renderer, PC_WIDTH + 2 * pc_window_side(), PC_HEIGHT);
    SDL_RenderGetViewport(pc_renderer, &place);
    SDL_RenderGetScale(pc_renderer, &x, &y);
    return (SDL_Point){SDL_max((int)((float)place.w * x + 0.5f), 1), SDL_max((int)((float)place.h * y + 0.5f), 1)};
}

/* The first picture, or another screen mode, or another resolution, or another window */
static unsigned int     make_screen(SDL_Point size)
{
    unsigned int        name;

    if (screen != NULL)
        SDL_DestroyTexture(screen);
    screen = SDL_CreateTexture(pc_renderer, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STREAMING, size.x, size.y);
    check(screen != NULL, "no picture for the window");
    name = name_of(screen);
    return pc_card_can_show(name) ? name : 0;
}

/* The card puts it at the size of the window, with its text as sharp as it can be there */
static void             upload(const unsigned int *picture, int width, int height)
{
    static unsigned int name = 0;
    static SDL_Point    had = {0, 0};
    static bool         on_card = false;        // the last one was

    /* (from the size of the picture to the one of the window, or back) */
    for (int turn = 0; turn < 2; ++turn)
    {
        const SDL_Point size = on_card ? dots_of_window() : (SDL_Point){width, height};
        const bool      was_on_card = on_card;

        if (size.x != had.x || size.y != had.y)
            name = make_screen(size);
        had = size;
        on_card = name != 0 && pc_card_show(name, size.x, size.y);
        if (on_card)
            SDL_GL_UnbindTexture(screen);       // (for SDL to take it again, with what is new in it)
        if (on_card == was_on_card)
            break;
    }
    if (!on_card)
        SDL_UpdateTexture(screen, NULL, picture, width * (int)sizeof(*picture));
}

/* What the drawing has taken, and all of a picture with the game's own work: for who looks for what is slow */
static double           drawn = 0, whole = 0, longest = 0;
static unsigned int     pictures = 0;

static void             count_times(bool stopped)      // stopped: the menu was open, this time isn't one of a picture
{
    static double       last = 0;
    const double        now = pc_milliseconds();

    if (last > 0 && !stopped)
        whole += now - last;
    last = now;
    drawn += pc_drawing_time;
    longest = pc_drawing_time > longest ? pc_drawing_time : longest;
    ++pictures;
}

static void             note_times(void)
{
    char                text[256];

    snprintf(text, sizeof(text), "%s, %d x %d, samples %d, distance %d: drawing %.1f ms (longest %.1f), a picture every %.1f ms, %u pictures",
             pc_card_there() ? pc_card_name() : "the processor", pc_mode.width * pc_set.resolution, pc_mode.height * pc_set.resolution,
             pc_set.antialiasing, pc_set.draw_distance, drawn / (pictures + 1), longest, whole / (pictures + 1), pictures);
    pc_config_note("Times", text);
    pc_config_note("The start (ms)", pc_start_times());
    snprintf(text, sizeof(text), "%d cores (%d%% by the others): %s", SDL_GetCPUCount(), pc_parallel_helped(), pc_part_times());
    pc_config_note("The processor, each time (ms)", text);
    if (*pc_card_times() != 0)
        pc_config_note("The card, for a picture (ms)", pc_card_times());
}

/* Another window is in front. (Never before this one has been: it can start behind, and its player would see nothing move) */
static bool             is_away(void)
{
    static bool         was_in_front = false;
    const bool          in_front = (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0;

    was_in_front |= in_front;
    return pc_set.pause_away && was_in_front && !in_front;
}

/* The menu open, or the window left, the game stays here: nothing moves. A setting of the picture is seen on this same one, drawn again */
_Bool                   pc_window_show(const unsigned int *picture, int width, int height)
{
    const bool          stopped = pc_menu_open || is_away();
    double              started = pc_milliseconds();

    const bool          empty = picture != NULL && is_empty(picture, width, height);

    if (picture != NULL)
        upload(picture, width, height);
    while ((pc_menu_open || is_away()) && !closed)
    {
        paused = true;
        pc_menu_waits = !pc_menu_open;
        started = pc_milliseconds();
        draw_all();
        SDL_RenderPresent(pc_renderer);
        SDL_Delay(pc_menu_open && pc_menu_glass ? (Uint32)SDL_max(GLASS_TURN - (pc_milliseconds() - started), 0) : MENU_WAIT);
        pc_window_events();
        if (pc_menu_changed_picture())
        {
            picture = pc_picture_again(&width, &height);
            upload(picture, width, height);
        }
        started = pc_milliseconds();
    }
    paused = false;
    pc_menu_waits = false;
    draw_all();
    if (!empty)
        show_window();
    if (!follow && !empty)
        SDL_RenderPresent(pc_renderer);
    pc_part_done(PC_PART_WINDOW, started);
    if (closed)
    {
        end_shot();
        pc_config_save();
        note_times();
    }
    else
        count_times(stopped);
    return !closed;
}

void                    pc_window_show_more(const unsigned int *picture, int width, int height)
{
    if (picture != NULL)
        upload(picture, width, height);
    draw_all();
}

void                    pc_window_present(void) { SDL_RenderPresent(pc_renderer); }

/*
** The sound card: a thread of SDL's asks for samples whenever it has room, at the card's pace: so a picture that's late
** doesn't make it stutter
*/
static void             more_sound(void *unused, Uint8 *out, int bytes)
{
    short * const       samples = (short *)out;

    (void)unused;
    if (paused)
    {
        memset(out, 0, (size_t)bytes);
        return;
    }
    pc_sound_render(samples, bytes / 4);
    for (int i = 0; pc_set.volume < PC_FULL_VOLUME && i < bytes / 2; ++i)
        samples[i] = (short)(samples[i] * pc_set.volume / PC_FULL_VOLUME);
}

_Bool                   pc_audio_live = false;

void                    pc_audio_open(void)
{
    const SDL_AudioSpec asked = {.freq = PC_SOUND_RATE, .format = AUDIO_S16SYS, .channels = 2, .samples = 512,  // (12 ms)
                                 .callback = more_sound};
    SDL_AudioDeviceID   card = 0;

    if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0)
        card = SDL_OpenAudioDevice(NULL, 0, &asked, NULL, 0);
    if (card == 0)
    {
        fprintf(stderr, "PC: no sound: %s\n", SDL_GetError());  // (the game goes on in silence)
        return;
    }
    pc_audio_live = true;
    SDL_PauseAudioDevice(card, 0);
}
