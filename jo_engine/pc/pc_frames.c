/** @file pc_frames.c
 *  @brief The rhythm of the frames, --timing, the pictures written on the disk (any system)
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pc_internal.h"

static void             wait_until(double when)
{
    double              left;

    while ((left = when - pc_milliseconds()) > 0)
        if (left > 2)
            pc_sleep_1ms();
}

/* --timing: the milliseconds from a frame to the next, and those of work in it */
#define TIMED           36000
static float            gaps[TIMED], work[TIMED];
static int              timed = 0;

/* The next frame. On a screen of about 60 Hz (or 120, 180, 240: a whole number of pictures for a frame), when the screen has just been
   refreshed: each picture is then shown once. With a clock of our own, however exact, the two drift apart, and now and then a picture is
   shown twice or never (a judder). On another screen (144 Hz...), our clock: the game must run at 60 */
#define FRAME           (1000.0 / 60)   // ms
static double           last = 0;       // when the last one started
static _Bool            follow = false, held = false;       // held: a picture waits to be shown
int                     pc_frame_pictures = 1;

int                     pc_frame_pictures_of(int refresh)
{
    const int           pictures = (refresh + 1) / 60;      // (59.94 Hz and its multiples are often given as 59, 119...)

    return pictures < 1 ? 1 : pictures > PC_MOST_PICTURES ? PC_MOST_PICTURES : pictures;
}

/* More pictures than frames is only a comfort: when this computer hasn't the time, one for each, for a while, twice longer each time */
#define SLOW            20.0    // ms
#define SOME_LATE       8
#define TOO_LATE        80
#define FIRST_REST      120     // frames
#define LONGEST_REST    100000

static _Bool            has_time(double gap)
{
    static int          late = 0;

    late = gap > SLOW ? late + SOME_LATE : late > 0 ? late - 1 : 0;
    if (late < TOO_LATE)
        return true;
    late = 0;
    return false;
}

void                    pc_frame_picture(int number)
{
    if (follow)
        pc_window_present();
    else if (held)
    {
        wait_until(last + FRAME * (number - 1) / pc_frame_pictures);
        pc_window_present();
    }
    held = true;
}

double                  pc_frame_started(void)
{
    return last;
}

void                    pc_frame_wait(void)
{
    static _Bool        asked_screen = false, synced = false;
    static int          rest = 0, next_rest = FIRST_REST;
    const double        asked = pc_milliseconds();
    double              now;

    if (!asked_screen || synced != pc_set.vsync)
    {
        asked_screen = true;
        synced = pc_set.vsync;
        follow = pc_window_follows(rest > 0 ? 1 : PC_MOST_PICTURES, &pc_frame_pictures);
        last = asked;
    }
    if (held && !follow && asked < last + FRAME)
    {
        wait_until(last + FRAME * (pc_frame_pictures - 1) / pc_frame_pictures);
        pc_window_present();
    }
    held = false;
    if (follow)
    {
        pc_window_wait_screen();
        now = pc_milliseconds();
        if (now - last < 13)    // (it didn't wait: another way of showing windows)
            wait_until(last + FRAME);
        now = pc_milliseconds();
    }
    else
    {
        wait_until(last + FRAME);
        now = pc_milliseconds();
        if (now - (last + FRAME) < 4)     // (a little late: the next one is on time all the same)
            now = last + FRAME;
    }
    if (pc_frame_pictures > 1 && !has_time(now - last))
    {
        rest = next_rest;
        next_rest = next_rest < LONGEST_REST ? next_rest * 2 : next_rest;
        asked_screen = false;
    }
    else if (rest > 0 && --rest == 0)
        asked_screen = false;
    if (timed < TIMED)
    {
        gaps[timed] = (float)(now - last);
        work[timed++] = (float)(asked - last);
    }
    last = now;
}

static int              by_size(const void *a, const void *b)
{
    const float         x = *(const float *)a, y = *(const float *)b;

    return x < y ? -1 : x > y;
}

static struct { double all; unsigned int count; } parts[PC_PARTS];

void                    pc_part_done(pc_part part, double started)
{
    parts[part].all += pc_milliseconds() - started;
    ++parts[part].count;
}

const char              *pc_part_times(void)
{
    static const char * const names[PC_PARTS] = {"commands", "sprites", "screens", "card", "(send", "wait)", "window"};
    static char         text[128];
    int                 length = 0;

    for (int i = 0; i < PC_PARTS; ++i)
        length += snprintf(text + length, sizeof(text) - (size_t)length, "%s%s %.2f", i > 0 ? ", " : "", names[i], parts[i].count > 0 ? parts[i].all / parts[i].count : 0);
    return text;
}

/* --timing. Uneven: a frame shown for more or less than one turn of a screen of 60 Hz */
void                    pc_frame_timing(void)
{
    const char * const  card = pc_card_times();
    int                 uneven = 0;

    if (*card != 0)
        fprintf(stderr, "PC: the card, for a picture (ms): %s\n", card);
    fprintf(stderr, "PC: the processor, each time (ms): %s\n", pc_part_times());
    if (timed < 100)
        return;
    for (int i = 0; i < timed; ++i)
        uneven += gaps[i] < 13 || gaps[i] > 20;
    qsort(gaps, (size_t)timed, sizeof(*gaps), by_size);
    qsort(work, (size_t)timed, sizeof(*work), by_size);
    fprintf(stderr, "PC: %d frames, %d uneven (under 13 or over 20 ms). From one to the next: %.2f ms, 1 in 100 over %.2f, "
            "longest %.2f. Work: %.2f, 1 in 100 over %.2f, longest %.2f\n", timed, uneven, gaps[timed / 2],
            gaps[timed - 1 - timed / 100], gaps[timed - 1], work[timed / 2], work[timed - 1 - timed / 100], work[timed - 1]);
}

static char             start_times[512] = "";

void                    pc_start_done(const char *what)
{
    static double       last = -1;
    const double        now = pc_milliseconds();
    const size_t        length = strlen(start_times);

    snprintf(start_times + length, sizeof(start_times) - length, "%s%s %.0f", length > 0 ? ", " : "", what, last < 0 ? pc_system_age() : now - last);
    last = now;
}

const char              *pc_start_times(void) { return start_times; }

void                    pc_write_bmp(const char *file, const unsigned int *picture, int width, int height)
{
    /* The two headers of a .bmp, 54 bytes as 16 bits values: its size, where the picture starts, then the picture's width,
       height (less than 0: from the top) and bits a pixel */
    const unsigned int  bytes = (unsigned int)(width * height) * 4, size = 54 + bytes, down = (unsigned int)-height;
    const unsigned short head[27] = {0x4D42, (unsigned short)size, (unsigned short)(size >> 16), 0, 0, 54, 0, 40, 0,
                                     (unsigned short)width, 0, (unsigned short)down, (unsigned short)(down >> 16), 1, 32};
    FILE                *f = fopen(file, "wb");

    if (f == NULL)
    {
        fprintf(stderr, "PC: can't write %s\n", file);
        return;
    }
    fwrite(head, sizeof(head), 1, f);
    fwrite(picture, 1, bytes, f);
    fclose(f);
}
