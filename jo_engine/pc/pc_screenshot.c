/** @file pc_screenshot.c
 *  @brief A picture of the game for the player: a .png in the folder "screenshots" beside the program (any system)
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pc_internal.h"

/*
** The compression of a .png (RFC 1951), in its simple way: the letters of its fixed table, and what has already been written
** a little before told by its distance and its length
*/
#define LEAST_LENGTH    4
#define MOST_LENGTH     258
#define MOST_DISTANCE   32768
#define HASH_BITS       15
#define END_OF_BLOCK    256

typedef struct { unsigned char *bytes; size_t count; unsigned int waiting; int bits; } writer;

static void             put_bits(writer *w, unsigned int value, int bits)
{
    w->waiting |= value << w->bits;
    for (w->bits += bits; w->bits >= 8; w->bits -= 8, w->waiting >>= 8)
        w->bytes[w->count++] = (unsigned char)w->waiting;
}

/* (the codes of the table are written from their top bit) */
static void             put_code(writer *w, unsigned int code, int bits)
{
    unsigned int        turned = 0;

    for (int i = 0; i < bits; ++i)
        turned |= (code >> i & 1) << (bits - 1 - i);
    put_bits(w, turned, bits);
}

static void             put_letter(writer *w, unsigned int n)
{
    if (n < 144)
        put_code(w, 0x30 + n, 8);
    else if (n < 256)
        put_code(w, 0x190 + n - 144, 9);
    else if (n < 280)
        put_code(w, n - 256, 7);
    else
        put_code(w, 0xC0 + n - 280, 8);
}

/* A length or a distance: a step of its scale (4 or 2 steps each time it doubles), then what is left */
static unsigned int     step_of(unsigned int value, int steps_bits, int *more)
{
    int                 top = 0;

    while (value >> (top + 1) != 0)
        ++top;
    *more = top > steps_bits ? top - steps_bits : 0;
    return top > steps_bits ? ((unsigned int)*more << steps_bits) + (value >> *more) : value;
}

static void             put_copy(writer *w, unsigned int length, unsigned int distance)
{
    int                 more;
    unsigned int        n = length - 3, step = step_of(n, 2, &more);

    if (length == MOST_LENGTH)
        put_letter(w, 285);
    else
    {
        put_letter(w, 257 + step);
        put_bits(w, n & ((1u << more) - 1), more);
    }
    n = distance - 1;
    step = step_of(n, 1, &more);
    put_code(w, step, 5);
    put_bits(w, n & ((1u << more) - 1), more);
}

static void             compress(writer *w, const unsigned char *from, size_t size)
{
    static size_t       seen[1 << HASH_BITS];       // the last place of 4 bytes like these, + 1

    memset(seen, 0, sizeof(seen));
    put_bits(w, 1, 1);          // the last block, with the fixed table
    put_bits(w, 1, 2);
    for (size_t at = 0; at < size;)
    {
        size_t          length = 0, before = 0;

        if (at + LEAST_LENGTH <= size)
        {
            const unsigned int four = from[at] | (unsigned int)from[at + 1] << 8 | (unsigned int)from[at + 2] << 16 | (unsigned int)from[at + 3] << 24;
            size_t * const place = &seen[(four * 2654435761u) >> (32 - HASH_BITS)];

            before = *place;
            *place = at + 1;
            if (before != 0 && at + 1 - before <= MOST_DISTANCE)
                while (length < MOST_LENGTH && at + length < size && from[before - 1 + length] == from[at + length])
                    ++length;
        }
        if (length >= LEAST_LENGTH)
            put_copy(w, (unsigned int)length, (unsigned int)(at + 1 - before));
        else
            put_letter(w, from[at]);
        at += length >= LEAST_LENGTH ? length : 1;
    }
    put_letter(w, END_OF_BLOCK);
    put_bits(w, 0, 7);
}

/*
** The file
*/
static void             put_number(unsigned char *to, unsigned int n)
{
    for (int i = 0; i < 4; ++i)
        to[i] = (unsigned char)(n >> (24 - 8 * i));
}

static unsigned int     check_of(const unsigned char *bytes, size_t size, unsigned int check)
{
    for (size_t i = 0; i < size; ++i)
    {
        check ^= bytes[i];
        for (int k = 0; k < 8; ++k)
            check = check >> 1 ^ (check & 1 ? 0xEDB88320u : 0);
    }
    return check;
}

