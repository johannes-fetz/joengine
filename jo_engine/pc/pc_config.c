/** @file pc_config.c
 *  @brief The settings of the program: NAME.cfg, a text file beside it, made at the first start and kept up to date
 *
 *  Each value comes from the first of these that has one:
 *    1. the command line (--set NAME=VALUE), never written in the file
 *    2. the file
 *    3. the makefile of the game (JO_PC_xxx): what the file calls "auto", so a later version of the game can change it
 *    4. as on the Saturn
 *  Locked by the makefile (JO_PC_LOCKED): neither the file nor the menu changes it, only the command line.
 *  What the file has and this program doesn't know stays in it. Nothing of a system nor of SDL here.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pc_internal.h"

#define ENTRIES         1024        // values in the file: about 40 gamepads
#define SECTION_ROOM    96
#define NAME_ROOM       32
#define LINE_ROOM       1200        // (the "mapping" of a gamepad is long)
#define AUTO            "auto"

pc_settings             pc_set = {.draw_distance = 1, .resolution = 1, .antialiasing = 1, .volume = PC_FULL_VOLUME, .show_key = 1, .pause_away = 1, .menu_effects = 1};

typedef struct { char section[SECTION_ROOM], name[NAME_ROOM], *value; } entry;
static entry            entries[ENTRIES];
static int              count = 0;
static _Bool            changed = 0;
static char             path[PC_PATH] = "";     // "": no file (a hidden run)

static const char * const resolutions[] = {"1 x", "2 x", "3 x", "4 x"};
static const char * const drawings[PC_DRAWINGS] = {AUTO, "opengl", "software"};
static const char * const drawings_shown[PC_DRAWINGS] = {"Automatic", "OpenGL", "Software"};
static const char * const samples[] = {"Off", "2 x 2", "3 x 3", "4 x 4"};
static const char * const distances[] = {"Sega Saturn", "2 x", "3 x", "4 x", "5 x", "6 x", "7 x", "8 x"};
static const char * const screens[PC_SCREENS] = {"sharp", "smooth", "scanlines", "tube"};
static const char * const screens_shown[PC_SCREENS] = {"Sharp", "Smooth", "Scanlines (TV)", "Curved TV"};

static const char * const colors[PC_COLORS] = {"natural", "vivid", "warm", "film"};
static const char * const colors_shown[PC_COLORS] = {"Natural", "Vivid", "Warm", "Film"};
static const char * const menu_languages[] = {"auto", "english", "french", "german", "spanish", "italian", "portuguese", "brazilian", "japanese", "chinese"};
static const char * const menu_languages_shown[] = {"Automatic", "English", "Français", "Deutsch", "Español", "Italiano", "Português", "Português (Brasil)", "日本語", "简体中文"};
#define MENU_LANGUAGES  ((int)(sizeof(menu_languages) / sizeof(menu_languages[0])))

/* The settings, in the order of the file */
static const struct
{
    const char          *section, *name;
    int                 *number;    // one of these two
    _Bool               *yes;
    int                 least, most;
    const char          *first;     // its value in a new file
    const char          *help;
    const char          *label;     // in the menu, where a step to the left or to the right changes it
    int                 step;
    const char * const  *names;     // of the numbers: in the file, then in the menu
    const char * const  *shown;
} settings[] = {
    {"image", "full_screen", NULL, &pc_set.full_screen, 0, 1, AUTO, "yes, no. F11 in the game changes it too", "Full screen", 1, NULL, NULL},
    {"image", "vsync", NULL, &pc_set.vsync, 0, 1, AUTO, "yes: each picture is shown whole, with the refresh of the screen. no: at once, it can look cut in two",
     "Vertical sync", 1, NULL, NULL},
    {"image", "screen", &pc_set.screen, NULL, 0, PC_SCREENS - 1, AUTO, "sharp, smooth, scanlines, tube (a TV with a curved screen): how the picture is made bigger",
     "Screen", 1, screens, screens_shown},
    {"image", "wide", NULL, &pc_set.wide, 0, 1, AUTO, "yes: the 3D on a whole wide screen, 16 / 9 (with opengl and precise_3d)",
     "Wide screen", 1, NULL, NULL},
    {"image", "rendering", &pc_set.drawing, NULL, 0, PC_DRAWINGS - 1, AUTO, "opengl: the graphics card draws. software: the processor. auto: opengl if it can",
     "Rendering", 1, drawings, drawings_shown},
    {"image", "resolution", &pc_set.resolution, NULL, 1, PC_MOST_SCALE, AUTO, "1 to 4: the sprites and the polygons drawn with so many times more dots",
     "Resolution", 1, NULL, resolutions},
    {"image", "antialiasing", &pc_set.antialiasing, NULL, 1, PC_MOST_SCALE, AUTO, "1 to 4: so many samples for a dot, both ways: smooth edges. 1: none",
     "Anti-aliasing", 1, NULL, samples},
    {"image", "light_antialiasing", NULL, &pc_set.light_antialiasing, 0, 1, AUTO, "yes: for a small graphics card, a picture goes on from the one before in place of many samples (with antialiasing and opengl)",
     "Light anti-aliasing", 1, NULL, NULL},
    {"image", "smooth_mesh", NULL, &pc_set.smooth_mesh, 0, 1, AUTO, "yes: real transparency in place of the dotted one of the Sega Saturn",
     "Transparency", 1, NULL, NULL},
    {"image", "smooth_colors", NULL, &pc_set.smooth_colors, 0, 1, AUTO, "yes: shades of light without bands (24 bits, not 15)",
     "Smooth shades", 1, NULL, NULL},
    {"image", "precise_3d", NULL, &pc_set.precise_3d, 0, 1, AUTO, "yes: the 3D without its shakes, and textures that follow the perspective",
     "Precise 3D", 1, NULL, NULL},
    {"image", "smooth_textures", NULL, &pc_set.smooth_textures, 0, 1, AUTO, "yes: the textures of the 3D without squares (with precise_3d)",
     "Smooth textures", 1, NULL, NULL},
    {"image", "detailed_textures", NULL, &pc_set.detailed_textures, 0, 1, AUTO, "yes: the textures of the 3D seen from near without blur, with a fine grain (with smooth_textures and opengl)",
     "Detailed textures", 1, NULL, NULL},
    {"image", "fine_2d", NULL, &pc_set.fine_2d, 0, 1, AUTO, "yes: the sprites and the pictures behind them without squares (with smooth_textures and opengl)",
     "Fine 2D pictures", 1, NULL, NULL},
    {"image", "smooth_motion", NULL, &pc_set.smooth_motion, 0, 1, AUTO, "yes: a game of 30 or 20 images a second is seen at 60, or as many as the screen shows, up to 240 (with precise_3d and opengl)",
     "Smooth motion", 1, NULL, NULL},
    {"image", "soft_shadows", NULL, &pc_set.soft_shadows, 0, 1, AUTO, "yes: a shadow in the corners of the 3D (with precise_3d)",
     "Soft shadows", 1, NULL, NULL},
    {"image", "glow", NULL, &pc_set.glow, 0, 1, AUTO, "yes: a halo around what is bright", "Light halos", 1, NULL, NULL},
    {"image", "lights", NULL, &pc_set.lights, 0, 1, AUTO, "yes: the lamps and the sun of the 3D light it and make shadows (with precise_3d and opengl)",
     "Lights and shadows", 1, NULL, NULL},
    {"image", "sunlight", NULL, &pc_set.sunlight, 0, 1, AUTO, "yes: outside, the light of the sun and the shadows it casts (with lights)",
     "Sunlight", 1, NULL, NULL},
    {"image", "reflections", NULL, &pc_set.reflections, 0, 1, AUTO, "yes: the mirrors of the engine (chrome, the paint of a car) round, not by facets, the polished floors as seen from the side or from above (with precise_3d and opengl)",
     "Smooth reflections", 1, NULL, NULL},
    {"image", "air", NULL, &pc_set.air, 0, 1, AUTO, "yes: the light seen in the air: around the lamps, past the trees, and a haze far away (with lights)",
     "Haze and rays", 1, NULL, NULL},
    {"image", "water", NULL, &pc_set.water, 0, 1, AUTO, "yes: the waters of the engine clear, with their ripples and what they reflect (with precise_3d and opengl)",
     "Real water", 1, NULL, NULL},
    {"image", "sharp_details", NULL, &pc_set.sharp_details, 0, 1, AUTO, "yes: the details of the textures are sharper (opengl)",
     "Sharp details", 1, NULL, NULL},
    {"image", "smooth_text", NULL, &pc_set.smooth_text, 0, 1, AUTO, "yes: the text of the engine (jo_printf()) with real letters, not dots (opengl)",
     "Smooth text", 1, NULL, NULL},
    {"image", "colors", &pc_set.colors, NULL, 0, PC_COLORS - 1, AUTO, "natural: those of the game. vivid, warm, film (opengl)",
     "Colors", 1, colors, colors_shown},
    {"image", "draw_distance", &pc_set.draw_distance, NULL, 1, PC_MOST_DISTANCE, AUTO, "1 to 8: so many times farther than on the Sega Saturn",
     "Draw distance", 1, NULL, distances},
    {"image", "wireframe", NULL, &pc_set.wireframe, 0, 1, "no", "yes: only the sides of the polygons of the 3D, to see how it is made", "Wireframe", 1, NULL, NULL},
    {"image", "full_models", NULL, &pc_set.full_models, 0, 1, AUTO, "yes: the detailed models at any distance", "Detailed models", 1, NULL, NULL},
    {"sound", "volume", &pc_set.volume, NULL, 0, PC_FULL_VOLUME, "100", "0 to 100", "Volume", 5, NULL, NULL},
    {"menu", "language", &pc_set.menu_language, NULL, 0, MENU_LANGUAGES - 1, AUTO, "auto (the computer's), english, french, german, spanish, italian, portuguese, brazilian, japanese, chinese",
     "Menu language", 1, menu_languages, menu_languages_shown},
    {"menu", "show_key", NULL, &pc_set.show_key, 0, 1, "yes", "no: the key of the menu isn't shown as the game starts", "Key shown at start", 1, NULL, NULL},
    {"menu", "pause_away", NULL, &pc_set.pause_away, 0, 1, "yes", "yes: the game waits while another window is in front", "Pause when away", 1, NULL, NULL},
    {"menu", "effects", NULL, &pc_set.menu_effects, 0, 1, "yes", "no: the menu is flat, without the glass, the lights and what moves", "Menu effects", 1, NULL, NULL},
};
#define SETTINGS        (sizeof(settings) / sizeof(settings[0]))

