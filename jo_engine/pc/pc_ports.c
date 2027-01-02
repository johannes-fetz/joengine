/** @file pc_ports.c
 *  @brief The 2 ports of the Saturn: what is plugged in them, and which keyboard, gamepad or mouse plays with it
 *
 *  The SMPC of the Saturn sends some bytes for each port: how many devices, then their kind and their data. The same bytes
 *  are made here (__jo_pc_peripherals()): the engine reads a multitap, a mouse or a steering wheel as on the Saturn.
 *
 *  Each port holds a device, or a multitap with 6 of them: 12 slots, numbered as jo_inputs. What is in a slot comes from
 *  the settings (part [saturn]): "3dpad", or "3dpad by gamepad 2". "auto" is what the game reads (jo_pc.py looks for it, the
 *  makefile can say it) for the kind, and for who plays: the next player who presses something.
 *
 *  Nothing of a system nor of SDL here.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../jo/pc.h"
#include "pc_internal.h"
#include "pc_saturn.h"

#define PORTS           2
#define PER_PORT        6
#define NOBODY          -100        // who: nobody
#define BY_AUTO         -101        // by: the next player
#define BY              " by "
#define SECTION         "saturn"

typedef enum { AUTO, NOTHING, PAD, PAD_3D, STICK, WHEEL, MOUSE, SHUTTLE_MOUSE, KEYBOARD, GUN, MULTITAP, KINDS } kind;

/* id: of the SMPC, its low 4 bits are the count of bytes. player: somebody with buttons plays with it */
static const struct { const char *name, *label; unsigned char id; _Bool player; } kinds[KINDS] = {
    {"auto", "Automatic", 0, 0}, {"nothing", "Nothing", 0xFF, 0}, {"pad", "Control pad", 0x02, 1}, {"3dpad", "3D pad (analog)", 0x16, 1},
    {"stick", "Mission stick", 0x15, 1}, {"wheel", "Racing wheel", 0x13, 1}, {"mouse", "Mouse", 0x23, 0},
    {"shuttlemouse", "Shuttle mouse", 0xE3, 0}, {"keyboard", "Keyboard", 0x34, 0}, {"gun", "Light gun", 0xA0, 0},
    {"multitap", "Multitap", 0, 0}};

typedef struct { kind kind; int by; } choice;
static choice           settings[PORTS + PORTS * PER_PORT];     // the 2 ports, then the 6 slots of each multitap
static kind             game_kind = PAD;        // what the game reads: "port1=" of the makefile or of jo_pc.py
static _Bool            sticks_there = 0;       // a gamepad with a stick is plugged in
static kind             game_other = AUTO;      // "port2=": AUTO, as the port 1 when there is a second player
static int              game_players = 1;       // "players=" of the same: the most it can have
static int              plugged = 0;            // the gamepads there, and the keyboard if somebody plays with it beside them
static int              asked_players = 0;      // jo_input_set_player_count(), 0: never called
static int              language = -1;          // -1: the computer's
static int              language_of_game = -1;  // set by the game (-1: it did not), not kept after it

void                    pc_ports_state(void)
{
    pc_state_part(&asked_players, sizeof(asked_players));
    pc_state_part(&language_of_game, sizeof(language_of_game));
}

/* What is in each slot now */
typedef struct { kind kind; int who, player; _Bool there; } slot;
static slot             slots[PC_SLOTS];
static _Bool            tapped[PORTS];
static pc_players       players = {.count = 1, .player = {{.who = PC_KEYBOARD}}};
static pc_device        states[PC_SLOTS];
static pc_rumble        rumbles[PC_SLOTS];

/* What only moves little by little: a stick played with keys, the throttle, where a gun aims */
#define AXIS_MIDDLE     128
#define AXIS_END        127
#define KEYS_STEP       24          // of 127, a VBLANK: a key held pushes a stick to its end in 1/10 s
#define THROTTLE_STEP   5           // of 255
#define AIM_PARTS       256         // parts of a dot
#define AIM_SPEED       6           // dots a VBLANK, the stick at its end
#define STICK_SHIFT     8           // 32767 to 127
static struct { int x, y, left, right, throttle, aim_x, aim_y; } moves[PC_SLOTS];