static bool             put_part(FILE *f, const char kind[4], const unsigned char *bytes, size_t size)
{
    unsigned char       head[8], tail[4];

    put_number(head, (unsigned int)size);
    memcpy(head + 4, kind, 4);
    put_number(tail, ~check_of(bytes, size, check_of(head + 4, 4, ~0u)));
    return fwrite(head, sizeof(head), 1, f) == 1 && (size == 0 || fwrite(bytes, size, 1, f) == 1) && fwrite(tail, sizeof(tail), 1, f) == 1;
}

#define COLORS          3
#define LIKE_ABOVE      2           // what a line tells: the difference with the one above

static bool             write_png(FILE *f, const unsigned int *picture, int width, int height)
{
    static const unsigned char mark[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    const size_t        line = (size_t)width * COLORS + 1, size = line * (size_t)height;
    unsigned char       head[13] = {[8] = 8, [9] = 2};     // 8 bits a color, RGB
    unsigned char       *all = malloc(size);
    writer              w = {malloc(size * 9 / 8 + 64), 0, 0, 0};
    unsigned int        a = 1, b = 0;
    bool                good = false;

    if (all != NULL && w.bytes != NULL)
    {
        for (int y = 0; y < height; ++y)
        {
            unsigned char * const to = all + (size_t)y * line;

            to[0] = LIKE_ABOVE;
            for (int x = 0; x < width; ++x)
            {
                const unsigned int c = picture[y * width + x], above = y > 0 ? picture[(y - 1) * width + x] : 0;

                for (int k = 0; k < COLORS; ++k)
                    to[1 + x * COLORS + k] = (unsigned char)((c >> (16 - 8 * k)) - (above >> (16 - 8 * k)));
            }
        }
        put_number(head, (unsigned int)width);
        put_number(head + 4, (unsigned int)height);
        w.bytes[w.count++] = 0x78;
        w.bytes[w.count++] = 0x01;
        compress(&w, all, size);
        for (size_t i = 0; i < size; ++i)
        {
            a = (a + all[i]) % 65521;
            b = (b + a) % 65521;
        }
        put_number(w.bytes + w.count, b << 16 | a);
        w.count += 4;
        good = fwrite(mark, sizeof(mark), 1, f) == 1 && put_part(f, "IHDR", head, sizeof(head)) && put_part(f, "IDAT", w.bytes, w.count) &&
               put_part(f, "IEND", NULL, 0);
    }
    free(all);
    free(w.bytes);
    return good;
}

/* Beside the program, or with the saves when nothing can be written there (a game in the folder of the programs) */
_Bool                   pc_screenshot(const unsigned int *picture, int width, int height, char name[PC_PATH])
{
    char                folder[PC_PATH], path[PC_PATH * 2];
    int                 now[7];
    FILE                *f = NULL;
    bool                good;

    pc_system_clock(now);
    for (int place = 0; place < 2 && f == NULL; ++place)
    {
        if (place == 0)
            pc_system_beside("screenshots", folder);
        else
        {
            pc_system_saves(NULL, folder);
            pc_folder_make(folder);
            snprintf(folder + strlen(folder), sizeof(folder) - strlen(folder), "/screenshots");
        }
        pc_folder_make(folder);
        for (int n = 1; ; ++n)      // (several in the same second)
        {
            char        again[16] = "";

            if (n > 1)
                snprintf(again, sizeof(again), "_%d", n);
            snprintf(name, PC_PATH, "%s_%04d-%02d-%02d_%02d-%02d-%02d%s.png", pc_program, now[0], now[1], now[2], now[4], now[5], now[6], again);
            snprintf(path, sizeof(path), "%s/%s", folder, name);
            if ((f = pc_file_open(path, "rb")) == NULL)
                break;
            fclose(f);
        }
        f = pc_file_open(path, "wb");
    }
    if (f == NULL)
    {
        pc_config_note("The screenshot can't be written", path);
        return false;
    }
    good = write_png(f, picture, width, height);
    good = fclose(f) == 0 && good;
    if (!good)
        pc_file_delete(path);
    fprintf(stderr, good ? "PC: %s\n" : "PC: the disk is full: %s\n", path);
    return good;
}