static const char       *help_of_section(const char *section)
{
    if (strcmp(section, "image") == 0)
        return "; " AUTO ": as the makers of the game chose\n";
    if (strcmp(section, "keyboard") == 0)
        return "; The names of the keys are those of a US keyboard, by their place. Two keys: Z or Space\n; menu: what opens the menu of the program\n";
    if (strcmp(section, "saturn") == 0)
        return "; What is plugged in the 2 ports: " AUTO " nothing pad 3dpad stick wheel mouse shuttlemouse keyboard gun multitap\n"
               "; \"3dpad by gamepad 2\", \"gun by mouse\", \"pad by keyboard\". The slots of a multitap: port1_1 to port1_6\n";
    if (strncmp(section, "gamepad", 7) == 0)
        return "; a b x y leftshoulder rightshoulder lefttrigger righttrigger back start leftstick rightstick dpup dpdown dpleft\n"
               "; dpright, and the sticks: leftx- leftx+ lefty- lefty+ rightx- rightx+ righty- righty+ (y+ is down)\n"
               "; open_menu: what opens the menu of the program. A button that the game has too: held for a moment\n";
    return "";
}

/*
** The values of the file
*/
static entry            *find(const char *section, const char *name)
{
    for (int i = 0; i < count; ++i)
        if (strcmp(entries[i].section, section) == 0 && strcmp(entries[i].name, name) == 0)
            return &entries[i];
    return NULL;
}

