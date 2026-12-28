/** @file pc_sdl_controls.c
 *  @brief The keyboard, the gamepads and the mouse, by SDL2: what they press on the Saturn's side, for pc_ports.c, and in the menu
 *         (pc_menu.c), where they are changed
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pc_sdl.h"

/*
** What each button of the Saturn's pad is: up to ALTERNATIVES keys, or buttons and sticks of a gamepad. Written in the settings
** by their names in SDL: "dpup or lefty-"
*/
#define ALTERNATIVES    4
#define OR              " or "
#define TEXT            128
typedef enum { NOTHING, BUTTON, AXIS_UP, AXIS_DOWN, KEY } input_kind;    // AXIS_UP: pushed to the plus side
typedef struct { input_kind kind; int number; } input;
typedef struct { input of[PC_BUTTONS][ALTERNATIVES]; } controls;

static controls         keyboard;

static input            named_input(const char *name, bool key)
{
    const size_t        n = strlen(name);
    const char          sign = n > 0 ? name[n - 1] : 0;
    char                bare[TEXT];
    int                 number;

    if (key)
        return (number = SDL_GetScancodeFromName(name)) != SDL_SCANCODE_UNKNOWN ? (input){KEY, number} : (input){NOTHING, 0};
    if ((number = SDL_GameControllerGetButtonFromString(name)) != SDL_CONTROLLER_BUTTON_INVALID)
        return (input){BUTTON, number};
    snprintf(bare, sizeof(bare), "%.*s", (int)(sign == '+' || sign == '-' ? n - 1 : n), name);
    if ((number = SDL_GameControllerGetAxisFromString(bare)) != SDL_CONTROLLER_AXIS_INVALID)
        return (input){sign == '-' ? AXIS_DOWN : AXIS_UP, number};
    return (input){NOTHING, 0};
}

/* The names of a button, read. false: one of them is nothing (the others count) */
static bool             read_inputs(const char *text, bool key, input to[ALTERNATIVES])
{
    char                name[TEXT];
    int                 count = 0;
    bool                good = true;

    memset(to, 0, ALTERNATIVES * sizeof(*to));
    while (*text != 0 && count < ALTERNATIVES)
    {
        const char      *end = strstr(text, OR);
        const size_t    n = end != NULL ? (size_t)(end - text) : strlen(text);

        snprintf(name, sizeof(name), "%.*s", (int)n, text);
        to[count] = named_input(name, key);
        good &= to[count].kind != NOTHING;
        count += to[count].kind != NOTHING;
        text += n + (end != NULL ? strlen(OR) : 0);
    }
    return good;
}

static input            menu_key[ALTERNATIVES];
#define MENU_KEY        "Escape"
#define MENU_BUTTON_NAME "open_menu"
#define MENU_BUTTON     "start or back"

#define KEYBOARD_SECTION "keyboard"

static void             read_menu_key(void)
{
    if (!read_inputs(pc_config_get(KEYBOARD_SECTION, "menu", MENU_KEY), true, menu_key))
        read_inputs(MENU_KEY, true, menu_key);
}

static const char       *first_of(int b, bool key) { return key ? pc_buttons[b].keyboard : pc_buttons[b].gamepad; }

/* The controls in the settings, written there the first time */
static void             read_controls(const char *section, controls *c)
{
    const bool          key = c == &keyboard;

    for (int b = 0; b < PC_BUTTONS; ++b)
    {
        const char      *text = pc_config_get(section, pc_buttons[b].name, first_of(b, key));

        if (!read_inputs(text, key, c->of[b]))
            fprintf(stderr, "PC: settings, [%s] %s = %s isn't understood\n", section, pc_buttons[b].name, text);
    }
}

/*
** The gamepads
*/
#define ID              33      // of SDL: 32 digits
#define STICK_ON        "55"    // percent of the way (pc_axis_pressed())
#define TRIGGER_ON      40
#define LEAST_ON        5
#define MOST_ON         95
#define DEAD_ZONE       "10"
#define MOST_DEAD       50
#define PERCENT         100
#define AXIS_MOST       32767
typedef struct
{
    SDL_GameController  *pad;
    char                section[TEXT], name[TEXT];
    controls            controls;
    input               menu[ALTERNATIVES];
    bool                menu_held;              // since then:
    Uint32              menu_since;
    int                 stick_on, dead_zone;    // percent
    bool                rumble, can_shake, sticks;
    unsigned char       held[PC_BUTTONS];   // a bit for each alternative
    pc_device           state;
} gamepad;
static gamepad          pads[PC_PADS];
static pc_device        keys_state;

/* A gamepad that SDL doesn't know has numbers only: these are the ones of most of them. The player can put them right in the
   settings ("mapping") */
#define USUAL           "a:b0,b:b1,x:b2,y:b3,leftshoulder:b4,rightshoulder:b5,lefttrigger:b6,righttrigger:b7,back:b8,start:b9," \
                        "leftx:a0,lefty:a1,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,"
#define USUAL_NO_HAT    "a:b0,b:b1,x:b2,y:b3,leftshoulder:b4,rightshoulder:b5,lefttrigger:b6,righttrigger:b7,back:b8,start:b9," \
                        "leftx:a0,lefty:a1,"
#define LEAST_BUTTONS   4       // fewer: not a gamepad (a pedal, a light...)

