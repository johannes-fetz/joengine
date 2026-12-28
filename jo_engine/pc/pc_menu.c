/** @file pc_menu.c
 *  @brief The menu of the program (Escape, or Start held on a gamepad): the controls, what is plugged in the Saturn, the picture,
 *         the sound. The game waits meanwhile. And, as the game starts, the key that opens it.
 *
 *  Drawn in a picture of its own, put over the game's, in the dots of the screen: nothing of it is made bigger after. Nothing of a system nor of SDL
 *  here: what is pressed comes from pc_sdl_controls.c.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "pc_internal.h"

typedef enum { MAIN, CONTROLS, SATURN, IMAGE, SOUND, PAGES } page;
typedef enum { CONTINUE, OPEN, QUIT, DEVICE, BUTTON, STICK, DEAD_ZONE, SHAKES, FIRST_CONTROLS, PORT, LANGUAGE, FIRST_PORTS, SETTING,
               MAKERS, AS_SATURN, MOST_OF_ALL, BACK } action;

#define ROWS            48
#define TEXT            80
typedef struct { char label[TEXT], value[TEXT]; action action; int number; _Bool apart; } row;     // apart: a line above it, another part starts
static row              rows[ROWS];
static int              count;

_Bool                   pc_menu_open = 0;
static page             now = MAIN;
static int              chosen[PAGES];          // the row of each page
static int              device = PC_KEYBOARD;   // whose controls are shown
static _Bool            changed_picture = 0;

static const char * const titles[PAGES] = {"", "Controls", "Plugged in the Sega Saturn", "Video", "Sound"};

/*
** The rows
*/
static _Bool            apart = 0;              // the next one

static void             add(action a, int number, const char *label, const char *value)
{
    row * const         r = &rows[count];

    if (count == ROWS)
        return;
    ++count;
    snprintf(r->label, sizeof(r->label), "%s", pc_text(label));
    snprintf(r->value, sizeof(r->value), "%s", pc_text(value));
    r->action = a;
    r->number = number;
    r->apart = apart;
    apart = 0;
}

static void             add_settings(const char *section)
{
    for (int k = 0; k < pc_config_count(); ++k)
        if (pc_config_label(k, section) != NULL)
        {
            apart |= pc_config_starts_part(k);
            add(SETTING, k, pc_config_label(k, section), pc_config_shown(k));
        }
}

static void             controls_rows(void)
{
    char                value[TEXT];
    static const char * const names[PC_BUTTONS] = {"Up", "Down", "Left", "Right", "A", "B", "C", "X", "Y", "Z", "L", "R", "Start"};
    const int           rumble = pc_controls_rumble(device, 0);

    if (!pc_controls_there(device))
        device = PC_KEYBOARD;
    add(DEVICE, 0, "Device", pc_controls_name(device));
    apart = 1;
    for (int b = 0; b < PC_BUTTONS; ++b)
        add(BUTTON, b, names[b], pc_controls_listening() && chosen[CONTROLS] == count ? "Press it now..." : pc_controls_text(device, b));
    apart = 1;
    add(BUTTON, PC_MENU_BUTTON, "This menu", pc_controls_listening() && chosen[CONTROLS] == count ? "Press it now..." : pc_controls_text(device, PC_MENU_BUTTON));
    if (device != PC_KEYBOARD)
    {
        snprintf(value, sizeof(value), "%d%%", pc_controls_stick(device, 0));
        add(STICK, 0, "Stick as a D-pad", value);
        snprintf(value, sizeof(value), "%d%%", pc_controls_dead_zone(device, 0));
        add(DEAD_ZONE, 0, "Dead zone", value);
        if (rumble >= 0)
            add(SHAKES, 0, "Rumble", rumble ? "Yes" : "No");
    }
    apart = 1;
    add(FIRST_CONTROLS, 0, "As at first", "");
}