/*
** The settings
*/
static const char       *setting_name(int n, char out[16])
{
    if (n < PORTS)
        snprintf(out, 16, "port%d", n + 1);
    else
        snprintf(out, 16, "port%d_%d", (n - PORTS) / PER_PORT + 1, (n - PORTS) % PER_PORT + 1);
    return out;
}

static _Bool            read_choice(const char *text, choice *to)
{
    const char * const  by = strstr(text, BY);
    const size_t        length = by != NULL ? (size_t)(by - text) : strlen(text);
    int                 number;

    to->by = BY_AUTO;
    if (by != NULL && strcmp(by + strlen(BY), "keyboard") == 0)
        to->by = PC_KEYBOARD;
    else if (by != NULL && strcmp(by + strlen(BY), "mouse") == 0)
        to->by = PC_MOUSE;
    else if (by != NULL && sscanf(by + strlen(BY), "gamepad %d", &number) == 1 && number >= 1 && number <= PC_PADS)
        to->by = number - 1;
    for (int k = 0; k < KINDS; ++k)
        if (strlen(kinds[k].name) == length && strncmp(kinds[k].name, text, length) == 0)
        {
            to->kind = (kind)k;
            return 1;
        }
    return 0;
}

static void             write_choice(int n)
{
    char                name[16], text[64];
    const choice        c = settings[n];

    snprintf(text, sizeof(text), "%s", kinds[c.kind].name);
    if (c.by == PC_KEYBOARD)
        snprintf(text, sizeof(text), "%s" BY "keyboard", kinds[c.kind].name);
    else if (c.by == PC_MOUSE)
        snprintf(text, sizeof(text), "%s" BY "mouse", kinds[c.kind].name);
    else if (c.by >= 0)
        snprintf(text, sizeof(text), "%s" BY "gamepad %d", kinds[c.kind].name, c.by + 1);
    pc_config_put(SECTION, setting_name(n, name), text);
}

/* "NAME=VALUE" of the makefile (game) or of the command line. false: not one of these */
_Bool                   pc_ports_set(const char *text, _Bool game)
{
    const char * const  equal = strchr(text, '=');
    char                name[16];
    choice              c;

    if (equal == NULL)
        return 0;
    if (strncmp(text, "players=", 8) == 0)
    {
        game_players = atoi(equal + 1);
        game_players = game_players < 1 ? 1 : game_players > PC_SLOTS ? PC_SLOTS : game_players;
        return 1;
    }
    if (strncmp(text, "language=", 9) == 0)
    {
        language = atoi(equal + 1);
        return 1;
    }
    for (int n = 0; n < PORTS + PORTS * PER_PORT; ++n)
        if (strlen(setting_name(n, name)) == (size_t)(equal - text) && strncmp(name, text, (size_t)(equal - text)) == 0 && read_choice(equal + 1, &c))
        {
            if (game && n == 0)
                game_kind = c.kind;
            else if (game && n == 1)
                game_other = c.kind;
            else
                settings[n] = c;
            return 1;
        }
    return 0;
}

static const char * const languages[] = {"english", "german", "french", "spanish", "italian", "japanese"};
#define LANGUAGES       ((int)(sizeof(languages) / sizeof(languages[0])))

/* The multitaps are in the file only when there is one */
static void             tap_settings(int port)
{
    char                name[16];

    if (settings[port].kind != MULTITAP)
        return;
    for (int n = PORTS + port * PER_PORT; n < PORTS + (port + 1) * PER_PORT; ++n)
        read_choice(pc_config_get(SECTION, setting_name(n, name), kinds[AUTO].name), &settings[n]);
}