static void             section_of(int device, char section[TEXT])
{
    char                id[ID];

    SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(device), id, sizeof(id));
    snprintf(section, TEXT, "gamepad %s", id);
}

/* true: SDL can use it as a gamepad */
static bool             made_known(int device, const char *section)
{
    const char * const  id = section + strlen("gamepad ");
    char                line[1100];
    SDL_Joystick        *joystick;
    bool                usual;

    if (SDL_IsGameController(device))
        return true;
    if ((joystick = SDL_JoystickOpen(device)) == NULL)
        return false;
    usual = SDL_JoystickNumButtons(joystick) >= LEAST_BUTTONS && SDL_JoystickNumAxes(joystick) + SDL_JoystickNumHats(joystick) > 0;
    if (usual)
        snprintf(line, sizeof(line), "%s,gamepad,%s", id,
                 pc_config_get(section, "mapping", SDL_JoystickNumHats(joystick) > 0 ? USUAL : USUAL_NO_HAT));
    SDL_JoystickClose(joystick);
    return usual && SDL_GameControllerAddMapping(line) >= 0;
}

static void             read_menu_button(gamepad *g)
{
    if (!read_inputs(pc_config_get(g->section, MENU_BUTTON_NAME, MENU_BUTTON), false, g->menu))
        read_inputs(MENU_BUTTON, false, g->menu);
}

static void             plugged_in(int device)
{
    char                section[TEXT];
    gamepad             *g = pads;
    const char          *name;

    while (g < pads + PC_PADS && g->pad != NULL)
        ++g;
    if (g == pads + PC_PADS)
        return;
    section_of(device, section);
    if (!made_known(device, section) || SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(device)) != NULL)
        return;
    memset(g, 0, sizeof(*g));
    if ((g->pad = SDL_GameControllerOpen(device)) == NULL)
        return;
    name = SDL_JoystickNameForIndex(device);
    memcpy(g->section, section, sizeof(section));
    snprintf(g->name, sizeof(g->name), "%s", name != NULL ? name : "?");
    pc_config_put(section, "name", g->name);
    if (strcmp(pc_config_get(section, MENU_BUTTON_NAME, ""), "") == 0)      // (the first time, or settings of a version before)
    {
        pc_config_put(section, MENU_BUTTON_NAME, MENU_BUTTON);
        if (strcmp(pc_config_get(section, "start", "start"), "start") == 0)
            pc_config_put(section, "start", MENU_BUTTON);
    }
    read_controls(section, &g->controls);
    read_menu_button(g);
    g->stick_on = SDL_clamp(atoi(pc_config_get(section, "stick", STICK_ON)), LEAST_ON, MOST_ON);
    g->dead_zone = SDL_clamp(atoi(pc_config_get(section, "dead_zone", DEAD_ZONE)), 0, MOST_DEAD);
    g->can_shake = SDL_GameControllerHasRumble(g->pad);
    /* (2 axes only: the D-pad of a gamepad without a stick) */
    g->sticks = SDL_GameControllerHasAxis(g->pad, SDL_CONTROLLER_AXIS_LEFTX) && SDL_JoystickNumAxes(SDL_GameControllerGetJoystick(g->pad)) > 2;
    g->rumble = strcmp(pc_config_get(section, "rumble", "yes"), "no") != 0;
    pc_config_save();
    fprintf(stderr, "PC: gamepad %d plugged in: %s, %s\n", (int)(g - pads) + 1, g->name, g->can_shake ? "with rumble" : "no rumble");
    pc_ports_plugged((int)(g - pads));
}

static void             gone(SDL_JoystickID which)
{
    for (int i = 0; i < PC_PADS; ++i)
        if (pads[i].pad != NULL && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[i].pad)) == which)
        {
            fprintf(stderr, "PC: gamepad %d gone\n", i + 1);
            SDL_GameControllerClose(pads[i].pad);
            pads[i].pad = NULL;
            pc_ports_gone(i);
        }
}

static int              axis_of(const gamepad *g, input in)
{
    const int           value = SDL_GameControllerGetAxis(g->pad, (SDL_GameControllerAxis)in.number);

    return in.kind == AXIS_UP ? value : -value;
}

static bool             is_trigger(input in)
{
    return in.number == SDL_CONTROLLER_AXIS_TRIGGERLEFT || in.number == SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
}

static bool             is_pressed(const gamepad *g, input in, bool before)
{
    if (in.kind == BUTTON)
        return SDL_GameControllerGetButton(g->pad, (SDL_GameControllerButton)in.number);
    if (in.kind != AXIS_UP && in.kind != AXIS_DOWN)
        return false;
    return pc_axis_pressed(axis_of(g, in), is_trigger(in) ? TRIGGER_ON : g->stick_on, before);
}

/* A stick without the middle, where it is never quite still: from 0 at the edge of the dead zone to the end */
static void             stick(const gamepad *g, SDL_GameControllerAxis across, SDL_GameControllerAxis down, int *x, int *y)
{
    const float         a = SDL_GameControllerGetAxis(g->pad, across), b = SDL_GameControllerGetAxis(g->pad, down);
    const float         far = SDL_sqrtf(a * a + b * b), dead = (float)(g->dead_zone * AXIS_MOST / PERCENT);
    const float         part = far <= dead ? 0 : (far - dead) / ((float)AXIS_MOST - dead) * (float)AXIS_MOST / far;

    *x = SDL_clamp((int)(a * part), -AXIS_MOST, AXIS_MOST);
    *y = SDL_clamp((int)(b * part), -AXIS_MOST, AXIS_MOST);
}