static void             saturn_rows(void)
{
    int                 ports[PC_PORT_ROWS];
    const int           n = pc_ports_rows(ports);
    char                label[TEXT], value[TEXT];

    for (int i = 0; i < n; ++i)
    {
        const char      *kind = pc_ports_kind(ports[i]), *by = pc_ports_by(ports[i]);

        if (ports[i] < 2)
            snprintf(label, sizeof(label), "%s %d", pc_text("Port"), ports[i] + 1);
        else
            snprintf(label, sizeof(label), "  %s %c", pc_text("Slot"), 'A' + (ports[i] - 2) % 6);
        if (strcmp(kind, pc_ports_now(ports[i])) != 0 && strcmp(kind, "Automatic") == 0)
            snprintf(value, sizeof(value), "Auto: %s", pc_text(pc_ports_now(ports[i])));
        else
            snprintf(value, sizeof(value), "%s%s%s", pc_text(kind), *by != 0 && strcmp(by, "Who presses first") != 0 ? " - " : "",
                     strcmp(by, "Who presses first") != 0 ? pc_text(by) : "");
        add(PORT, ports[i], label, value);
    }
    apart = 1;
    add(LANGUAGE, 0, "Console language", pc_ports_language());
    add(FIRST_PORTS, 0, "As at first", "");
}

static void             make_rows(void)
{
    count = 0;
    switch (now)
    {
    case MAIN:
        add(CONTINUE, 0, "Continue", "");
        for (int p = CONTROLS; p < PAGES; ++p)
            add(OPEN, p, titles[p], "");
        apart = 1;
        add_settings("menu");
        apart = 1;
        add(QUIT, 0, "Quit the game", "");
        break;
    case CONTROLS:
        controls_rows();
        break;
    case SATURN:
        saturn_rows();
        break;
    case IMAGE:
        add_settings("image");
        apart = 1;
        add(MAKERS, 0, "All: default", "");
        add(AS_SATURN, 0, "All: as on the Sega Saturn", "");
        add(MOST_OF_ALL, 0, "All: maximum", "");
        break;
    default:
        add_settings("sound");
    }
    apart = now != MAIN;
    if (apart)
        add(BACK, 0, "Back", "");
    if (chosen[now] >= count)
        chosen[now] = count - 1;
}

/*
** What is pressed
*/
static void             next_device(int step)
{
    do
        device = device + step < PC_KEYBOARD ? PC_PADS - 1 : device + step >= PC_PADS ? PC_KEYBOARD : device + step;
    while (!pc_controls_there(device));
}

/* step: -1 or 1, to the left or to the right; 0: Enter */
static void             act(const row *r, int step)
{
    const int           way = step != 0 ? step : 1;

    switch (r->action)
    {
    case CONTINUE: pc_menu_open = step != 0; break;
    case OPEN: now = step == 0 ? (page)r->number : now; break;
    case BACK: now = step == 0 ? MAIN : now; break;
    case QUIT:
        if (step == 0)
            pc_window_quit();
        break;
    case DEVICE: next_device(way); break;
    case BUTTON:
        if (step == 0)
            pc_controls_listen(device, r->number);
        break;
    case STICK: pc_controls_stick(device, way * 5); break;
    case DEAD_ZONE: pc_controls_dead_zone(device, way * 5); break;
    case SHAKES: pc_controls_rumble(device, 1); break;
    case FIRST_CONTROLS:
        if (step == 0)
            pc_controls_reset(device);
        break;
    case PORT:
        if (step != 0)
            pc_ports_change_kind(r->number, step);
        else
            pc_ports_change_by(r->number, 1);
        break;
    case LANGUAGE: pc_ports_change_language(way); break;
    case FIRST_PORTS:
        if (step == 0)
            pc_ports_reset();
        break;
    case SETTING:
        pc_config_change(r->number, way);
        if (pc_set.full_screen != pc_window_is_full())
            pc_window_set_full(pc_set.full_screen);
        break;
    case MAKERS:
    case AS_SATURN:
    case MOST_OF_ALL:
        if (step == 0)
            pc_config_image(r->action == MAKERS ? PC_IMAGE_DEFAULT : r->action == AS_SATURN ? PC_IMAGE_SATURN : PC_IMAGE_MOST);
        break;
    }
    if (now == IMAGE && (r->action == SETTING || ((r->action == MAKERS || r->action == AS_SATURN || r->action == MOST_OF_ALL) && step == 0)))
    {
        changed_picture = 1;
    }
}