void                    pc_ports_open(void)
{
    char                name[16];
    const char          *text;

    for (int n = 0; n < PORTS + PORTS * PER_PORT; ++n)
        settings[n].by = BY_AUTO;
    for (int port = 0; port < PORTS; ++port)
    {
        text = pc_config_get(SECTION, setting_name(port, name), kinds[AUTO].name);
        if (!read_choice(text, &settings[port]))
            fprintf(stderr, "PC: settings, [" SECTION "] %s = %s isn't understood\n", name, text);
        tap_settings(port);
    }
    text = pc_config_get(SECTION, "language", kinds[AUTO].name);
    for (int i = 0; i < LANGUAGES; ++i)
        if (strcmp(languages[i], text) == 0)
            language = i;
}

/*
** Who has what
*/
/* What "auto" is for a player: what the game reads. A control pad only: the one with a stick when there is one on this computer (its
   stick is the D-pad too for such a game) */
static kind             kind_of_player(void)
{
    return !kinds[game_kind].player ? PAD : game_kind == PAD && sticks_there ? PAD_3D : game_kind;
}

static void             put_in_slot(slot *s, kind k, choice c, int *player, _Bool *mouse_taken)
{
    s->kind = k == AUTO ? kind_of_player() : k;
    s->player = -1;
    s->who = NOBODY;
    s->there = 0;
    if (s->kind == NOTHING || s->kind == MULTITAP)
    {
        s->kind = NOTHING;
        return;
    }
    s->who = c.by;
    if (s->kind == KEYBOARD)
        s->who = PC_KEYBOARD;
    else if (s->kind == MOUSE || s->kind == SHUTTLE_MOUSE)
        s->who = PC_MOUSE;
    else if (s->kind == GUN && c.by == BY_AUTO && !*mouse_taken)
        s->who = PC_MOUSE;
    else if (s->who == BY_AUTO || (s->who == PC_MOUSE && s->kind != GUN))
        s->player = (*player)++;
    *mouse_taken |= s->who == PC_MOUSE;
}

static void             fill_slots(void)
{
    /* With more than 2 players, a multitap comes with the third gamepad plugged in, and a second one with the eighth */
    const int           wanted = asked_players > 0 ? asked_players : game_players <= 2 || plugged < 2 ? (game_players < 2 ? 1 : 2) :
                                 plugged < game_players ? plugged : game_players;
    int                 player = 0;
    _Bool               mouse_taken = 0;

    for (int port = 0; port < PORTS; ++port)
    {
        choice          c = settings[port];

        if (c.kind == AUTO)
            c.kind = port == 1 && game_other != AUTO ? game_other : port == 0 ? (wanted > 2 ? MULTITAP : kinds[game_kind].player ? kind_of_player() : game_kind) :
                     wanted > PER_PORT + 1 ? MULTITAP : wanted >= 2 && (settings[0].kind != MULTITAP || wanted > PER_PORT) ? kind_of_player() : NOTHING;
        tapped[port] = c.kind == MULTITAP;
        for (int i = 0; i < PER_PORT; ++i)
        {
            const choice own = settings[PORTS + port * PER_PORT + i];

            if (tapped[port])
                put_in_slot(&slots[port * PER_PORT + i], own.kind == GUN ? NOTHING : own.kind, own, &player, &mouse_taken);
            else
                put_in_slot(&slots[port * PER_PORT + i], i == 0 ? c.kind : NOTHING, c, &player, &mouse_taken);
        }
    }
    pc_players_count(&players, player > 0 ? player : 1);
}

/* This device is somebody's by the settings, or the Saturn's keyboard: it doesn't play for the others */
static _Bool            is_taken(int device)
{
    for (int i = 0; i < PC_SLOTS; ++i)
        if (slots[i].player < 0 && slots[i].who == device)
            return 1;
    return 0;
}

static int              toward(int from, int to, int step)
{
    return from < to ? (from + step > to ? to : from + step) : (from - step < to ? to : from - step);
}

static int              keys_axis(unsigned short buttons, unsigned short less, unsigned short more, int end)
{
    return ((buttons & more) != 0) * end - ((buttons & less) != 0) * end;
}