/* L and R of the 3D pad go down little by little: the trigger that plays them, or all or nothing with a button */
static int              trigger(const gamepad *g, unsigned short key, unsigned short buttons)
{
    int                 most = 0;

    for (int b = 0; b < PC_BUTTONS; ++b)
        for (int k = 0; pc_buttons[b].key == key && k < ALTERNATIVES; ++k)
        {
            const input in = g->controls.of[b][k];
            const int   value = in.kind == AXIS_UP && is_trigger(in) ? axis_of(g, in) * 255 / AXIS_MOST :
                                in.kind != NOTHING && in.kind != AXIS_UP && (buttons & key) ? 255 : 0;

            most = SDL_max(most, value);
        }
    return most;
}

static void             read_gamepad(gamepad *g)
{
    int                 unused;

    memset(&g->state, 0, sizeof(g->state));
    if (g->pad == NULL)
        return;
    g->state.there = true;
    g->state.sticks = g->sticks;
    for (int b = 0; b < PC_BUTTONS; ++b)
    {
        unsigned char   held = 0;

        for (int k = 0; k < ALTERNATIVES; ++k)
        {
            const input in = g->controls.of[b][k];

            if (!is_pressed(g, in, g->held[b] >> k & 1))
                continue;
            held |= (unsigned char)(1 << k);
            if (in.kind == BUTTON || is_trigger(in))
                g->state.plain |= pc_buttons[b].key;
        }
        g->held[b] = held;
        g->state.buttons |= held ? pc_buttons[b].key : 0;
    }
    stick(g, SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY, &g->state.x, &g->state.y);
    stick(g, SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_AXIS_RIGHTY, &unused, &g->state.other_y);
    g->state.left = trigger(g, PC_PAD_L, g->state.buttons);
    g->state.right = trigger(g, PC_PAD_R, g->state.buttons);
}

/* Alt + Enter is the full screen: Enter isn't START then, nor any other button (pc_enter_is_start()) */
static void             read_keyboard(void)
{
    static _Bool        enter_used = false;
    const Uint8 * const down = SDL_GetKeyboardState(NULL);
    const bool          enter = pc_enter_is_start(down[SDL_SCANCODE_RETURN], (SDL_GetModState() & KMOD_ALT) != 0, &enter_used);

    memset(&keys_state, 0, sizeof(keys_state));
    keys_state.there = keys_state.keys = true;
    for (int b = 0; b < PC_BUTTONS; ++b)
        for (int k = 0; k < ALTERNATIVES; ++k)
        {
            const input in = keyboard.of[b][k];

            if (in.kind == KEY && (in.number == SDL_SCANCODE_RETURN ? enter : down[in.number]))
                keys_state.buttons |= pc_buttons[b].key;
        }
    keys_state.plain = keys_state.buttons;
}

/* What the game gets is nothing while the menu is there, nor after it until all is released: the button that closed it isn't
   for the game */
static bool             silent = false;
static bool             in_front = false;

void                    pc_controls_read(int who, pc_device *d)
{
    memset(d, 0, sizeof(*d));
    if (who == PC_KEYBOARD)
        *d = keys_state;
    else if (who >= 0 && who < PC_PADS)
        *d = pads[who].state;
    if (silent || !in_front)
        *d = (pc_device){.there = d->there, .keys = d->keys};
}

/*
** The mouse, and the keyboard as the Saturn's
*/
static struct { int dx, dy; } moved;

void                    pc_mouse_read(pc_mouse *m)
{
    int                 x, y;
    float               fx, fy;
    const Uint32        pressed = in_front && !silent ? SDL_GetMouseState(&x, &y) : 0;

    memset(m, 0, sizeof(*m));
    if (!in_front || silent)
        return;
    SDL_RenderWindowToLogical(pc_renderer, x, y, &fx, &fy);
    m->dx = moved.dx;
    m->dy = moved.dy;
    moved.dx = moved.dy = 0;
    fx -= (float)pc_window_side();
    m->inside = fx >= 0 && fy >= 0 && fx < PC_WIDTH && fy < PC_HEIGHT;
    m->x = SDL_clamp((int)fx, 0, PC_WIDTH - 1);
    m->y = SDL_clamp((int)fy, 0, PC_HEIGHT - 1);
    m->left = (pressed & SDL_BUTTON_LMASK) != 0;
    m->right = (pressed & SDL_BUTTON_RMASK) != 0;
    m->middle = (pressed & SDL_BUTTON_MMASK) != 0;
    m->start = (pressed & (SDL_BUTTON_X1MASK | SDL_BUTTON_X2MASK)) != 0;
}