void                    pc_config_put(const char *section, const char *name, const char *value)
{
    entry               *e = find(section, name);
    char                *copy;

    if ((e != NULL && strcmp(e->value, value) == 0) || (e == NULL && count == ENTRIES) || (copy = strdup(value)) == NULL)
        return;
    if (e == NULL)
    {
        e = &entries[count++];
        snprintf(e->section, sizeof(e->section), "%s", section);
        snprintf(e->name, sizeof(e->name), "%s", name);
    }
    else
        free(e->value);
    e->value = copy;
    changed = 1;
}

/* Its value in the file; a new one is written there with its first value */
const char              *pc_config_get(const char *section, const char *name, const char *first)
{
    const entry         *e = find(section, name);

    if (e != NULL)
        return e->value;
    pc_config_put(section, name, first);
    return first;
}

static char             *trimmed(char *text)
{
    size_t              n;

    while (*text == ' ' || *text == '\t')
        ++text;
    n = strlen(text);
    while (n > 0 && strchr(" \t\r\n", text[n - 1]))
        text[--n] = 0;
    return text;
}

static void             load(FILE *f)
{
    char                line[LINE_ROOM], section[SECTION_ROOM] = "";

    while (fgets(line, sizeof(line), f) != NULL)
    {
        char            *text = strncmp(line, "\xEF\xBB\xBF", 3) == 0 ? line + 3 : line;    // (the mark that Notepad can put)
        char            *equal;

        text = trimmed(text);
        if (*text == '[' && strchr(text, ']') != NULL)
        {
            *strchr(text, ']') = 0;
            snprintf(section, sizeof(section), "%s", text + 1);
        }
        else if (*text != ';' && *text != '#' && (equal = strchr(text, '=')) != NULL)
        {
            *equal = 0;
            pc_config_put(section, trimmed(text), trimmed(equal + 1));
        }
    }
    changed = 0;
}