static void             move(int i)
{
    const pc_device     *d = &states[i];
    const int           x = d->keys ? keys_axis(d->buttons, PC_PAD_LEFT, PC_PAD_RIGHT, AXIS_END) : d->x >> STICK_SHIFT;
    const int           y = d->keys ? keys_axis(d->buttons, PC_PAD_UP, PC_PAD_DOWN, AXIS_END) : d->y >> STICK_SHIFT;

    moves[i].x = toward(moves[i].x, x, d->keys ? KEYS_STEP : 2 * AXIS_MIDDLE);
    moves[i].y = toward(moves[i].y, y, d->keys ? KEYS_STEP : 2 * AXIS_MIDDLE);
    moves[i].left = toward(moves[i].left, d->keys ? keys_axis(d->buttons, 0, PC_PAD_L, 255) : d->left, d->keys ? 2 * KEYS_STEP : 256);
    moves[i].right = toward(moves[i].right, d->keys ? keys_axis(d->buttons, 0, PC_PAD_R, 255) : d->right, d->keys ? 2 * KEYS_STEP : 256);
    moves[i].throttle -= d->other_y * THROTTLE_STEP / 32767;
    moves[i].throttle = moves[i].throttle < 0 ? 0 : moves[i].throttle > 255 ? 255 : moves[i].throttle;
    if (slots[i].who == PC_MOUSE)
        return;
    moves[i].aim_x += moves[i].x * AIM_SPEED * AIM_PARTS / AXIS_END;
    moves[i].aim_y += moves[i].y * AIM_SPEED * AIM_PARTS / AXIS_END;
    moves[i].aim_x = moves[i].aim_x < 0 ? 0 : moves[i].aim_x > (PC_WIDTH - 1) * AIM_PARTS ? (PC_WIDTH - 1) * AIM_PARTS : moves[i].aim_x;
    moves[i].aim_y = moves[i].aim_y < 0 ? 0 : moves[i].aim_y > (PC_HEIGHT - 1) * AIM_PARTS ? (PC_HEIGHT - 1) * AIM_PARTS : moves[i].aim_y;
}

/* The game reads the stick itself in a race, and only the D-pad in its menus: there, the stick is the D-pad too. Once the stick is
   back in its middle: what was held for the race isn't for the menu */
#define NOT_READ_FOR    15          // VBLANKs
static unsigned int     stick_read_at = 0;
static _Bool            stick_is_read = 0;

void                    __jo_pc_stick_read(void)
{
    stick_read_at = pc_vblanks;
    stick_is_read = 1;
}

static void             is_stick_read(void)
{
    for (int i = 0; i < PC_SLOTS; ++i)
        if (states[i].buttons != states[i].plain)
            return;
    stick_is_read = stick_is_read && pc_vblanks - stick_read_at <= NOT_READ_FOR;
}

/* The state of all the devices, once a VBLANK. With one player, all that isn't somebody else's plays together */
static void             read_slots(void)
{
    pc_device           devices[PC_PADS + 1];       // the keyboard, then the gamepads
    unsigned short      plain = 0;

    fill_slots();
    pc_players_read(&players);
    plugged = 0;
    sticks_there = 0;
    for (int d = PC_KEYBOARD; d < PC_PADS; ++d)
    {
        pc_device_read(d, &devices[d + 1]);
        plugged += d != PC_KEYBOARD && devices[d + 1].there;
        sticks_there |= devices[d + 1].there && devices[d + 1].sticks;
        if (!devices[d + 1].there || is_taken(d))
            continue;
        pc_players_pressed(&players, d, devices[d + 1].buttons);
        plain |= devices[d + 1].plain;
    }
    for (int i = 0; plugged > 0 && i < players.count; ++i)
        plugged += players.count > 1 && players.player[i].joined && players.player[i].who == PC_KEYBOARD;
    for (int i = 0; i < PC_SLOTS; ++i)
    {
        slot * const    s = &slots[i];

        if (s->player >= 0)
        {
            s->who = pc_device_script() ? s->player : players.player[s->player].who;
            s->there = pc_device_script() ? s->player == 0 || players.count == 2 : pc_players_there(&players, s->player);
        }
        else
            s->there = s->kind != NOTHING;
        memset(&states[i], 0, sizeof(states[i]));
        if (s->who >= PC_KEYBOARD && s->who < PC_PADS)
        {
            states[i] = devices[s->who + 1];
            if (s->player < 0 || pc_device_script())
                s->there = (s->there || (s->player >= 0 && states[i].buttons != 0)) && states[i].there;
        }
        if (s->player >= 0 && players.count == 1 && !pc_device_script())
        {
            states[i].buttons = players.player[0].pressed;
            states[i].plain = plain;
        }
        states[i].buttons = pc_pad_possible(states[i].buttons);
        states[i].plain = pc_pad_possible(states[i].plain);
        if (s->there && kinds[s->kind].player | (s->kind == GUN))
            move(i);
    }
    is_stick_read();
}