/* The codes of the Saturn's keyboard */
static const struct { unsigned char key, code; } saturn_keys[] = {
    {SDL_SCANCODE_A, 28}, {SDL_SCANCODE_B, 50}, {SDL_SCANCODE_C, 33}, {SDL_SCANCODE_D, 35}, {SDL_SCANCODE_E, 36}, {SDL_SCANCODE_F, 43},
    {SDL_SCANCODE_G, 52}, {SDL_SCANCODE_H, 51}, {SDL_SCANCODE_I, 67}, {SDL_SCANCODE_J, 59}, {SDL_SCANCODE_K, 66}, {SDL_SCANCODE_L, 75},
    {SDL_SCANCODE_M, 58}, {SDL_SCANCODE_N, 49}, {SDL_SCANCODE_O, 68}, {SDL_SCANCODE_P, 77}, {SDL_SCANCODE_Q, 21}, {SDL_SCANCODE_R, 45},
    {SDL_SCANCODE_S, 27}, {SDL_SCANCODE_T, 44}, {SDL_SCANCODE_U, 60}, {SDL_SCANCODE_V, 42}, {SDL_SCANCODE_W, 29}, {SDL_SCANCODE_X, 34},
    {SDL_SCANCODE_Y, 53}, {SDL_SCANCODE_Z, 26}, {SDL_SCANCODE_1, 22}, {SDL_SCANCODE_2, 30}, {SDL_SCANCODE_3, 38}, {SDL_SCANCODE_4, 37},
    {SDL_SCANCODE_5, 46}, {SDL_SCANCODE_6, 54}, {SDL_SCANCODE_7, 61}, {SDL_SCANCODE_8, 62}, {SDL_SCANCODE_9, 70}, {SDL_SCANCODE_0, 69},
    {SDL_SCANCODE_RETURN, 90}, {SDL_SCANCODE_KP_ENTER, 25}, {SDL_SCANCODE_ESCAPE, 118}, {SDL_SCANCODE_BACKSPACE, 102}, {SDL_SCANCODE_TAB, 13},
    {SDL_SCANCODE_SPACE, 41}, {SDL_SCANCODE_MINUS, 78}, {SDL_SCANCODE_EQUALS, 85}, {SDL_SCANCODE_LEFTBRACKET, 84},
    {SDL_SCANCODE_RIGHTBRACKET, 91}, {SDL_SCANCODE_BACKSLASH, 93}, {SDL_SCANCODE_SEMICOLON, 76}, {SDL_SCANCODE_APOSTROPHE, 82},
    {SDL_SCANCODE_GRAVE, 14}, {SDL_SCANCODE_COMMA, 65}, {SDL_SCANCODE_PERIOD, 73}, {SDL_SCANCODE_SLASH, 74}, {SDL_SCANCODE_CAPSLOCK, 88},
    {SDL_SCANCODE_LSHIFT, 18}, {SDL_SCANCODE_RSHIFT, 89}, {SDL_SCANCODE_LCTRL, 20}, {SDL_SCANCODE_RCTRL, 24}, {SDL_SCANCODE_LALT, 17},
    {SDL_SCANCODE_RALT, 23}, {SDL_SCANCODE_RIGHT, 141}, {SDL_SCANCODE_LEFT, 134}, {SDL_SCANCODE_DOWN, 138}, {SDL_SCANCODE_UP, 137},
    {SDL_SCANCODE_DELETE, 133}, {SDL_SCANCODE_HOME, 135}, {SDL_SCANCODE_END, 136}, {SDL_SCANCODE_F1, 5}, {SDL_SCANCODE_F2, 6},
    {SDL_SCANCODE_F3, 4}, {SDL_SCANCODE_F4, 12}, {SDL_SCANCODE_F5, 3}, {SDL_SCANCODE_F6, 11}, {SDL_SCANCODE_F7, 131}, {SDL_SCANCODE_F8, 10},
    {SDL_SCANCODE_F9, 1}, {SDL_SCANCODE_F10, 9}, {SDL_SCANCODE_F11, 120}, {SDL_SCANCODE_F12, 7}};
/* The ones that are the buttons of a pad too, on the Saturn's */
static const struct { unsigned char key; unsigned short button; } pad_keys[] = {
    {SDL_SCANCODE_UP, PC_PAD_UP}, {SDL_SCANCODE_DOWN, PC_PAD_DOWN}, {SDL_SCANCODE_LEFT, PC_PAD_LEFT}, {SDL_SCANCODE_RIGHT, PC_PAD_RIGHT},
    {SDL_SCANCODE_Z, PC_PAD_A}, {SDL_SCANCODE_X, PC_PAD_B}, {SDL_SCANCODE_C, PC_PAD_C}, {SDL_SCANCODE_A, PC_PAD_X},
    {SDL_SCANCODE_S, PC_PAD_Y}, {SDL_SCANCODE_D, PC_PAD_Z}, {SDL_SCANCODE_Q, PC_PAD_L}, {SDL_SCANCODE_E, PC_PAD_R},
    {SDL_SCANCODE_RETURN, PC_PAD_START}};
#define TYPED           64
static struct { unsigned char code; bool pressed; } typed[TYPED];   // what the game hasn't read yet
static unsigned int     typed_in = 0, typed_out = 0;

static void             type(int key, bool pressed)
{
    for (size_t i = 0; i < SDL_arraysize(saturn_keys) && typed_in - typed_out < TYPED; ++i)
        if (saturn_keys[i].key == key)
        {
            typed[typed_in % TYPED].code = saturn_keys[i].code;
            typed[typed_in++ % TYPED].pressed = pressed;
        }
}