void                    pc_menu_step(unsigned int pressed)
{
    if (!pc_menu_open)
    {
        if (pressed & PC_MENU_KEY)
        {
            pc_menu_open = 1;
            now = MAIN;
            chosen[MAIN] = 0;
            if (device == PC_KEYBOARD)          // (the first gamepad, if there is one)
                next_device(1);
        }
        return;
    }
    if (pc_controls_listening())
        return;
    make_rows();
    if (pressed & PC_MENU_KEY)
        pc_menu_open = 0;
    else if (pressed & PC_MENU_BACK)
    {
        pc_menu_open = now != MAIN;
        now = MAIN;
    }
    else if (pressed & PC_MENU_UP)
        chosen[now] = (chosen[now] + count - 1) % count;
    else if (pressed & PC_MENU_DOWN)
        chosen[now] = (chosen[now] + 1) % count;
    else if (pressed & (PC_MENU_LEFT | PC_MENU_RIGHT))
        act(&rows[chosen[now]], pressed & PC_MENU_LEFT ? -1 : 1);
    else if (pressed & PC_MENU_OK)
        act(&rows[chosen[now]], 0);
    if (!pc_menu_open)
        pc_config_save();
}

_Bool                   pc_menu_changed_picture(void)
{
    const _Bool         changed = changed_picture;

    changed_picture = 0;
    return changed;
}

/*
** The drawing: 0xAARRGGBB
*/
#define LETTER          16
#define ROW_HEIGHT      20
#define PART_HEIGHT     10          // between two parts, with a line in its middle
#define LINE            0xFF6078A0u
#define BAR             0xF02A5CA8u
#define WHITE           0xFFF4F6FAu
#define GREY            0xFFA8B4C8u
#define GOLD            0xFFFFC83Cu
#define TRACK           0xFF303C54u
#define LEFT            40
#define VALUES          304
#define MOST_VALUES     400
#define FIRST_ROW       56
#define WHOLE_ROOM      (PC_MENU_ACROSS - 2 * LEFT)
static unsigned int     *canvas;
static int              across, down;           // the dots of the canvas
static float            fine;                   // for one place of PC_MENU_ACROSS x PC_MENU_DOWN_TO, both ways

static int              dot_at(int place) { return (int)((float)place * fine + 0.5f); }

static void             box(int x, int y, int width, int height, unsigned int color)
{
    const int           right = dot_at(x + width) < across ? dot_at(x + width) : across, bottom = dot_at(y + height) < down ? dot_at(y + height) : down;

    for (int j = y < 0 ? 0 : dot_at(y); j < bottom; ++j)
        for (int i = x < 0 ? 0 : dot_at(x); i < right; ++i)
            canvas[j * across + i] = color;
}

/* A color over what is there, which lets the game be seen: 0xAARRGGBB */
#define FULL            255

static unsigned int     over(unsigned int under, unsigned int color, unsigned int part)
{
    const unsigned int  alpha = part + (under >> 24) * (FULL - part) / FULL;
    unsigned int        out = alpha << 24;

    for (int k = 0; alpha != 0 && k < 24; k += 8)
        out |= ((color >> k & 255) * part + (under >> k & 255) * ((under >> 24) * (FULL - part) / FULL)) / alpha << k;
    return out;
}