/*
** The bytes of the SMPC
*/
#define MOUSE_LEFT      (1 << 0)
#define MOUSE_RIGHT     (1 << 1)
#define MOUSE_MIDDLE    (1 << 2)
#define MOUSE_START     (1 << 3)
#define MOUSE_X_SIGN    (1 << 4)
#define MOUSE_Y_SIGN    (1 << 5)
#define KEY_PRESSED     (1 << 3)
#define KEY_RELEASED    (1 << 0)
#define KEY_ALWAYS      ((1 << 1) | (1 << 2))

static unsigned int     mouse_bytes(unsigned char *to)
{
    pc_mouse            m;
    int                 dx, dy;

    pc_mouse_read(&m);
    dx = m.dx < -255 ? -255 : m.dx > 255 ? 255 : m.dx;
    dy = m.dy < -255 ? 255 : m.dy > 255 ? -255 : -m.dy;     // (up is positive there)
    to[0] = (unsigned char)((m.left ? MOUSE_LEFT : 0) | (m.right ? MOUSE_RIGHT : 0) | (m.middle ? MOUSE_MIDDLE : 0) |
                            (m.start ? MOUSE_START : 0) | (dx < 0 ? MOUSE_X_SIGN : 0) | (dy < 0 ? MOUSE_Y_SIGN : 0));
    to[1] = (unsigned char)dx;
    to[2] = (unsigned char)dy;
    return 3;
}

/* A key at a time, as it's pressed or released, and the ones that are the buttons of a pad on the Saturn's keyboard */
static unsigned int     keyboard_bytes(unsigned char *to)
{
    unsigned short      buttons;
    unsigned char       code;
    _Bool               pressed;
    const _Bool         one = pc_keyboard_read(&buttons, &code, &pressed);

    to[0] = (unsigned char)~(buttons >> 8);
    to[1] = (unsigned char)~buttons;
    to[2] = (unsigned char)(KEY_ALWAYS | (one ? pressed ? KEY_PRESSED : KEY_RELEASED : 0));
    to[3] = one ? code : 0;
    return 4;
}

static unsigned int     slot_bytes(int i, unsigned char *to)
{
    const slot          *s = &slots[i];
    unsigned short      buttons;

    if (!s->there || s->kind == NOTHING || s->kind == GUN)
    {
        to[0] = kinds[NOTHING].id;
        return 1;
    }
    to[0] = kinds[s->kind].id;
    if (s->kind == MOUSE || s->kind == SHUTTLE_MOUSE)
        return 1 + mouse_bytes(to + 1);
    if (s->kind == KEYBOARD)
        return 1 + keyboard_bytes(to + 1);
    /* (an analog stick isn't the D-pad too while the game reads it: with both it would take the D-pad, all or nothing) */
    buttons = s->kind == PAD || s->kind == WHEEL || !stick_is_read ? states[i].buttons : states[i].plain;
    to[1] = (unsigned char)~(buttons >> 8);
    to[2] = (unsigned char)~buttons;
    to[3] = (unsigned char)(AXIS_MIDDLE + moves[i].x);
    to[4] = (unsigned char)(AXIS_MIDDLE + moves[i].y);
    if (s->kind == PAD_3D)
    {
        to[5] = (unsigned char)moves[i].right;
        to[6] = (unsigned char)moves[i].left;
    }
    else if (s->kind == STICK)
        to[5] = (unsigned char)moves[i].throttle;
    return 1 + (to[0] & 15);
}