_Bool                   pc_keyboard_read(unsigned short *buttons, unsigned char *code, _Bool *pressed)
{
    const Uint8 * const down = SDL_GetKeyboardState(NULL);

    *buttons = 0;
    for (size_t i = 0; in_front && !silent && i < SDL_arraysize(pad_keys); ++i)
        *buttons |= down[pad_keys[i].key] ? pad_keys[i].button : 0;
    if (typed_in == typed_out)
        return 0;
    *code = typed[typed_out % TYPED].code;
    *pressed = typed[typed_out++ % TYPED].pressed;
    return 1;
}

/*
** What they are called
*/
/* What's printed on a button of this kind of gamepad. A Steam Deck shows its own as an Xbox gamepad's (Steam says so) */
static const char       *printed(SDL_GameController *pad, input in)
{
    static const struct { input in; const char *xbox, *deck, *playstation; } all[] = {
        {{BUTTON, SDL_CONTROLLER_BUTTON_DPAD_UP}, "UP", "UP", "UP"}, {{BUTTON, SDL_CONTROLLER_BUTTON_DPAD_DOWN}, "DOWN", "DOWN", "DOWN"},
        {{BUTTON, SDL_CONTROLLER_BUTTON_DPAD_LEFT}, "LEFT", "LEFT", "LEFT"}, {{BUTTON, SDL_CONTROLLER_BUTTON_DPAD_RIGHT}, "RIGHT", "RIGHT", "RIGHT"},
        {{BUTTON, SDL_CONTROLLER_BUTTON_A}, "A", "A", "CROSS"}, {{BUTTON, SDL_CONTROLLER_BUTTON_B}, "B", "B", "CIRCLE"},
        {{BUTTON, SDL_CONTROLLER_BUTTON_X}, "X", "X", "SQUARE"}, {{BUTTON, SDL_CONTROLLER_BUTTON_Y}, "Y", "Y", "TRIANGLE"},
        {{BUTTON, SDL_CONTROLLER_BUTTON_LEFTSHOULDER}, "LB", "L1", "L1"}, {{BUTTON, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER}, "RB", "R1", "R1"},
        {{AXIS_UP, SDL_CONTROLLER_AXIS_TRIGGERLEFT}, "LT", "L2", "L2"}, {{AXIS_UP, SDL_CONTROLLER_AXIS_TRIGGERRIGHT}, "RT", "R2", "R2"},
        {{BUTTON, SDL_CONTROLLER_BUTTON_START}, "MENU", "MENU", "OPTIONS"}, {{BUTTON, SDL_CONTROLLER_BUTTON_BACK}, "VIEW", "VIEW", "SHARE"},
        {{BUTTON, SDL_CONTROLLER_BUTTON_LEFTSTICK}, "LS", "L3", "L3"}, {{BUTTON, SDL_CONTROLLER_BUTTON_RIGHTSTICK}, "RS", "R3", "R3"}};
    const SDL_GameControllerType type = SDL_GameControllerGetType(pad);
    const char * const  deck = getenv("SteamDeck");

    for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); ++i)
        if (all[i].in.kind == in.kind && all[i].in.number == in.number)
            return type == SDL_CONTROLLER_TYPE_PS3 || type == SDL_CONTROLLER_TYPE_PS4 || type == SDL_CONTROLLER_TYPE_PS5 ? all[i].playstation :
                   deck != NULL && deck[0] == '1' ? all[i].deck : all[i].xbox;
    if (in.kind != BUTTON)
        return in.number == SDL_CONTROLLER_AXIS_LEFTX || in.number == SDL_CONTROLLER_AXIS_LEFTY ? "STICK" : "STICK 2";
    return SDL_GameControllerGetStringForButton((SDL_GameControllerButton)in.number);
}

/* What's printed on a key of this player's keyboard: Q on a French one, where the others have A. name: kept until the next
   time, one for each button (a game writes several in a sentence) */
static const char       *printed_key(int key, char name[TEXT])
{
    const char          *text = SDL_GetKeyName(SDL_GetKeyFromScancode((SDL_Scancode)key));

    if (key == SDL_SCANCODE_RETURN)
        return "ENTER";
    for (const char *c = text; *c != 0; ++c)
        if ((unsigned char)*c >= 0x80)      // (a letter that the font of a game may not have)
            text = SDL_GetScancodeName((SDL_Scancode)key);
    snprintf(name, TEXT, "%s", text);
    return SDL_strupr(name);
}

static const char       *name_of(const gamepad *g, input in, char name[TEXT])
{
    return in.kind == NOTHING ? "" : in.kind == KEY ? printed_key(in.number, name) : printed(g->pad, in);
}

const char              *pc_gamepad_key_name(int gamepad, unsigned short key)
{
    static char         names[PC_BUTTONS][TEXT];
    const bool          pad = gamepad >= 0 && gamepad < PC_PADS && pads[gamepad].pad != NULL;

    for (int b = 0; b < PC_BUTTONS; ++b)
        if (pc_buttons[b].key == key)
            return name_of(pad ? &pads[gamepad] : NULL, (pad ? &pads[gamepad].controls : &keyboard)->of[b][0], names[b]);
    return "";
}