static void             write_section(FILE *f, const char *section)
{
    fprintf(f, "\n[%s]\n%s", section, help_of_section(section));
    for (int i = 0; i < count; ++i)
        if (strcmp(entries[i].section, section) == 0)
        {
            for (size_t k = 0; k < SETTINGS; ++k)
                if (strcmp(settings[k].section, section) == 0 && strcmp(settings[k].name, entries[i].name) == 0)
                    fprintf(f, "; %s\n", settings[k].help);
            fprintf(f, "%s = %s\n", entries[i].name, entries[i].value);
        }
}

static _Bool            write_file(const char *to)
{
    char                fresh[PC_PATH + 8];
    FILE                *f;
    _Bool               good;

    snprintf(fresh, sizeof(fresh), "%s.new", to);
    if (to[0] == 0 || (f = pc_file_open(fresh, "w")) == NULL)
        return 0;
    fprintf(f, "; %s: the settings. Delete this file to have the first ones back\n", pc_title);
    for (int i = 0; i < count; ++i)
    {
        int             first = 0;

        while (strcmp(entries[first].section, entries[i].section) != 0)
            ++first;
        if (first == i)
            write_section(f, entries[i].section);
    }
    good = pc_file_to_disk(f);
    good = fclose(f) == 0 && good;
    return good && pc_file_replace(fresh, to);
}

/* In the folder of the saves when the program's own can't be written in (Program Files) */
static void             in_the_saves(char to[PC_PATH])
{
    char                folder[PC_PATH] = "";

    pc_system_saves(NULL, folder);
    if (folder[0] == 0 || snprintf(to, PC_PATH, "%s/%s.cfg", folder, pc_program) >= PC_PATH)
        to[0] = 0;
    else
        pc_folder_make(folder);
}

void                    pc_config_save(void)
{
    char                other[PC_PATH];

    if (!changed || path[0] == 0)
        return;
    changed = 0;
    if (write_file(path))
        return;
    in_the_saves(other);
    if (write_file(other))
        memcpy(path, other, sizeof(path));
    else
        fprintf(stderr, "PC: the settings can't be written: %s\n", path);
}