/* How far from the outline of a letter: less than 0 outside */
static float            far_at(const pc_letter *l, int x, int y)
{
    char                c;

    if (x < 0 || y < 0 || x >= PC_LETTER_SIDE || y >= PC_LETTER_SIDE)
        return -PC_LETTER_REACH;
    c = l->dots[y * PC_LETTER_SIDE + x];
    return ((float)((c == 'z' ? '\\' : c) - PC_LETTER_FIRST) / PC_LETTER_LEVELS * 2 - 1) * PC_LETTER_REACH;
}

/* x, y: where the letter starts on its baseline, in dots. size: of the font; narrow: its width, 1 is its own */
static void             put_letter(const pc_letter *l, float x, float y, float size, float narrow, unsigned int color)
{
    const float         step = PC_LETTER_EM / size, step_x = step / narrow;
    const int           left = (int)(x - PC_LETTER_LEFT / step_x), top = (int)(y - PC_LETTER_BASELINE / step);
    const int           width = (int)(PC_LETTER_SIDE / step_x) + 2, height = (int)(PC_LETTER_SIDE / step) + 2;

    for (int j = top < 0 ? 0 : top; j < top + height && j < down; ++j)
        for (int i = left < 0 ? 0 : left; i < left + width && i < across; ++i)
        {
            const float u = ((float)i + 0.5f - x) * step_x + PC_LETTER_LEFT, v = ((float)j + 0.5f - y) * step + PC_LETTER_BASELINE;
            const int   at_x = (int)floorf(u - 0.5f), at_y = (int)floorf(v - 0.5f);
            const float part_x = u - 0.5f - (float)at_x, part_y = v - 0.5f - (float)at_y;
            const float far = (far_at(l, at_x, at_y) * (1 - part_x) + far_at(l, at_x + 1, at_y) * part_x) * (1 - part_y) +
                              (far_at(l, at_x, at_y + 1) * (1 - part_x) + far_at(l, at_x + 1, at_y + 1) * part_x) * part_y;
            const float covers = far / step + 0.5f;

            if (covers > 0)
                canvas[j * across + i] = over(canvas[j * across + i], color, covers >= 1 ? FULL : (unsigned int)(covers * FULL));
        }
}

/* The one of the language if it is there. NULL: none */
static const pc_letter  *find_letter(unsigned int code)
{
    const _Bool         chinese = pc_text_is_chinese();
    const pc_letter     *found = NULL;

    for (int n = 0; n < pc_letter_count; ++n)
        if (pc_letters[n].code == code && (found == NULL || pc_letters[n].chinese == chinese))
            found = &pc_letters[n];
    return found;
}

/* The next letter of a text in UTF-8. NULL: a space */
static const pc_letter  *next_letter(const char **text)
{
    const unsigned char *t = (const unsigned char *)*text;
    unsigned int        code = t[0] < 0x80 ? t[0] : t[0] < 0xE0 ? t[0] & 31u : t[0] & 15u;
    const pc_letter     *found;

    for (++t; (*t & 0xC0) == 0x80; ++t)
        code = code << 6 | (*t & 63u);
    *text = (const char *)t;
    if (code == ' ')
        return NULL;
    found = find_letter(code);
    return found != NULL ? found : find_letter('?');
}

#define FONT            16.0f       // its size
#define SPACE           0.28f       // of it
#define BASELINE        14          // under the top of a line

/* In places */
static float            step_of(const pc_letter *l) { return l == NULL ? SPACE * FONT : (float)l->width * FONT / PC_LETTER_EM; }

static int              width_of(const char *text)
{
    float               width = 0;

    while (*text != 0)
        width += step_of(next_letter(&text));
    return (int)ceilf(width);
}

/* room: the letters are narrower if it is too small for them */
static void             write_text(int x, int y, const char *text, int room, unsigned int color)
{
    const int           wanted = width_of(text);
    const float         narrow = wanted > room ? (float)room / (float)wanted : 1;
    float               at = (float)dot_at(x);

    while (*text != 0)
    {
        const pc_letter * const l = next_letter(&text);

        if (l != NULL)
            put_letter(l, at, (float)dot_at(y + BASELINE), FONT * fine, narrow, color);
        at += step_of(l) * narrow * fine;
    }
}