/*
** The motors. A speed is sent with a time, and sent again before it's over: a motor never goes on for long after a program that
** crashed
*/
#define SENT_FOR        1000    // ms
static void             shake(void)
{
    static unsigned int sent[PC_PADS];
    static Uint32       when[PC_PADS];
    unsigned int        speeds[PC_PADS];

    pc_ports_shake(speeds);
    for (int i = 0; i < PC_PADS; ++i)
    {
        const unsigned int now = in_front && !silent ? speeds[i] : 0;

        if (pads[i].pad == NULL || !pads[i].rumble || !pads[i].can_shake)
            sent[i] = 0;
        else if (now != sent[i] || (now != 0 && SDL_GetTicks() - when[i] > SENT_FOR / 2))
        {
            SDL_GameControllerRumble(pads[i].pad, (Uint16)((now >> 8 & 255) * 257), (Uint16)((now & 255) * 257), SENT_FOR);
            sent[i] = now;
            when[i] = SDL_GetTicks();
        }
    }
}

_Bool                   pc_gamepad_shakes(int gamepad)
{
    return gamepad >= 0 && gamepad < PC_PADS && pads[gamepad].pad != NULL && pads[gamepad].rumble && pads[gamepad].can_shake;
}

/* (closed, a gamepad gets what was still to be sent to it) */
void                    pc_gamepad_stop(void)
{
    for (int i = 0; i < PC_PADS; ++i)
        if (pads[i].pad != NULL)
        {
            SDL_GameControllerRumble(pads[i].pad, 0, 0, 0);
            SDL_GameControllerClose(pads[i].pad);
            pads[i].pad = NULL;
        }
}

/*
** For the menu
*/
#define LISTEN_MS       6000
static int              listened_device, listened_button = -1;
static Uint32           listened_since;

static const char       *section_name(int device) { return device == PC_KEYBOARD ? KEYBOARD_SECTION : pads[device].section; }
static controls         *controls_of(int device) { return device == PC_KEYBOARD ? &keyboard : &pads[device].controls; }

_Bool                   pc_controls_there(int device)
{
    return device == PC_KEYBOARD || (device >= 0 && device < PC_PADS && pads[device].pad != NULL);
}

const char              *pc_controls_name(int device)
{
    static char         text[TEXT];

    if (device == PC_KEYBOARD)
        return pc_text("The keyboard");
    snprintf(text, sizeof(text), "%d: %.18s", device + 1, pads[device].name);
    return text;
}

const char              *pc_controls_text(int device, int button)
{
    static char         text[TEXT];
    char                name[TEXT];

    text[0] = 0;
    for (int k = 0; k < ALTERNATIVES; ++k)
    {
        const input     in = button != PC_MENU_BUTTON ? controls_of(device)->of[button][k] : device == PC_KEYBOARD ? menu_key[k] : pads[device].menu[k];

        if (in.kind != NOTHING)
        {
            if (text[0] != 0)
                snprintf(text + strlen(text), sizeof(text) - strlen(text), " %s ", pc_text("or"));
            snprintf(text + strlen(text), sizeof(text) - strlen(text), "%s", pc_text(name_of(device == PC_KEYBOARD ? NULL : &pads[device], in, name)));
        }
    }
    return text;
}

void                    pc_controls_listen(int device, int button)
{
    listened_device = device;
    listened_button = button;
    listened_since = SDL_GetTicks();
}

_Bool                   pc_controls_listening(void)
{
    if (listened_button >= 0 && SDL_GetTicks() - listened_since > LISTEN_MS)
        listened_button = -1;
    return listened_button >= 0;
}

/* (the settings are the ones of a kind of gamepad: all of this kind) */
static void             read_again(int device)
{
    if (device == PC_KEYBOARD)
    {
        read_controls(KEYBOARD_SECTION, &keyboard);
        read_menu_key();
    }
    for (int i = 0; device != PC_KEYBOARD && i < PC_PADS; ++i)
        if (pads[i].pad != NULL && strcmp(pads[i].section, pads[device].section) == 0)
        {
            read_controls(pads[i].section, &pads[i].controls);
            read_menu_button(&pads[i]);
        }
}

/* The button listened for is this one now. If another had it, they are exchanged: none is lost */
static void             heard(input in)
{
    controls * const    c = controls_of(listened_device);
    const char * const  section = section_name(listened_device);
    const int           b = listened_button;
    char                text[TEXT], old[TEXT];

    listened_button = -1;
    if (in.kind == KEY)
        snprintf(text, sizeof(text), "%s", SDL_GetScancodeName((SDL_Scancode)in.number));
    else if (in.kind == BUTTON)
        snprintf(text, sizeof(text), "%s", SDL_GameControllerGetStringForButton((SDL_GameControllerButton)in.number));
    else
        snprintf(text, sizeof(text), "%s%s", SDL_GameControllerGetStringForAxis((SDL_GameControllerAxis)in.number),
                 is_trigger(in) ? "" : in.kind == AXIS_UP ? "+" : "-");
    if (text[0] == 0)
        return;
    if (b == PC_MENU_BUTTON)
    {
        pc_config_put(section, listened_device == PC_KEYBOARD ? "menu" : MENU_BUTTON_NAME, text);
        read_again(listened_device);
        return;
    }
    snprintf(old, sizeof(old), "%s", pc_config_get(section, pc_buttons[b].name, first_of(b, in.kind == KEY)));
    for (int other = 0; other < PC_BUTTONS; ++other)
        for (int k = 0; other != b && k < ALTERNATIVES; ++k)
            if (c->of[other][k].kind == in.kind && c->of[other][k].number == in.number)
                pc_config_put(section, pc_buttons[other].name, old);
    pc_config_put(section, pc_buttons[b].name, text);
    read_again(listened_device);
}

