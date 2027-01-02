/** @file pc_state.c
 *  @brief The game as it is now, kept in a file (F5, or the menu), and given back (F9), even after the program was closed.
 *
 *  Everything of the game is always at the same addresses: the memories of the Saturn, the variables of the game and of the engine (put
 *  together by Compiler/COMMON/jo_pc.py, between two marks), its stack. So they are copied as they are, between two frames, with what
 *  the hardware in software has of its own: the sound, the place in the music, the frame buffers. The file is only good for the program
 *  that wrote it: pc_build tells one from another. The saves of the game (pc_backup.c) are apart: nothing here changes them.
 */
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "pc_internal.h"

#define FILE_NAME       "quick.state"
#define MOST_PARTS      48
#define LONGEST_WAIT    60      // VBLANKs, for the end of a job of the slave CPU

typedef struct { char magic[8]; char build[PC_BUILD_LENGTH + 1]; unsigned int stack_bytes; } head;
static const char       magic[8] = "JOSTATE";

/* (of jo_pc.py) */
extern char             pc_state_data_from[], pc_state_data_to[], pc_state_bss_from[], pc_state_bss_to[];

static struct { void *at; size_t bytes; } parts[MOST_PARTS];
static int              part_count;
static char             folder[PC_PATH];
static pc_state_wish    wish = PC_STATE_NOTHING;
static int              waited;
static const char       *said;

void                    pc_state_open(const char *in) { snprintf(folder, sizeof(folder), "%s", in); }

void                    pc_state_ask(pc_state_wish what)
{
    wish = what;
    waited = 0;
}

void                    pc_state_part(void *at, size_t bytes)
{
    if (part_count == MOST_PARTS)
        abort();
    parts[part_count].at = at;
    parts[part_count++].bytes = bytes;
}

/* All but the stack, which has another size each time */
static size_t           find_parts(void)
{
    size_t              all = 0;

    part_count = 0;
    pc_state_part(pc_state_data_from, (size_t)(pc_state_data_to - pc_state_data_from));
    pc_state_part(pc_state_bss_from, (size_t)(pc_state_bss_to - pc_state_bss_from));
    pc_machine_state();
    pc_ports_state();
    pc_cd_state();
    pc_fonts_state();
    for (int i = 0; i < part_count; ++i)
        all += parts[i].bytes;
    return all;
}

static bool             path_of(const char *end, char path[PC_PATH])
{
    const int           length = snprintf(path, PC_PATH, "%s/" FILE_NAME "%s", folder, end);

    return folder[0] != 0 && length < PC_PATH;
}

static bool             write_state(FILE *f)
{
    head                h = {.stack_bytes = (unsigned int)(pc_system_stack_end() - pc_stack_now)};
    bool                good;

    memcpy(h.magic, magic, sizeof(magic));
    memcpy(h.build, pc_build, sizeof(h.build));
    good = fwrite(&h, sizeof(h), 1, f) == 1;
    pc_audio_lock();
    for (int i = 0; good && i < part_count; ++i)
        good = fwrite(parts[i].at, 1, parts[i].bytes, f) == parts[i].bytes;
    pc_audio_unlock();
    return good && fwrite(pc_stack_now, 1, h.stack_bytes, f) == h.stack_bytes;
}

static const char       *keep(void)
{
    char                path[PC_PATH], made[PC_PATH];
    FILE                *f;
    bool                good;

    find_parts();
    if (!path_of("", path) || !path_of(".new", made))
        return "Could not save";
    pc_folder_make(folder);
    if ((f = pc_file_open(made, "wb")) == NULL)
        return "Could not save";
    good = write_state(f);
    good = fclose(f) == 0 && good;
    return good && pc_file_replace(made, path) ? "Game saved" : "Could not save";
}

/* All the file first: nothing of the game is touched before it is known to be good */
static const char       *give_back(void)
{
    const size_t        all = find_parts();
    char                path[PC_PATH];
    unsigned char       *data = NULL, *from;
    head                h;
    FILE                *f;
    bool                good;

    if (!path_of("", path) || (f = pc_file_open(path, "rb")) == NULL)
        return "Nothing saved yet";
    good = fread(&h, sizeof(h), 1, f) == 1 && memcmp(h.magic, magic, sizeof(magic)) == 0 && memcmp(h.build, pc_build, sizeof(h.build)) == 0 &&
           h.stack_bytes < pc_system_stack_end() - pc_system_stack_start() && (data = malloc(all + h.stack_bytes)) != NULL &&
           fread(data, 1, all + h.stack_bytes, f) == all + h.stack_bytes;
    fclose(f);
    if (!good)
    {
        free(data);
        return "Saved by another version";
    }
    pc_audio_lock();
    pc_cd_stop();
    from = data;
    for (int i = 0; i < part_count; from += parts[i++].bytes)
        memcpy(parts[i].at, from, parts[i].bytes);
    pc_cd_goes_on();
    pc_audio_unlock();
    pc_stack_now = pc_system_stack_end() - h.stack_bytes;
    memcpy(pc_stack_now, from, h.stack_bytes);
    free(data);
    pc_machine_given_back();
    return "Game loaded";
}

static void             aside(void)
{
    said = wish == PC_STATE_KEEP ? keep() : give_back();
    wish = PC_STATE_NOTHING;
}

/* Each VBLANK, on the stack of the game. Given back, the game comes out of pc_system_aside() where it was when it was kept. A job of the
   slave CPU has a stack of its own, that isn't kept: its end is waited for */
void                    pc_state_turn(void)
{
    if (wish == PC_STATE_NOTHING || (pc_slave_busy() && ++waited < LONGEST_WAIT))
        return;
    said = "Not possible right now";
    if (pc_slave_busy() || !pc_system_aside(aside))
        wish = PC_STATE_NOTHING;
    pc_menu_say(said, NULL);
}