/* What draws, how many dots, and how long it takes */
static const char       *drawn_now(void)
{
    static char         text[TEXT];
    int                 samples;
    const int           dots = pc_vdp2_scale(&samples);

    snprintf(text, sizeof(text), "%.20s %dx%d (%dx%d) %.0f ms", pc_card_there() ? pc_card_name() : "Software", pc_mode.width * dots,
             pc_mode.height * dots, samples, samples, pc_drawing_time);
    return text;
}

static const char       *help(const row *r)
{
    switch (r->action)
    {
    case BUTTON: return "Enter, then press the new one";
    case PORT: return "Left, right: what it is. Enter: who has it";
    case DEVICE:
    case STICK:
    case DEAD_ZONE:
    case SHAKES:
    case LANGUAGE:
    case SETTING: return pc_config_waits(r->number) ? "Seen once the game goes on" : "Left, right: change it";
    default: return "";
    }
}

#define ROWS_END        (PC_MENU_DOWN_TO - 28)
#define ARROW           8           // high: there are more rows above, or below
#define LAST_ROW        (ROWS_END - ARROW - 6)
#define TRACK_WIDTH     5           // of the bar that tells where the page is
#define TRACK_ASIDE     16          // from its right

/* A triangle, its point up (way: -1) or down (1), in the middle of x */
static void             arrow(int x, int y, int way, unsigned int color)
{
    const int           high = dot_at(ARROW);

    for (int j = 0; j < high; ++j)
    {
        const int       half = way > 0 ? high - 1 - j : j;

        for (int i = -half; i <= half; ++i)
            canvas[(dot_at(y) + j) * across + dot_at(x) + i] = color;
    }
}

/* How high the rows from `top` to `last` are */
static int              height_of(int top, int last)
{
    int                 height = 0;

    for (int i = top; i <= last; ++i)
        height += ROW_HEIGHT + (rows[i].apart && i > top ? PART_HEIGHT : 0);
    return height;
}

/* The column of the values: after the longest label, whatever the language */
static int              values_at(void)
{
    int                 most = VALUES;

    for (int i = 0; i < count; ++i)
    {
        const int       wanted = LEFT + width_of(rows[i].label) + 2 * LETTER;

        most = rows[i].value[0] != 0 && wanted > most ? wanted : most;
    }
    return most < MOST_VALUES ? most : MOST_VALUES;
}

static void             draw_page(void)
{
    const int           right = PC_MENU_ACROSS;
    const int           all = height_of(0, count - 1), seen = LAST_ROW - FIRST_ROW, next = chosen[now] + 1 < count ? chosen[now] + 1 : chosen[now];
    const int           track = right - TRACK_ASIDE, values = values_at();
    int                 top = 0, y = FIRST_ROW, last = 0;

    while (height_of(top, next) > seen)     // (the row after the chosen one is seen too)
        ++top;

    box(0, 0, right, PC_MENU_DOWN_TO, PC_MENU_SHADE);
    write_text(LEFT, 20, now == MAIN ? pc_title : pc_text(titles[now]), WHOLE_ROOM, GOLD);
    for (int i = top; i < count; ++i, y += ROW_HEIGHT)
    {
        const _Bool     here = i == chosen[now];

        if (y + (rows[i].apart && i > top ? PART_HEIGHT : 0) + ROW_HEIGHT > LAST_ROW)
            break;
        if (rows[i].apart && i > top)
        {
            box(LEFT, y + PART_HEIGHT / 2 - 2, right - 2 * LEFT, 1, LINE);
            y += PART_HEIGHT;
        }
        last = i;
        if (here)
            box(LEFT - 12, y - 2, right - 2 * LEFT + 24, ROW_HEIGHT - 1, BAR);
        write_text(LEFT, y, rows[i].label, rows[i].value[0] != 0 ? values - LEFT - LETTER : WHOLE_ROOM, here ? WHITE : GREY);
        write_text(values, y, rows[i].value, right - LEFT - values, WHITE);
    }
    if (top > 0)
        arrow(right / 2, FIRST_ROW - ARROW - 6, -1, GOLD);
    if (last < count - 1)
        arrow(right / 2, ROWS_END - ARROW - 2, 1, GOLD);
    if (all > seen)
    {
        const int       above = height_of(0, top - 1), shown = height_of(top, last);

        box(track, FIRST_ROW, TRACK_WIDTH, seen, TRACK);
        box(track, FIRST_ROW + above * seen / all, TRACK_WIDTH, last == count - 1 ? seen - above * seen / all : shown * seen / all, GOLD);
    }
    if (now == IMAGE && rows[chosen[now]].action == SETTING && !pc_config_waits(rows[chosen[now]].number))
        write_text(LEFT, PC_MENU_DOWN_TO - 24, drawn_now(), WHOLE_ROOM, GREY);
    else
        write_text(LEFT, PC_MENU_DOWN_TO - 24, pc_text(help(&rows[chosen[now]])), WHOLE_ROOM, GREY);
}

