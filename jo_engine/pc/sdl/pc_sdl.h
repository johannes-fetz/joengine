/** @file pc_sdl.h
 *  @brief Between the two files of pc/sdl: the window (pc_sdl.c) and the controls (pc_sdl_controls.c)
 */
#ifndef PC_SDL_H
#define PC_SDL_H

#define SDL_MAIN_HANDLED        // (main() is the engine's)
#include <SDL.h>
#include <stdbool.h>
#include "../pc_internal.h"

extern SDL_Renderer     *pc_renderer;

void                    pc_controls_open(void);
bool                    pc_controls_event(const SDL_Event *e);  // true: it was for the menu, for it alone
void                    pc_controls_update(bool in_front);      // after the events
void                    pc_card_open_window(void (*open)(void));   // calls it for the window to share the textures of the card, if there is one
bool                    pc_card_can_show(unsigned int texture);    // of the window: the pictures can go there
bool                    pc_card_show(unsigned int texture, int width, int height);     // the last picture, at the size of the texture. false: it is in the memory
void                    pc_card_finish(void);                      // waits for all that is asked to it, by the window too
/* pc_sdl_splash.c: what is seen until the first picture of the game */
#define PC_CARD_PROGRAMS 17     // that pc_sdl_card.c makes
void                    pc_splash_open(void);
bool                    pc_splash_shows(void);
void                    pc_splash_program_made(void);
void                    pc_splash_wait(void);           // a picture with nothing in it
void                    pc_splash_close(void);
/* pc_sdl_glass.c: the effects of the menu */
bool                    pc_glass_can(void);
void                    pc_glass_draw(SDL_Texture *game, SDL_Texture *texts, int width, int height);
unsigned int            pc_controls_menu(void);                 // PC_MENU_xxx

#endif