#define DIRECT          0xF0        // a device in the port itself, + how many
#define TAP             0x10        // a multitap

unsigned int            __jo_pc_peripherals(unsigned char *out)
{
    unsigned int        n = 0;

    read_slots();
    for (int port = 0; port < PORTS; ++port)
    {
        const int       first = port * PER_PORT;
        const _Bool     empty = !tapped[port] && (!slots[first].there || slots[first].kind == NOTHING || slots[first].kind == GUN);

        out[n++] = (unsigned char)(tapped[port] ? TAP | PER_PORT : empty ? DIRECT : DIRECT | 1);
        for (int i = 0; !empty && i < (tapped[port] ? PER_PORT : 1); ++i)
            n += slot_bytes(first + i, out + n);
    }
    return n;
}

/* The light gun. x, y: dots of the screen. A shot out of the screen (the right button): no light */
_Bool                   __jo_pc_gun(int port, unsigned short *buttons, short *x, short *y, _Bool *light)
{
    const int           i = port * PER_PORT;
    pc_mouse            m;
    int                 px = moves[i].aim_x / AIM_PARTS, py = moves[i].aim_y / AIM_PARTS;

    if (tapped[port] || slots[i].kind != GUN || !slots[i].there)
        return 0;
    *light = 1;
    if (slots[i].who == PC_MOUSE)
    {
        pc_mouse_read(&m);
        pc_put16(buttons, (m.left || m.right ? PC_PAD_A : 0) | (m.middle || m.start ? PC_PAD_START : 0));
        px = m.x;
        py = m.y;
        *light = m.inside && !m.right;
    }
    else
        pc_put16(buttons, states[i].buttons & (PC_PAD_A | PC_PAD_START));
    pc_put16(x, (unsigned int)(px * (pc_mode.width - 2 * pc_mode.side) / PC_WIDTH));
    pc_put16(y, (unsigned int)(py * pc_mode.height / PC_HEIGHT));
    return 1;
}

/* Where the guns played with a gamepad aim: the window draws a cross there */
_Bool                   pc_ports_aim(int port, int *x, int *y)
{
    const int           i = port * PER_PORT;

    if (tapped[port] || slots[i].kind != GUN || !slots[i].there || slots[i].who == PC_MOUSE)
        return 0;
    *x = moves[i].aim_x / AIM_PARTS;
    *y = moves[i].aim_y / AIM_PARTS;
    return 1;
}

pc_mouse_use            pc_ports_mouse(void)
{
    pc_mouse_use        use = PC_MOUSE_FREE;

    for (int i = 0; i < PC_SLOTS; ++i)
        if (slots[i].kind == MOUSE || slots[i].kind == SHUTTLE_MOUSE)
            return PC_MOUSE_HELD;
        else if (slots[i].kind == GUN && slots[i].who == PC_MOUSE)
            use = PC_MOUSE_AIMS;
    return use;
}

/*
** The rest that the engine asks of a player. slot: its place in jo_inputs
*/
void                    __jo_pc_set_player_count(int count)
{
    asked_players = count;
}

void                    pc_ports_plugged(int gamepad) { pc_players_plugged(&players, gamepad); }
void                    pc_ports_gone(int gamepad) { pc_players_gone(&players, gamepad); }

_Bool                   __jo_pc_has_rumble(int s)
{
    return s >= 0 && s < PC_SLOTS && slots[s].there && slots[s].who >= 0 && !pc_device_script() && pc_gamepad_shakes(slots[s].who);
}

_Bool                   __jo_pc_rumble(int s, int strong, int weak, int vblanks)
{
    if (s < 0 || s >= PC_SLOTS)
        return 0;
    pc_rumble_ask(&rumbles[s], strong, weak, vblanks);
    return __jo_pc_has_rumble(s);
}

void                    pc_ports_shake(unsigned int speeds[PC_PADS])
{
    memset(speeds, 0, PC_PADS * sizeof(*speeds));
    for (int i = 0; i < PC_SLOTS; ++i)
    {
        const unsigned int speed = pc_rumble_step(&rumbles[i]);

        if (slots[i].there && slots[i].who >= 0 && slots[i].who < PC_PADS)
            speeds[slots[i].who] = speed;
    }
}

