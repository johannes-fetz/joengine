/** @file pc_menu.c
 *  @brief The menu of the program (Escape, or Start held on a gamepad): the controls, what is plugged in the Saturn, the picture,
 *         the sound. The game waits meanwhile. And, as the game starts, the key that opens it.
 *
 *  A slab, and the game or its picture on the right of it. Drawn in a picture of its own (pc_canvas.c), put over the game's. With its effects
 *  (pc_menu_glass), only the texts are: the rest is made by pc_glass.c. Nothing of a system nor of SDL here: what is pressed comes from
 *  pc_sdl_controls.c.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "pc_internal.h"

typedef enum { MAIN, IMAGE, SOUND, CONTROLS, PLAYERS, GAME, ADVANCED, PAGES } page;     // (IMAGE to GAME: the options, each with its name at the top)
typedef enum { CONTINUE, KEEP, GIVE_BACK, OPEN, QUIT, NAMES, DEVICE, BUTTON, STICK, DEAD_ZONE, SHAKES, FIRST_CONTROLS, PORT, LANGUAGE, FIRST_PORTS, SETTING,
               QUALITY, RETRO, BACK } action;      // (NAMES: those of the pages of the options)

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

static const char * const titles[PAGES] = {"Pause", "Picture", "Sound", "Controls", "Players", "Game", "Advanced settings"};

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

static void             add_settings(const char *section, _Bool usual)
{
    for (int k = 0; k < pc_config_count(); ++k)
        if (pc_config_label(k, section) != NULL && (strcmp(section, "image") != 0 || pc_config_is_usual(k) == usual))
        {
            apart |= !usual && pc_config_starts_part(k);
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

static void             players_rows(void)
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
    add(FIRST_PORTS, 0, "As at first", "");
}

static const pc_image   qualities[] = {PC_IMAGE_LIGHT, PC_IMAGE_MIDDLE, PC_IMAGE_DEFAULT, PC_IMAGE_MOST};
#define QUALITIES       ((int)(sizeof(qualities) / sizeof(qualities[0])))

/* QUALITIES: another one, of the player */
static int              quality_now(void)
{
    const pc_image      is = pc_config_image_now();
    int                 i = 0;

    while (i < QUALITIES && qualities[i] != is)
        ++i;
    return i;
}