void                    pc_controls_reset(int device)
{
    for (int b = 0; b < PC_BUTTONS; ++b)
        pc_config_put(section_name(device), pc_buttons[b].name, first_of(b, device == PC_KEYBOARD));
    pc_config_put(section_name(device), device == PC_KEYBOARD ? "menu" : MENU_BUTTON_NAME, device == PC_KEYBOARD ? MENU_KEY : MENU_BUTTON);
    if (device != PC_KEYBOARD)
    {
        pc_controls_stick(device, atoi(STICK_ON) - pads[device].stick_on);
        pc_controls_dead_zone(device, atoi(DEAD_ZONE) - pads[device].dead_zone);
    }
    read_again(device);
}

static int              change_percent(int device, const char *name, int *percent, int step, int least, int most)
{
    char                text[8];

    if (step != 0)
    {
        *percent = SDL_clamp(*percent + step, least, most);
        snprintf(text, sizeof(text), "%d", *percent);
        pc_config_put(pads[device].section, name, text);
    }
    return *percent;
}

int                     pc_controls_stick(int device, int step)
{
    return change_percent(device, "stick", &pads[device].stick_on, step, LEAST_ON, MOST_ON);
}

int                     pc_controls_dead_zone(int device, int step)
{
    return change_percent(device, "dead_zone", &pads[device].dead_zone, step, 0, MOST_DEAD);
}

int                     pc_controls_rumble(int device, _Bool change)
{
    if (device == PC_KEYBOARD || !pads[device].can_shake)
        return -1;
    if (change)
    {
        pads[device].rumble = !pads[device].rumble;
        pc_config_put(pads[device].section, "rumble", pads[device].rumble ? "yes" : "no");
        if (pads[device].rumble)
            SDL_GameControllerRumble(pads[device].pad, AXIS_MOST, AXIS_MOST, SENT_FOR / 3);
    }
    return pads[device].rumble;
}

static bool             is_of_game(const gamepad *g, input in)
{
    for (int b = 0; b < PC_BUTTONS; ++b)
        for (int k = 0; k < ALTERNATIVES; ++k)
            if (g->controls.of[b][k].kind == in.kind && g->controls.of[b][k].number == in.number)
                return true;
    return false;
}

const char              *pc_controls_menu_key(void)
{
    static char         text[TEXT];
    char                name[TEXT];

    snprintf(text, sizeof(text), "%s", pc_text(name_of(NULL, menu_key[0], name)));
    for (int i = 0; i < PC_PADS; ++i)
        if (pads[i].pad != NULL)
        {
            snprintf(text + strlen(text), sizeof(text) - strlen(text), " %s %s%s", pc_text("or"), is_of_game(&pads[i], pads[i].menu[0]) ? pc_text("hold ") : "",
                     name_of(&pads[i], pads[i].menu[0], name));
            break;
        }
    return text;
}

/* What is pressed in the menu: the arrows and Enter, or the D-pad, the stick, A and B of any gamepad. Held, a direction comes
   back */
#define REPEAT_FIRST    400     // ms
#define REPEAT          90

/* A button that the game has too, START most often, opens the menu when it is held: pressed, it is the game's. Start and Back both
   do so at first: which is which is often wrong on a gamepad that isn't known */
#define HOLD            800     // ms

static bool             opens_menu(gamepad *g)
{
    bool                held = false;

    for (int k = 0; k < ALTERNATIVES; ++k)
        if (is_pressed(g, g->menu[k], false))
        {
            if (!is_of_game(g, g->menu[k]))
                return true;
            held = true;
        }
    if (!held || !g->menu_held)
        g->menu_since = SDL_GetTicks();
    g->menu_held = held;
    return held && SDL_GetTicks() - g->menu_since > HOLD;
}