/*
** The settings
*/
static _Bool            understood(size_t k, const char *text)
{
    char                *end;
    long                n;

    if (settings[k].yes != NULL)
    {
        const _Bool     yes = strcmp(text, "yes") == 0 || strcmp(text, "1") == 0;

        if (!yes && strcmp(text, "no") != 0 && strcmp(text, "0") != 0)
            return 0;
        *settings[k].yes = yes;
        return 1;
    }
    if (settings[k].names != NULL)
    {
        for (int i = settings[k].least; i <= settings[k].most; ++i)
            if (strcmp(settings[k].names[i], text) == 0)
            {
                *settings[k].number = i;
                return 1;
            }
        return 0;
    }
    n = strtol(text, &end, 10);
    if (end == text || *end != 0 || n < settings[k].least || n > settings[k].most)
        return 0;
    *settings[k].number = (int)n;
    return 1;
}

static _Bool            is_locked(size_t k)
{
    const size_t        length = strlen(settings[k].name);

    for (const char *from = pc_locked; *from != 0; from += strcspn(from, " "), from += strspn(from, " "))
        if (strcspn(from, " ") == length && strncmp(from, settings[k].name, length) == 0)
            return 1;
    return 0;
}

/* "NAME=VALUE", for this run */
_Bool                   pc_config_set(const char *text)
{
    const char * const  equal = strchr(text, '=');

    for (size_t k = 0; equal != NULL && k < SETTINGS; ++k)
        if (strlen(settings[k].name) == (size_t)(equal - text) && strncmp(settings[k].name, text, (size_t)(equal - text)) == 0)
            return understood(k, equal + 1);
    return pc_ports_set(text, 0);
}

/* (not one of these settings) */
static _Bool            is_of_ports(const char *text)
{
    for (size_t k = 0; k < SETTINGS; ++k)
        if (strncmp(settings[k].name, text, strcspn(text, "=")) == 0 && settings[k].name[strcspn(text, "=")] == 0)
            return 0;
    return 1;
}

/* The makefile's: "NAME=VALUE NAME=VALUE". of_ports: what is plugged in too */
static void             makers_choices(_Bool of_ports)
{
    char                one[NAME_ROOM * 2];

    for (const char *from = pc_choices; *from != 0; from += strcspn(from, " "), from += strspn(from, " "))
    {
        snprintf(one, sizeof(one), "%.*s", (int)strcspn(from, " "), from);
        if (!(of_ports ? pc_ports_set(one, 1) : is_of_ports(one)) && !pc_config_set(one))
            fprintf(stderr, "PC: not a setting: %s\n", one);
    }
}

void                    pc_config_open(const char *asked, _Bool none)
{
    char                name[PC_PATH], other[PC_PATH];
    FILE                *f = NULL;

    makers_choices(1);
    if (none && asked == NULL)
        return;
    if (asked != NULL)
        snprintf(path, sizeof(path), "%s", asked);
    else
    {
        snprintf(name, sizeof(name), "%s.cfg", pc_program);
        pc_system_beside(name, path);
    }
    f = pc_file_open(path, "r");
    if (f == NULL && asked == NULL)
    {
        in_the_saves(other);
        f = pc_file_open(other, "r");
    }
    if (f != NULL)
    {
        load(f);
        fclose(f);
    }
    for (size_t k = 0; k < SETTINGS; ++k)
    {
        if (is_locked(k))
            continue;

        const char * const  value = pc_config_get(settings[k].section, settings[k].name, settings[k].first);

        if (strcmp(value, AUTO) != 0 && !understood(k, value))
            fprintf(stderr, "PC: %s: %s = %s isn't understood (%s)\n", path, settings[k].name, value, settings[k].help);
    }
    pc_config_save();
}

/*
** For the menu. k: a setting, in the order of the file
*/
int                     pc_config_count(void) { return (int)SETTINGS; }

const char              *pc_config_label(int k, const char *section)
{
    return strcmp(settings[k].section, section) == 0 && !is_locked((size_t)k) ? settings[k].label : NULL;
}