/* As the game starts: the key of the menu, for a moment */
#define KEY_VBLANKS     360

_Bool                   pc_menu_shows(void)
{
    return pc_menu_open || (pc_set.show_key && pc_vblanks < KEY_VBLANKS);
}

/* While the game starts: its name, and a bar */
#define SPLASH_ACROSS   280
#define SPLASH_SIDE     20
#define SPLASH_COLOR    0xFF101828u
#define SPLASH_BAR      4           // high
#define SPLASH_NAME     0.40f       // where its middle is, from the top
#define SPLASH_BAR_AT   0.74f

void                    pc_menu_splash(unsigned int *to, int width, int height, float part)
{
    const int           wanted = width_of(pc_title), room = SPLASH_ACROSS - 2 * SPLASH_SIDE;

    canvas = to;
    across = width;
    down = height;
    fine = (float)width / SPLASH_ACROSS;
    const int           bar = (int)((float)height * SPLASH_BAR_AT / fine);

    box(0, 0, SPLASH_ACROSS + 1, (int)((float)height / fine) + 1, SPLASH_COLOR);
    write_text((SPLASH_ACROSS - (wanted < room ? wanted : room)) / 2, (int)((float)height * SPLASH_NAME / fine) - LETTER / 2, pc_title, room, WHITE);
    box(SPLASH_SIDE, bar, room, SPLASH_BAR, TRACK);
    for (int y = dot_at(bar); y < dot_at(bar + SPLASH_BAR); ++y)
        for (int x = dot_at(SPLASH_SIDE); x < dot_at(SPLASH_SIDE) + (int)((float)dot_at(room) * part); ++x)
            canvas[y * across + x] = GOLD;
}

_Bool                   pc_menu_draw(unsigned int *to, int width, int height)
{
    static int          drawn = 0;              // the width it had
    char                text[TEXT];

    canvas = to;
    across = width;
    down = height;
    fine = (float)width / PC_MENU_ACROSS;
    if (pc_menu_open)
    {
        make_rows();
        draw_page();
        drawn = 0;
        return 1;
    }
    if (drawn == width)
        return 0;
    drawn = width;
    memset(to, 0, (size_t)width * (size_t)height * sizeof(*to));
    snprintf(text, sizeof(text), "%s: %s", pc_controls_menu_key(), pc_text("options"));
    box((PC_MENU_ACROSS - width_of(text)) / 2 - 12, PC_MENU_DOWN_TO - 46, width_of(text) + 24, LETTER + 12, PC_MENU_SHADE);
    write_text((PC_MENU_ACROSS - width_of(text)) / 2, PC_MENU_DOWN_TO - 40, text, WHOLE_ROOM, WHITE);
    return 1;
}