static unsigned int     menu_held(void)
{
    static const struct { unsigned char key; unsigned int bit; } keys[] = {
        {SDL_SCANCODE_UP, PC_MENU_UP}, {SDL_SCANCODE_DOWN, PC_MENU_DOWN}, {SDL_SCANCODE_LEFT, PC_MENU_LEFT},
        {SDL_SCANCODE_RIGHT, PC_MENU_RIGHT}, {SDL_SCANCODE_RETURN, PC_MENU_OK}, {SDL_SCANCODE_SPACE, PC_MENU_OK},
        {SDL_SCANCODE_KP_ENTER, PC_MENU_OK}, {SDL_SCANCODE_BACKSPACE, PC_MENU_BACK}};
    static const struct { input in; unsigned int bit; } buttons[] = {
        {{BUTTON, SDL_CONTROLLER_BUTTON_DPAD_UP}, PC_MENU_UP}, {{BUTTON, SDL_CONTROLLER_BUTTON_DPAD_DOWN}, PC_MENU_DOWN},
        {{BUTTON, SDL_CONTROLLER_BUTTON_DPAD_LEFT}, PC_MENU_LEFT}, {{BUTTON, SDL_CONTROLLER_BUTTON_DPAD_RIGHT}, PC_MENU_RIGHT},
        {{AXIS_DOWN, SDL_CONTROLLER_AXIS_LEFTY}, PC_MENU_UP}, {{AXIS_UP, SDL_CONTROLLER_AXIS_LEFTY}, PC_MENU_DOWN},
        {{AXIS_DOWN, SDL_CONTROLLER_AXIS_LEFTX}, PC_MENU_LEFT}, {{AXIS_UP, SDL_CONTROLLER_AXIS_LEFTX}, PC_MENU_RIGHT},
        {{BUTTON, SDL_CONTROLLER_BUTTON_A}, PC_MENU_OK}, {{BUTTON, SDL_CONTROLLER_BUTTON_START}, PC_MENU_OK},
        {{BUTTON, SDL_CONTROLLER_BUTTON_B}, PC_MENU_BACK},
        {{BUTTON, SDL_CONTROLLER_BUTTON_BACK}, PC_MENU_BACK}};
    const Uint8 * const down = SDL_GetKeyboardState(NULL);
    unsigned int        held = 0;

    for (int k = 0; k < ALTERNATIVES; ++k)
        held |= menu_key[k].kind == KEY && down[menu_key[k].number] ? PC_MENU_KEY : 0;
    for (size_t i = 0; pc_menu_open && !(SDL_GetModState() & KMOD_ALT) && i < SDL_arraysize(keys); ++i)
        held |= down[keys[i].key] ? keys[i].bit : 0;
    for (int p = 0; p < PC_PADS; ++p)
    {
        if (pads[p].pad != NULL && opens_menu(&pads[p]))
        {
            held |= PC_MENU_KEY;
            continue;           // (still held as the menu opens: not a choice in it)
        }
        for (size_t i = 0; pads[p].pad != NULL && pc_menu_open && i < SDL_arraysize(buttons); ++i)
            held |= is_pressed(&pads[p], buttons[i].in, false) ? buttons[i].bit : 0;
    }
    return held;
}

unsigned int            pc_controls_menu(void)
{
    static unsigned int before = 0;
    static Uint32       next = 0;
    const unsigned int  held = in_front ? menu_held() : 0, all = PC_MENU_UP | PC_MENU_DOWN | PC_MENU_LEFT | PC_MENU_RIGHT;
    unsigned int        pressed = held & ~before;

    if (pressed != 0)
        next = SDL_GetTicks() + REPEAT_FIRST;
    else if ((held & all) && SDL_TICKS_PASSED(SDL_GetTicks(), next))
    {
        pressed = held & all;
        next = SDL_GetTicks() + REPEAT;
    }
    before = held;
    return pressed;
}

/*
** Each VBLANK, or each turn of the menu
*/
static bool             all_released(void)
{
    for (int i = 0; i < PC_PADS; ++i)
        if (pads[i].state.buttons != 0)
            return false;
    return keys_state.buttons == 0;
}

/* true: it was the one listened for, nobody else gets it */
static bool             listens(const SDL_Event *e)
{
    const bool          keys = listened_device == PC_KEYBOARD;
    input               in = {NOTHING, 0};

    if (!pc_controls_listening())
        return false;
    if (e->type == SDL_KEYDOWN && !e->key.repeat)
    {
        in = (input){KEY, e->key.keysym.scancode};
        /* (the key of the menu, or one that moves in it: no change) */
        if (!keys || (listened_button == PC_MENU_BUTTON ? in.number == SDL_SCANCODE_RETURN || in.number == SDL_SCANCODE_UP || in.number == SDL_SCANCODE_DOWN ||
                      in.number == SDL_SCANCODE_LEFT || in.number == SDL_SCANCODE_RIGHT || in.number == SDL_SCANCODE_SPACE : in.number == menu_key[0].number))
        {
            listened_button = -1;
            return true;
        }
    }
    else if (!keys && e->type == SDL_CONTROLLERBUTTONDOWN)
        in = (input){BUTTON, e->cbutton.button};
    else if (!keys && e->type == SDL_CONTROLLERAXISMOTION && abs(e->caxis.value) > AXIS_MOST * 3 / 5)
        in = (input){e->caxis.value > 0 ? AXIS_UP : AXIS_DOWN, e->caxis.axis};
    if (in.kind == NOTHING ||
        (!keys && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[listened_device].pad)) != (e->type == SDL_CONTROLLERBUTTONDOWN ? e->cbutton.which : e->caxis.which)))
        return false;
    heard(in);
    return true;
}

bool                    pc_controls_event(const SDL_Event *e)
{
    if (listens(e))
        return true;
    if (e->type == SDL_JOYDEVICEADDED)      // (the ones there at the start too)
        plugged_in(e->jdevice.which);
    else if (e->type == SDL_JOYDEVICEREMOVED)
        gone(e->jdevice.which);
    else if (e->type == SDL_MOUSEMOTION)
    {
        moved.dx += e->motion.xrel;
        moved.dy += e->motion.yrel;
    }
    else if ((e->type == SDL_KEYDOWN || e->type == SDL_KEYUP) && !pc_menu_open)
        type(e->key.keysym.scancode, e->type == SDL_KEYDOWN);
    return false;
}

void                    pc_controls_update(bool front)
{
    in_front = front;
    read_keyboard();
    for (int i = 0; i < PC_PADS; ++i)
        read_gamepad(&pads[i]);
    if (pc_menu_open)
        silent = true;
    else if (silent && all_released())
        silent = false;
    shake();
}

void                    pc_controls_open(void)
{
    read_controls(KEYBOARD_SECTION, &keyboard);
    read_menu_key();
}