static void             make_rows(void)
{
    static const char * const names[QUALITIES + 1] = {"Low", "Medium", "High", "Ultra", "Custom"};

    count = 0;
    if (now >= IMAGE && now <= GAME)
        add(NAMES, 0, titles[now], "");
    switch (now)
    {
    case MAIN:
        add(CONTINUE, 0, "Resume", "");
        add(KEEP, 0, "Save", PC_KEY_KEEP);
        add(GIVE_BACK, 0, "Load", PC_KEY_GIVE_BACK);
        add(OPEN, IMAGE, "Options", "");
        add(QUIT, 0, "Quit", "");
        break;
    case IMAGE:
        add(QUALITY, 0, "Quality", names[quality_now()]);
        add_settings("image", 1);
        add(OPEN, ADVANCED, titles[ADVANCED], "");
        break;
    case SOUND:
        add_settings("sound", 1);
        break;
    case CONTROLS:
        controls_rows();
        break;
    case PLAYERS:
        players_rows();
        break;
    case GAME:
        add(LANGUAGE, 0, "Game language", pc_ports_language());
        apart = 1;
        add_settings("menu", 1);
        break;
    default:
        add_settings("image", 0);
        apart = 1;
        add(RETRO, 0, "Retro look", "");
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

static page             above(page p) { return p == ADVANCED ? IMAGE : MAIN; }

static void             change_quality(int way)
{
    const int           is = quality_now();

    pc_config_image(is == QUALITIES ? PC_IMAGE_DEFAULT : qualities[(is + way + QUALITIES) % QUALITIES]);
}

/* step: -1 or 1, to the left or to the right; 0: Enter */
static void             act(const row *r, int step)
{
    const int           way = step != 0 ? step : 1;

    switch (r->action)
    {
    case CONTINUE: pc_menu_open = step != 0; break;
    case KEEP:
    case GIVE_BACK:
        if (step == 0)
            pc_state_ask(r->action == KEEP ? PC_STATE_KEEP : PC_STATE_GIVE_BACK);
        pc_menu_open = step != 0;
        break;
    case OPEN:
        if (step == 0)
        {
            now = (page)r->number;
            chosen[now] = 0;
        }
        break;
    case NAMES:
        now = now + way < IMAGE ? GAME : now + way > GAME ? IMAGE : now + way;
        chosen[now] = 0;
        break;
    case BACK: now = step == 0 ? above(now) : now; break;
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
    case QUALITY: change_quality(way); break;
    case RETRO:
        if (step == 0)
            pc_config_image(PC_IMAGE_SATURN);
        break;
    }
    changed_picture |= (now == IMAGE || now == ADVANCED) && (r->action == SETTING || r->action == QUALITY || (r->action == RETRO && step == 0));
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
        now = above(now);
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
    case NAMES:
    case QUALITY:
    case DEVICE:
    case STICK:
    case DEAD_ZONE:
    case SHAKES:
    case LANGUAGE: return "Left, right: change it";
    case SETTING: return pc_config_waits(r->number) ? "Seen once the game goes on" : "Left, right: change it";
    default: return "";
    }
}

/*
** The drawing. In places: the height of the screen is PC_MENU_DOWN_TO
*/
#define WHITE_ROOM      12
#define LEFT            43
#define SIDE_WIDTH      9           // of the line beside the slab
#define MAIN_ABOVE      373         // where it is, at the top and at the bottom
#define MAIN_BELOW      273
#define OPTIONS_ABOVE   578
#define OPTIONS_BELOW   478
#define USUAL_ACROSS    853         // places of a window of 16 / 9: in a narrower one, the options take less room
#define LEAST_NARROW    0.8f
static const pc_writing big = {46, 1.3f, 1}, entries = {25, 1.1f, 1}, page_name = {33, 1.3f, 1}, other_name = {17, 0.9f, 1}, plain = {16, 0.4f, 0}, strong = {16, 0.9f, 0},
                        small = {13.5f, 0.3f, 0};
static float            shift = 0;              // places above the first one: a window higher than 4 / 3
static float            narrow = 1;             // of the options
_Bool                   pc_menu_glass = 0;
static pc_menu_shape    shape;

/* Where the texts can be cut, for them to come one after the other */
static struct { float top; _Bool is_chosen; } strips[ROWS + 2];
static int              strips_count = 0;

static void             start_strip(float top, _Bool is_chosen)
{
    strips[strips_count].top = top;
    strips[strips_count++].is_chosen = is_chosen;
}

static void             put_title(float x, float baseline, float width, const pc_writing *how)
{
    shape.title_x = x + width / 2;
    shape.title_y = baseline - how->size / 3;
    shape.title_width = width;
}

/* What is chosen */
static void             put_bar(float left, float top, float width, float height)
{
    shape.bar_left = left;
    shape.bar_top = top;
    shape.bar_width = width;
    shape.bar_height = height;
}

static unsigned int     mixed(unsigned int a, unsigned int b)
{
    return 0xFF000000u | (((a >> 1) & 0x7F7F7Fu) + ((b >> 1) & 0x7F7F7Fu));
}

/* The accent, for something thin on the slab */
static unsigned int     bright(void) { return mixed(pc_menu_colors.accent, pc_menu_colors.text); }

/* Upright when the makers of the game want it so */
static const pc_writing *letters(const pc_writing *how)
{
    static pc_writing   upright;

    upright = *how;
    upright.slanted = how->slanted && pc_menu_slanted;
    return &upright;
}

static void             write_line(float x, float baseline, const char *text, float room, unsigned int color, const pc_writing *how)
{
    pc_canvas_write(x, baseline + shift, text, room, color, letters(how));
}

static void             write_middle(float x, float baseline, const char *text, float room, unsigned int color, const pc_writing *how)
{
    const float         wanted = (float)pc_canvas_width_of(text, how), width = wanted < room ? wanted : room;

    write_line(x + (room - width) / 2, baseline, text, room, color, how);
}

static _Bool            is_main(void) { return now == MAIN; }

static float            above_now(void) { return is_main() ? MAIN_ABOVE : OPTIONS_ABOVE * narrow; }
static float            below_now(void) { return !pc_menu_slanted ? above_now() : is_main() ? MAIN_BELOW : OPTIONS_BELOW * narrow; }

/* (in the middle of what is left) */
int                     pc_menu_aside(void) { return (int)((above_now() + below_now()) / 4); }

/* On the pages of the picture, the game itself: what a setting changes is seen */
static _Bool            shows_game(void) { return pc_menu_picture.width == 0 || now == IMAGE || now == ADVANCED; }

static void             draw_slab(float height)
{
    const float         above = above_now(), below = below_now();

    if (pc_menu_glass)
        return;
    if (!shows_game())
        pc_canvas_picture(&pc_menu_picture, below);
    pc_canvas_slab(0, height, above + SIDE_WIDTH, below + SIDE_WIDTH, pc_menu_colors.accent);
    pc_canvas_slab(0, height, above, below, pc_menu_colors.panel);
}

#define MAIN_TITLE      49
#define MAIN_PAUSE      98
#define FIRST_ENTRY     148
#define ENTRY_HEIGHT    43
#define ENTRY_WIDTH     262
#define ENTRY_SLANT     9
#define ENTRY_BASELINE  30
#define MAIN_KEYS       414
#define MAIN_KEYS_ABOVE 390
#define BAR_PAST        30          // the room where the bar of the glass fades out
#define TITLE_HEIGHT    60          // of the glow behind it
#define KEY_HEIGHT      21

static void             draw_main(void)
{
    static const char * const keys[][2] = {{PC_KEY_FULL_SCREEN, "Full screen"}, {PC_KEY_SCREENSHOT, "Screenshot"}};
    char                text[TEXT];

    start_strip(0, 0);
    put_title(LEFT, MAIN_PAUSE, (float)pc_canvas_width_of(pc_text(titles[MAIN]), &big), &big);
    write_line(LEFT, MAIN_TITLE, pc_title, MAIN_BELOW - LEFT, pc_menu_colors.soft, &plain);
    write_line(LEFT - 2, MAIN_PAUSE, pc_text(titles[MAIN]), MAIN_BELOW - LEFT, pc_menu_colors.text, &big);
    for (int i = 0; i < count; ++i)
    {
        const _Bool     here = i == chosen[now];
        const float     y = (float)(FIRST_ENTRY + i * ENTRY_HEIGHT);
        const float     room = ENTRY_WIDTH - LEFT - 2 * WHITE_ROOM - (rows[i].value[0] != 0 ? 2 * WHITE_ROOM : 0);

        start_strip(y, here);
        if (here)
            put_bar(0, y, ENTRY_WIDTH + BAR_PAST, ENTRY_HEIGHT - 1);
        if (here && !pc_menu_glass)
            pc_canvas_slab(y + shift, ENTRY_HEIGHT - 1, ENTRY_WIDTH, pc_menu_slanted ? ENTRY_WIDTH - ENTRY_SLANT : ENTRY_WIDTH, pc_menu_colors.accent);
        write_line(LEFT, y + ENTRY_BASELINE, rows[i].label, room, here ? pc_menu_colors.ink : pc_menu_colors.text, &entries);
        write_line(ENTRY_WIDTH - 2 * WHITE_ROOM - ENTRY_SLANT, y + ENTRY_BASELINE - 2, rows[i].value, 2 * WHITE_ROOM, here ? pc_menu_colors.ink : pc_menu_colors.soft, &small);
    }
    start_strip(MAIN_KEYS_ABOVE, 0);
    for (int i = 0; i < (int)(sizeof(keys) / sizeof(keys[0])); ++i)
    {
        snprintf(text, sizeof(text), "%s  %s", keys[i][0], pc_text(keys[i][1]));
        write_line(LEFT, (float)(MAIN_KEYS + i * KEY_HEIGHT), text, MAIN_BELOW - LEFT - WHITE_ROOM, pc_menu_colors.soft, &small);
    }
}

#define NAMES_BASELINE  66
#define NAMES_APART     15
#define NAMES_ROOM      ((OPTIONS_BELOW + 50) * narrow - LEFT)      // (at the top, the slab is wider)
#define NAMES_LINE      76
#define NAMES_ARROWS    23          // from the left side
#define FIRST_ROW       94
#define ROW_HEIGHT      26
#define ROW_BASELINE    19
#define PART_HEIGHT     9           // between two parts, with a line in its middle
#define LAST_ROW        430
#define ROW_WIDTH       (464 * narrow)
#define VALUES          (276 * narrow)
#define VALUES_ROOM     (ROW_WIDTH - VALUES - 2 * WHITE_ROOM)
#define VALUE_ARROW     5
#define MORE_ARROW      5
#define HELP_BASELINE   458
#define ROW_PAST        18          // as BAR_PAST

/* The pages of the options, the one that is seen in big */
static void             draw_names(void)
{
    const _Bool         here = rows[0].action == NAMES && chosen[now] == 0;
    float               wanted = 0, smaller, x = LEFT;

    if (now == ADVANCED)
    {
        put_title(LEFT, NAMES_BASELINE, fminf((float)pc_canvas_width_of(pc_text(titles[now]), &page_name), NAMES_ROOM), &page_name);
        write_line(LEFT, NAMES_BASELINE, pc_text(titles[now]), NAMES_ROOM, pc_menu_colors.text, &page_name);
        return;
    }
    for (int p = IMAGE; p <= GAME; ++p)
        wanted += (float)pc_canvas_width_of(pc_text(titles[p]), p == (int)now ? &page_name : &other_name) + (p < GAME ? NAMES_APART : 0);
    smaller = wanted > NAMES_ROOM ? NAMES_ROOM / wanted : 1;
    for (int p = IMAGE; p <= GAME; ++p)
    {
        const pc_writing * const how = p == (int)now ? &page_name : &other_name;
        const float     width = (float)pc_canvas_width_of(pc_text(titles[p]), how) * smaller;

        write_line(x, NAMES_BASELINE, pc_text(titles[p]), width, p == (int)now ? (here ? bright() : pc_menu_colors.text) : pc_menu_colors.soft, how);
        if (p == (int)now)
            put_title(x, NAMES_BASELINE, width, how);
        if (here && p == (int)now)
            put_bar(x, NAMES_LINE, width, 3);
        if (here && p == (int)now && !pc_menu_glass)
            pc_canvas_box(x, NAMES_LINE + shift, width, 3, pc_menu_colors.accent);
        x += width + NAMES_APART * smaller;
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

static _Bool            goes_sideways(const row *r)
{
    return r->action == DEVICE || r->action == STICK || r->action == DEAD_ZONE || r->action == SHAKES || r->action == PORT || r->action == LANGUAGE ||
           r->action == SETTING || r->action == QUALITY;
}

static void             draw_options(void)
{
    const int           first = rows[0].action == NAMES, next = chosen[now] + 1 < count ? chosen[now] + 1 : chosen[now];
    int                 top = first, y = FIRST_ROW, last = top;
    const char          *line;

    start_strip(0, 0);
    draw_names();
    while (height_of(top, next) > LAST_ROW - FIRST_ROW)     // (the row after the chosen one is seen too)
        ++top;
    for (int i = top; i < count; ++i, y += ROW_HEIGHT)
    {
        const _Bool     here = i == chosen[now];
        const unsigned int color = here ? pc_menu_colors.ink : pc_menu_colors.text;

        if (y + (rows[i].apart && i > top ? PART_HEIGHT : 0) + ROW_HEIGHT > LAST_ROW)
            break;
        if (rows[i].apart && i > top)
        {
            pc_canvas_box(LEFT, (float)(y + PART_HEIGHT / 2) + shift, ROW_WIDTH - LEFT - WHITE_ROOM, 1, (pc_menu_colors.soft & 0xFFFFFFu) | 0x50000000u);
            y += PART_HEIGHT;
        }
        last = i;
        start_strip((float)y, here);
        if (here)
            put_bar(0, (float)y, ROW_WIDTH + ROW_PAST * narrow, ROW_HEIGHT - 1);
        if (here && !pc_menu_glass)
            pc_canvas_box(0, (float)y + shift, ROW_WIDTH, ROW_HEIGHT - 1, pc_menu_colors.accent);
        write_line(LEFT, (float)(y + ROW_BASELINE), rows[i].label, rows[i].value[0] != 0 ? VALUES - LEFT - WHITE_ROOM : ROW_WIDTH - LEFT - WHITE_ROOM, color, &plain);
        write_middle(VALUES + WHITE_ROOM, (float)(y + ROW_BASELINE), rows[i].value, VALUES_ROOM, color, &strong);
        if (here && goes_sideways(&rows[i]))
        {
            pc_canvas_arrow(VALUES, (float)y + ROW_HEIGHT / 2 + shift, VALUE_ARROW, -1, 0, color);
            pc_canvas_arrow(ROW_WIDTH - WHITE_ROOM, (float)y + ROW_HEIGHT / 2 + shift, VALUE_ARROW, 1, 0, color);
        }
    }
    if (top > first)
        pc_canvas_arrow(NAMES_ARROWS, FIRST_ROW + ROW_HEIGHT / 2 + shift, MORE_ARROW, 0, -1, bright());
    if (last < count - 1)
        pc_canvas_arrow(NAMES_ARROWS, LAST_ROW - ROW_HEIGHT / 2 + shift, MORE_ARROW, 0, 1, bright());
    start_strip(LAST_ROW, 0);
    line = (now == IMAGE || now == ADVANCED) && rows[chosen[now]].action == SETTING && !pc_config_waits(rows[chosen[now]].number) ? drawn_now() : pc_text(help(&rows[chosen[now]]));
    write_line(LEFT, HELP_BASELINE, line, OPTIONS_BELOW * narrow - LEFT - WHITE_ROOM, pc_menu_colors.soft, &small);
}

/* Only when something of it has changed: it is big, and the processor draws it */
static _Bool            is_new(const unsigned int *to, int width, int height)
{
    static row          drawn[ROWS];
    static const unsigned int *on = NULL;
    static int          drawn_count = 0, drawn_chosen, drawn_width = 0, drawn_height = 0, language = -1;
    static page         drawn_page;
    static _Bool        drawn_glass;
    const _Bool         same = on == to && drawn_count == count && drawn_chosen == chosen[now] && drawn_page == now && drawn_width == width && drawn_height == height && drawn_glass == pc_menu_glass &&
                               language == pc_set.menu_language && memcmp(drawn, rows, (size_t)count * sizeof(row)) == 0;

    memcpy(drawn, rows, sizeof(drawn));
    on = to;
    drawn_count = count, drawn_chosen = chosen[now], drawn_page = now, drawn_width = width, drawn_height = height, language = pc_set.menu_language, drawn_glass = pc_menu_glass;
    return !same;
}

/* As the game starts: the key of the menu, for a moment */
#define KEY_VBLANKS     360

/* What was done, or what the game waits for, at the same place */
#define SAID_VBLANKS    90
#define DETAIL_VBLANKS  240         // (longer to read)
static const char       *said = NULL;
static unsigned int     said_at;
static char             said_detail[PC_PATH];
_Bool                   pc_menu_waits = 0;

void                    pc_menu_say(const char *english, const char *detail)
{
    said = english;
    snprintf(said_detail, sizeof(said_detail), "%s", detail != NULL ? detail : "");
    said_at = pc_vblanks;
}

/* NULL: nothing. "": the key of the menu */
static const char       *line_now(void)
{
    if (pc_menu_waits)
        return "Paused";
    if (said != NULL && pc_vblanks - said_at < (said_detail[0] != 0 ? DETAIL_VBLANKS : SAID_VBLANKS))
        return said;
    return pc_set.show_key && pc_vblanks < KEY_VBLANKS ? "" : NULL;
}

_Bool                   pc_menu_shows(void) { return pc_menu_open || line_now() != NULL; }

/* While the game starts: its picture if it has one, its name, and a bar */
#define SPLASH_ACROSS   280
#define SPLASH_SIDE     20
#define SPLASH_BAR      4           // high
#define SPLASH_NAME     0.46f       // its baseline, from the top
#define SPLASH_BAR_AT   0.74f
#define SPLASH_STRIP    26          // high: under a picture, the name in it
#define SPLASH_BASELINE 17

void                    pc_menu_splash(unsigned int *to, int width, int height, float part)
{
    static const pc_writing name = {16, 0.9f, 1}, under = {12, 0.9f, 1};
    const float         places = (float)height * SPLASH_ACROSS / (float)width, room = SPLASH_ACROSS - 2 * SPLASH_SIDE;
    const unsigned int  track = mixed(pc_menu_colors.panel, mixed(pc_menu_colors.panel, pc_menu_colors.text));

    shift = 0;
    pc_canvas_start(to, width, height, (float)width / SPLASH_ACROSS);
    pc_canvas_box(0, 0, SPLASH_ACROSS + 1, places + 1, pc_menu_colors.panel);
    if (pc_splash_picture.width > 0)
    {
        pc_canvas_picture(&pc_splash_picture, 0);
        pc_canvas_box(0, places - SPLASH_STRIP, SPLASH_ACROSS + 1, SPLASH_STRIP + 1, pc_menu_colors.panel);
        write_line(WHITE_ROOM, places - SPLASH_STRIP + SPLASH_BASELINE, pc_title, SPLASH_ACROSS - 2 * WHITE_ROOM, pc_menu_colors.text, &under);
        pc_canvas_box(0, places - SPLASH_BAR, SPLASH_ACROSS + 1, SPLASH_BAR + 1, track);
        pc_canvas_box(0, places - SPLASH_BAR, SPLASH_ACROSS * part, SPLASH_BAR + 1, pc_menu_colors.accent);
        return;
    }
    write_middle(SPLASH_SIDE, places * SPLASH_NAME, pc_title, room, pc_menu_colors.text, &name);
    pc_canvas_box(SPLASH_SIDE, places * SPLASH_BAR_AT, room, SPLASH_BAR, track);
    pc_canvas_box(SPLASH_SIDE, places * SPLASH_BAR_AT, room * part, SPLASH_BAR, pc_menu_colors.accent);
}

#define SAID_LINE       (PC_MENU_DOWN_TO - 26)      // the baseline of the last one
#define SAID_HEIGHT     20
#define SAID_ACROSS     14          // around the text
#define SAID_AROUND     8
#define SAID_HIGH       13          // of the letters

static void             draw_said(const char *text, const char *detail)
{
    const float         most = PC_MENU_ACROSS - 2 * LEFT, of_text = (float)pc_canvas_width_of(text, &strong), of_detail = fminf((float)pc_canvas_width_of(detail, &plain), most);
    const float         width = fmaxf(of_text, of_detail), first = SAID_LINE - (*detail != 0 ? SAID_HEIGHT : 0), left = (PC_MENU_ACROSS - width) / 2 - SAID_ACROSS;
    const float         top = first - SAID_HIGH - SAID_AROUND, high = SAID_LINE - first + SAID_HIGH + 2 * SAID_AROUND;

    pc_canvas_box(left, top, width + 2 * SAID_ACROSS, high, pc_menu_colors.panel);
    pc_canvas_box(left, top, 3, high, pc_menu_colors.accent);
    write_middle(LEFT, first, text, most, pc_menu_colors.text, &strong);
    write_middle(LEFT, SAID_LINE, detail, most, pc_menu_colors.soft, &plain);
}

float                   pc_menu_fine(int width, int height) { return fminf((float)width / PC_MENU_ACROSS, (float)height / PC_MENU_DOWN_TO); }

const pc_menu_shape     *pc_menu_shape_now(void)
{
    shape.above = above_now();
    shape.below = below_now();
    shape.title_height = TITLE_HEIGHT;
    shape.page = (int)now;
    shape.chosen = chosen[now];
    shape.has_picture = !shows_game();
    shape.still = !is_main();
    return &shape;
}

_Bool                   pc_menu_strip(int n, float *top, _Bool *is_chosen)
{
    if (n >= strips_count)
        return 0;
    *top = n == 0 ? 0 : strips[n].top + shift;
    *is_chosen = strips[n].is_chosen;
    return 1;
}

int                     pc_menu_behind(unsigned int *to, int width, int height)
{
    const float         fine = pc_menu_fine(width, height);

    pc_canvas_start(to, width, height, fine);
    pc_canvas_clear();
    pc_canvas_picture(&pc_menu_picture, pc_menu_slanted ? MAIN_BELOW : MAIN_ABOVE);
    return (int)((float)(pc_menu_slanted ? MAIN_BELOW : MAIN_ABOVE) * fine);
}

/* Open, it has the whole window. Else what is said is over the picture of the game */
_Bool                   pc_menu_draw(unsigned int *to, int width, int height)
{
    static int          drawn = 0;              // the width it had
    static const char   *line = NULL;
    static unsigned int at = 0;
    const char * const  wanted = line_now();
    char                text[TEXT];

    if (pc_menu_open)
    {
        const float     fine = pc_menu_fine(width, height);

        make_rows();
        if (!is_new(to, width, height) && drawn < 0)
            return 0;
        drawn = -1;
        shift = ((float)height / fine - PC_MENU_DOWN_TO) / 2;
        narrow = fmaxf(fminf((float)width / fine / USUAL_ACROSS, 1), LEAST_NARROW);
        pc_canvas_start(to, width, height, fine);
        pc_canvas_clear();
        strips_count = 0;
        draw_slab((float)height / fine);
        if (is_main())
            draw_main();
        else
            draw_options();
        return 1;
    }
    if (drawn == width && line == wanted && at == said_at)
        return 0;
    drawn = width;
    line = wanted;
    at = said_at;
    shift = 0;
    pc_canvas_start(to, width, height, (float)width / PC_MENU_ACROSS);
    pc_canvas_clear();
    if (wanted == NULL)
        return 1;
    if (*wanted != 0)
        snprintf(text, sizeof(text), "%s", pc_text(wanted));
    else
        snprintf(text, sizeof(text), "%s: %s", pc_controls_menu_key(), pc_text("options"));
    draw_said(text, wanted == said ? said_detail : "");
    return 1;
}
