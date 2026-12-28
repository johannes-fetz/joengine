/** @file pc_gamepad_map.c
 *  @brief The Saturn's pad on what people have today: which button is which at first, a stick as a D-pad, who plays
 *
 *  Nothing of a system nor of SDL here.
 */
#include "pc_internal.h"

/* The keys by the names of a US keyboard, by their place: the same fingers on any keyboard. The buttons by the names of SDL,
   which are the Xbox gamepad's: C and Z, the Saturn's third column, are the bumpers */
const pc_button         pc_buttons[PC_BUTTONS] = {
    {PC_PAD_UP, "up", "Up", "dpup or lefty-"}, {PC_PAD_DOWN, "down", "Down", "dpdown or lefty+"},
    {PC_PAD_LEFT, "left", "Left", "dpleft or leftx-"}, {PC_PAD_RIGHT, "right", "Right", "dpright or leftx+"},
    {PC_PAD_A, "a", "A", "a"}, {PC_PAD_B, "b", "S", "b"}, {PC_PAD_C, "c", "D", "rightshoulder"},
    {PC_PAD_X, "x", "Q", "x"}, {PC_PAD_Y, "y", "W", "y"}, {PC_PAD_Z, "z", "E", "leftshoulder"},
    {PC_PAD_L, "l", "1", "lefttrigger"}, {PC_PAD_R, "r", "3", "righttrigger"}, {PC_PAD_START, "start", "Return", "start or back"}};

const char              *pc_saturn_name(const unsigned short key)
{
    static const struct { unsigned short key; const char *name; } all[] = {
        {PC_PAD_A, "A"}, {PC_PAD_B, "B"}, {PC_PAD_C, "C"}, {PC_PAD_X, "X"}, {PC_PAD_Y, "Y"}, {PC_PAD_Z, "Z"}, {PC_PAD_L, "L"},
        {PC_PAD_R, "R"}, {PC_PAD_START, "START"}};

    for (unsigned int i = 0; i < sizeof(all) / sizeof(all[0]); ++i)
        if (all[i].key == key)
            return all[i].name;
    return "";
}

/* A stick, and why it has two thresholds. A game sees a direction being pressed: in a game that turns 90 degrees a
   press, a stick held just at a single threshold trembles over it and turns twice. So a direction is pressed when the
   stick goes past one, and released only when it comes back under another, nearer the middle. At 55 (PC_STICK_ON), pushed
   fully, a second direction joins in from 33 degrees off the first one: a thumb pushing up isn't exactly straight, and it
   mustn't turn. The triggers are pulled, not pressed: the same */
#define AXIS_MOST       32767
#define PERCENT         100
#define RELEASED        70          // percent of the first threshold

_Bool                   pc_axis_pressed(const int value, const int on, const _Bool before)
{
    return value > AXIS_MOST / PERCENT * (before ? on * RELEASED / PERCENT : on);
}

/* The Saturn's D-pad is one piece of plastic: it can't be left and right at once, and a game needn't expect it. Here the
   D-pad and the stick, or two gamepads, can: neither then */
unsigned short          pc_pad_possible(unsigned short buttons)
{
    if ((buttons & (PC_PAD_LEFT | PC_PAD_RIGHT)) == (PC_PAD_LEFT | PC_PAD_RIGHT))
        buttons &= (unsigned short)~(PC_PAD_LEFT | PC_PAD_RIGHT);
    if ((buttons & (PC_PAD_UP | PC_PAD_DOWN)) == (PC_PAD_UP | PC_PAD_DOWN))
        buttons &= (unsigned short)~(PC_PAD_UP | PC_PAD_DOWN);
    return (buttons);
}

void                    pc_players_count(pc_players *p, int count)
{
    for (int i = count; i < p->count; ++i)
        p->player[i] = (pc_player){.who = PC_KEYBOARD};
    p->count = count;
}

void                    pc_players_read(pc_players *p)
{
    for (int i = 0; i < p->count; ++i)
        p->player[i].pressed = 0;
}

/* Whose it is, or whose it becomes. 0: one too many */
static pc_player        *player_of(pc_players *p, int who)
{
    if (p->count == 1)
        return &p->player[0];
    for (int i = 0; i < p->count; ++i)
        if (p->player[i].joined && p->player[i].who == who)
            return &p->player[i];
    for (int i = 0; i < p->count; ++i)
        if (!p->player[i].joined || p->player[i].away)
            return &p->player[i];
    return 0;
}

void                    pc_players_pressed(pc_players *p, int who, unsigned short buttons)
{
    pc_player * const   player = buttons ? player_of(p, who) : 0;

    if (player == 0)
        return;
    player->who = who;
    player->joined = 1;
    player->away = 0;
    player->pressed |= buttons;
}

void                    pc_players_gone(pc_players *p, int gamepad)
{
    for (int i = 0; i < p->count; ++i)
        if (p->player[i].joined && p->player[i].who == gamepad)
            p->player[i].away = 1;
}

/* (first to the one who had this number: with several gone, each gets their own back) */
void                    pc_players_plugged(pc_players *p, int gamepad)
{
    for (int same = 1; same >= 0; --same)
        for (int i = 0; i < p->count; ++i)
            if (p->player[i].away && (!same || p->player[i].who == gamepad))
            {
                p->player[i].who = gamepad;
                p->player[i].away = 0;
                return;
            }
    /* The first player hasn't pressed anything yet: it is a gamepad rather than the keyboard */
    if (!p->player[0].joined && p->player[0].who == PC_KEYBOARD)
        p->player[0].who = gamepad;
}

_Bool                   pc_players_there(const pc_players *p, int player)
{
    return !p->player[player].away && (player == 0 || p->player[player].joined);
}

void                    pc_rumble_ask(pc_rumble *r, int strong, int weak, int vblanks)
{
    const int           asked[2] = {strong, weak};

    for (int m = 0; m < 2; ++m)
        if (vblanks <= 0)
            r->left[m] = 0;
        else if (asked[m] > 0 && (r->left[m] == 0 || asked[m] >= r->level[m]))
        {
            r->level[m] = asked[m] > 255 ? 255 : asked[m];
            r->left[m] = vblanks;
        }
}

unsigned int            pc_rumble_step(pc_rumble *r)
{
    unsigned int        speeds = 0;

    for (int m = 0; m < 2; ++m)
        if (r->left[m] > 0)
        {
            speeds |= (unsigned int)r->level[m] << (m == 0 ? 8 : 0);
            --r->left[m];
        }
    return speeds;
}