const char              *pc_config_shown(int k)
{
    static char         text[8];

    if (settings[k].yes != NULL)
        return *settings[k].yes ? "Yes" : "No";
    if (settings[k].number == &pc_set.drawing && pc_set.drawing == PC_BY_AUTO)
        return pc_card_there() ? "Auto: OpenGL" : "Auto: Software";
    if (settings[k].shown != NULL)
        return settings[k].shown[*settings[k].number - settings[k].least];
    snprintf(text, sizeof(text), "%d", *settings[k].number);
    return text;
}

/* (what the game itself draws with it: the picture drawn again doesn't show it) */
_Bool                   pc_config_waits(int k)
{
    return settings[k].number == &pc_set.draw_distance || settings[k].yes == &pc_set.full_models || settings[k].yes == &pc_set.wide;
}

/* Round and round, but the volume */
void                    pc_config_change(int k, int step)
{
    char                text[8];
    int                 n;

    if (settings[k].yes != NULL)
    {
        *settings[k].yes = !*settings[k].yes;
        pc_config_put(settings[k].section, settings[k].name, *settings[k].yes ? "yes" : "no");
        return;
    }
    n = *settings[k].number + step * settings[k].step;
    if (n > settings[k].most)
        n = settings[k].step > 1 ? settings[k].most : settings[k].least;
    if (n < settings[k].least)
        n = settings[k].step > 1 ? settings[k].least : settings[k].most;
    *settings[k].number = n;
    snprintf(text, sizeof(text), "%d", n);
    pc_config_put(settings[k].section, settings[k].name, settings[k].names != NULL ? settings[k].names[n] : text);
}

/* What the lower qualities change. What costs little stays as the makers of the game chose. Low: about a tenth of the work */
typedef struct { const char *name; int value; } lower;
static const lower      light[] = {
    {"resolution", 2}, {"antialiasing", 2}, {"light_antialiasing", 1}, {"detailed_textures", 0}, {"fine_2d", 0}, {"smooth_motion", 0}, {"soft_shadows", 0},
    {"lights", 0}, {"sunlight", 0}, {"air", 0}, {"draw_distance", 2}, {"full_models", 0}, {NULL, 0}
};
static const lower      middle[] = {{"resolution", 3}, {"antialiasing", 2}, {"light_antialiasing", 0}, {"air", 0}, {"draw_distance", 3}, {NULL, 0}};

/* -1: as the makers chose */
static int              lower_value(pc_image all, const char *name)
{
    for (const lower *l = all == PC_IMAGE_LIGHT ? light : all == PC_IMAGE_MIDDLE ? middle : NULL; l != NULL && l->name != NULL; ++l)
        if (strcmp(l->name, name) == 0)
            return l->value;
    return -1;
}

/* (The full screen and its refresh aren't of the game, the wires aren't a quality, what is locked never changes) */
static _Bool            is_of_image(size_t k)
{
    return strcmp(settings[k].section, "image") == 0 && settings[k].yes != &pc_set.full_screen && settings[k].yes != &pc_set.vsync && settings[k].yes != &pc_set.wireframe && !is_locked(k);
}

/* (a choice between names has no most, a shape neither) */
static _Bool            has_most(size_t k) { return settings[k].names == NULL && settings[k].yes != &pc_set.wide && settings[k].yes != &pc_set.light_antialiasing; }

static _Bool            is_as_makers(pc_image all, size_t k)
{
    return all == PC_IMAGE_DEFAULT || ((all == PC_IMAGE_LIGHT || all == PC_IMAGE_MIDDLE) && lower_value(all, settings[k].name) < 0);
}

static void             give(size_t k, int value)
{
    if (settings[k].yes != NULL)
        *settings[k].yes = value;
    else
        *settings[k].number = value;
}