const char              *__jo_pc_key_name(int s, unsigned short key)
{
    const int           who = s >= 0 && s < PC_SLOTS && slots[s].who >= PC_KEYBOARD ? slots[s].who : PC_KEYBOARD;

    return pc_device_script() ? pc_saturn_name(key) : pc_gamepad_key_name(who, key);
}

int                     __jo_pc_language(void)
{
    if (language_of_game >= 0)
        return language_of_game;
    return language >= 0 && language < LANGUAGES ? language : pc_device_script() ? 0 : pc_window_language();
}

void                    __jo_pc_set_language(int chosen)
{
    if (chosen >= 0 && chosen < LANGUAGES)
        language_of_game = chosen;
}

/*
** For the menu. n: a port, or 2 + 6 x port + a slot of its multitap
*/
int                     pc_ports_rows(int rows[PC_PORT_ROWS])
{
    int                 count = 0;

    for (int port = 0; port < PORTS; ++port)
    {
        rows[count++] = port;
        for (int i = 0; settings[port].kind == MULTITAP && i < PER_PORT; ++i)
            rows[count++] = PORTS + port * PER_PORT + i;
    }
    return count;
}

const char              *pc_ports_kind(int n) { return kinds[settings[n].kind].label; }

/* What "auto" is now */
const char              *pc_ports_now(int n)
{
    const int           s = n < PORTS ? n * PER_PORT : n - PORTS;

    return n < PORTS && tapped[n] ? kinds[MULTITAP].label : kinds[slots[s].kind].label;
}

const char              *pc_ports_by(int n)
{
    static char         text[24];
    const choice        c = settings[n];

    if (c.kind == NOTHING || c.kind == MULTITAP)
        return "";
    if (c.kind == MOUSE || c.kind == SHUTTLE_MOUSE)
        return "mouse";
    if (c.kind == KEYBOARD || c.by == PC_KEYBOARD)
        return "keyboard";
    if (c.by == PC_MOUSE)
        return "mouse";
    if (c.by == BY_AUTO)
        return c.kind == GUN ? "mouse" : "Who presses first";
    snprintf(text, sizeof(text), "%s %d", pc_text("gamepad"), c.by + 1);
    return text;
}

/* (no gun and no other multitap in a multitap) */
void                    pc_ports_change_kind(int n, int step)
{
    kind                k = settings[n].kind;

    do
        k = (kind)((k + KINDS + step) % KINDS);
    while (n >= PORTS && (k == GUN || k == MULTITAP));
    settings[n].kind = k;
    write_choice(n);
    if (n < PORTS)
        tap_settings(n);
}

void                    pc_ports_change_by(int n, int step)
{
    static const int    order[] = {BY_AUTO, PC_KEYBOARD, PC_MOUSE, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    const int           count = (int)(sizeof(order) / sizeof(order[0]));
    int                 at = 0;

    while (at < count - 1 && order[at] != settings[n].by)
        ++at;
    do
        at = (at + count + step) % count;
    while (order[at] == PC_MOUSE && settings[n].kind != GUN);
    settings[n].by = order[at];
    write_choice(n);
}

const char              *pc_ports_language(void)
{
    static const char * const labels[] = {"English", "Deutsch", "Français", "Español", "Italiano", "日本語"};

    return language < 0 ? "The computer's" : labels[language];
}

void                    pc_ports_change_language(int step)
{
    language_of_game = -1;
    language = (language + 1 + LANGUAGES + 1 + step) % (LANGUAGES + 1) - 1;
    pc_config_put(SECTION, "language", language < 0 ? kinds[AUTO].name : languages[language]);
}

void                    pc_ports_reset(void)
{
    for (int n = 0; n < PORTS + PORTS * PER_PORT; ++n)
    {
        const _Bool     in_file = n < PORTS || settings[(n - PORTS) / PER_PORT].kind == MULTITAP;

        settings[n] = (choice){AUTO, BY_AUTO};
        if (in_file)
            write_choice(n);
    }
}
