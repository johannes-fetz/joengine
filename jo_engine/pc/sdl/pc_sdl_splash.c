/** @file pc_sdl_splash.c
 *  @brief The small window with the name of the game and a bar, from the start of the program to the first picture of the game
 *
 *  The graphics card isn't ready yet: the processor draws it.
 */
#include <math.h>
#include "pc_sdl.h"

#define SPLASH_WIDTH    560
#define SPLASH_HEIGHT   180
#define PICTURE_WIDTH   640         // with a picture of the game
#define PICTURE_HEIGHT  360
#define CARD_READY      0.7f        // of the bar: the programs of the card are made
#define FILES_READ      0.2f        // of it: what the game reads before its first picture, how much isn't known
#define USUAL_READ      8000000.0f  // bytes
#define WAITED          0.97f       // where it goes little by little while the game shows nothing
#define EACH_TIME       0.03f
#define ONE_DOT         (1.0f / SPLASH_WIDTH)

static SDL_Window       *splash = NULL;
static unsigned int     *dots = NULL;
static float            done = 0, drawn = -1;

static void             draw(void)
{
    SDL_Surface * const to = SDL_GetWindowSurface(splash);

    /* (without it, the system says that the program doesn't answer) */
    SDL_PumpEvents();
    if (to == NULL || (dots = SDL_realloc(dots, (size_t)to->w * (size_t)to->h * sizeof(*dots))) == NULL)
        return;
    pc_menu_splash(dots, to->w, to->h, done);
    SDL_ConvertPixels(to->w, to->h, SDL_PIXELFORMAT_ARGB8888, dots, to->w * (int)sizeof(*dots), to->format->format, to->pixels, to->pitch);
    SDL_UpdateWindowSurface(splash);
    drawn = done;
}

void                    pc_splash_open(void)
{
    SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0");
    splash = SDL_CreateWindow(pc_title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, pc_splash_picture.width > 0 ? PICTURE_WIDTH : SPLASH_WIDTH,
                              pc_splash_picture.width > 0 ? PICTURE_HEIGHT : SPLASH_HEIGHT, SDL_WINDOW_BORDERLESS | SDL_WINDOW_ALLOW_HIGHDPI);
    if (splash != NULL)
        draw();
}

bool                    pc_splash_shows(void) { return splash != NULL; }

static void             advance(float to)
{
    done = to > done ? to : done;
    if (splash != NULL && done - drawn >= ONE_DOT)
        draw();
}

void                    pc_splash_program_made(void)
{
    static int          made = 0;

    advance(CARD_READY * (float)++made / PC_CARD_PROGRAMS);
}

void                    pc_splash_read(unsigned int bytes)
{
    static float        all = 0;

    all += (float)bytes;
    if (splash != NULL)
        advance(CARD_READY + FILES_READ * (1 - expf(-all / USUAL_READ)));
}

void                    pc_splash_wait(void) { advance(done + (WAITED - done) * EACH_TIME); }

void                    pc_splash_close(void)
{
    if (splash == NULL)
        return;
    SDL_DestroyWindow(splash);
    splash = NULL;
    SDL_free(dots);
    dots = NULL;
}