static void             set_image(pc_image all)
{
    int                 before[SETTINGS];

    for (size_t k = 0; k < SETTINGS; ++k)
        before[k] = settings[k].yes != NULL ? *settings[k].yes : *settings[k].number;
    for (size_t k = 0; k < SETTINGS; ++k)
        if (is_of_image(k))
            give(k, all == PC_IMAGE_MOST && has_most(k) ? settings[k].most : settings[k].number == &pc_set.drawing && all == PC_IMAGE_SATURN ? PC_BY_PROCESSOR : settings[k].least);
    if (all != PC_IMAGE_SATURN && all != PC_IMAGE_MOST)
        makers_choices(0);
    for (size_t k = 0; k < SETTINGS; ++k)
        if (is_of_image(k) && lower_value(all, settings[k].name) >= 0)
            give(k, lower_value(all, settings[k].name));
    for (size_t k = 0; k < SETTINGS; ++k)
        if (!is_of_image(k))
            give(k, before[k]);
}

/* The settings of the picture as the makers of the game chose, all as on the Saturn (which the processor draws), lower, or all at their most */
void                    pc_config_image(pc_image all)
{
    char                text[8];

    set_image(all);
    for (size_t k = 0; k < SETTINGS; ++k)
        if (is_of_image(k))
        {
            const int   value = settings[k].yes != NULL ? *settings[k].yes : *settings[k].number;

            snprintf(text, sizeof(text), "%d", value);
            pc_config_put("image", settings[k].name, is_as_makers(all, k) ? AUTO : settings[k].yes != NULL ? (value ? "yes" : "no") :
                          settings[k].names != NULL ? settings[k].names[value] : text);
        }
}

/* Which of these the picture is now. PC_IMAGE_OWN: none of them */
pc_image                pc_config_image_now(void)
{
    static const pc_image all[] = {PC_IMAGE_DEFAULT, PC_IMAGE_MOST, PC_IMAGE_MIDDLE, PC_IMAGE_LIGHT};
    const pc_settings   is = pc_set;
    pc_image            found = PC_IMAGE_OWN;

    for (size_t i = 0; i < sizeof(all) / sizeof(all[0]) && found == PC_IMAGE_OWN; ++i)
    {
        _Bool           same = 1;
        int             wanted[SETTINGS];

        pc_set = is;
        set_image(all[i]);
        for (size_t k = 0; k < SETTINGS; ++k)
            wanted[k] = settings[k].yes != NULL ? *settings[k].yes : *settings[k].number;
        pc_set = is;
        for (size_t k = 0; k < SETTINGS && same; ++k)
            same = !is_of_image(k) || !has_most(k) || wanted[k] == (settings[k].yes != NULL ? *settings[k].yes : *settings[k].number);
        found = same ? all[i] : found;
    }
    return found;
}

/* Those that a player knows: the others are in the advanced ones */
_Bool                   pc_config_is_usual(int k)
{
    static const char * const usual[] = {"full_screen", "wide", "vsync", "resolution", "antialiasing", "lights", "soft_shadows", "water", "draw_distance"};

    for (size_t i = 0; i < sizeof(usual) / sizeof(usual[0]); ++i)
        if (strcmp(settings[k].name, usual[i]) == 0)
            return 1;
    return 0;
}

/* The window, how fine the picture is, the effects, the game's own */
_Bool                   pc_config_starts_part(int k)
{
    return settings[k].number == &pc_set.resolution || settings[k].yes == &pc_set.smooth_mesh || settings[k].number == &pc_set.draw_distance;
}

/* The full screen, changed in the game: kept for the next time */
void                    pc_config_note(const char *what, const char *why)
{
    static _Bool        first = 1;
    char                beside[PC_PATH + 4];
    char                *dot;
    FILE                *f;

    fprintf(stderr, "PC: %s: %s\n", what, why);
    if (path[0] == 0)
        return;
    snprintf(beside, sizeof(beside), "%s", path);
    dot = strrchr(beside, '.');
    snprintf(dot != NULL ? dot : beside + strlen(beside), 5, ".log");
    f = pc_file_open(beside, first ? "w" : "a");
    first = 0;
    if (f == NULL)
        return;
    fprintf(f, "%s: %s\n", what, why);
    fclose(f);
}

void                    pc_config_full_screen(_Bool full)
{
    pc_set.full_screen = full;
    if (path[0] == 0)
        return;
    pc_config_put("image", "full_screen", full ? "yes" : "no");
    pc_config_save();
}
