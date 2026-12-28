/** @file pc_backup.c
 *  @brief The saves: what the Saturn's BIOS does for its backup memory, with files
 *
 *  jo asks everything of the BIOS (backup.c): it reads the address of a table of functions at 0x06000354, and calls them.
 *  Here the table holds these ones, and backup.c is the same on both. What they answer was compared with the BIOS's, by
 *  the program in tests/backup.
 *
 *  A save is a file: save_NAME.sav, in the system's folder for them (pc_system_saves(); --saves DIR: elsewhere). One file
 *  each, so that one damaged doesn't take the others, and Steam can copy them from a computer to another: they're the same
 *  on Windows and Linux. All of them are kept in memory too, read once.
 *
 *  A save is never half written: a new file is written beside the old one, then takes its place at once.
 *
 *  The internal memory only (no cartridge, no floppy drive), and as small as the Saturn's, 32 KB: a game that fits here
 *  fits there.
 *
 *  One difference, on purpose. A save too big for what's left, written over an old one: the BIOS refuses it, but has
 *  deleted the old one already. Here the old one stays.
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pc_internal.h"
#include "pc_saturn.h"

/* What the BIOS answers */
enum { OK = 0, NOT_CONNECTED = 1, WRITE_PROTECTED = 3, NO_ROOM = 4, NOT_FOUND = 5, FOUND = 6, NO_MATCH = 7 };

/* 512 blocks of 64 bytes, 2 taken by the format. In each, 4 are the BIOS's; a file has 30 bytes about it, and 2 for the
   number of each of its blocks: 58 of the game's a block */
#define BLOCKS          512
#define FREE_AT_FIRST   510
#define BLOCK_SIZE      64
#define FILE_ABOUT      30
#define FILE_A_BLOCK    58

/* The structures of jo's backup.c (the BIOS's) */
typedef struct { unsigned char name[12], comment[11], language; unsigned int date, size; unsigned short blocks; } about;
typedef struct { unsigned int total_size, total_blocks, block_size, free_size, free_blocks, more_files; } stat;
typedef struct { unsigned char year, month, day, hour, minute, week; } date;
typedef struct { unsigned short unit, partitions; } device;

/* As they are in the memory of the game */
static about            about_of(const about *there)
{
    about               a = *there;

    a.date = pc_get32(&there->date);
    a.size = pc_get32(&there->size);
    a.blocks = pc_get16(&there->blocks);
    return a;
}

static void             about_to(about *there, about a)
{
    a.date = pc_get32(&a.date);
    a.size = pc_get32(&a.size);
    a.blocks = pc_get16(&a.blocks);
    *there = a;
}

typedef struct { bool used; about a; unsigned char *data; } save;
static save             saves[FREE_AT_FIRST];
static char             folder[PC_PATH];        // empty: in memory only

/* The file: this, then the data. The sum is of all that follows it */
typedef struct { char magic[8]; unsigned int sum; about a; } head;
static const char       magic[8] = "JOSAVE2";

static unsigned int     blocks_for(unsigned int size)
{
    return (size + FILE_ABOUT + FILE_A_BLOCK - 1) / FILE_A_BLOCK;
}

static unsigned int     free_blocks(void)
{
    unsigned int        n = FREE_AT_FIRST;

    for (int i = 0; i < FREE_AT_FIRST; ++i)
        if (saves[i].used)
            n -= saves[i].a.blocks;
    return n;
}

static save             *find(const unsigned char *name)
{
    for (int i = 0; i < FREE_AT_FIRST; ++i)
        if (saves[i].used && strncmp((const char *)saves[i].a.name, (const char *)name, sizeof(saves[i].a.name)) == 0)
            return &saves[i];
    return NULL;
}

static void             forget(save *s)
{
    free(s->data);
    memset(s, 0, sizeof(*s));
}

/* CRC-32: a damaged file isn't given to the game */
static unsigned int     sum_of(unsigned int sum, const void *data, size_t size)
{
    const unsigned char *p = data;

    sum = ~sum;
    while (size--)
    {
        sum ^= *p++;
        for (int bit = 0; bit < 8; ++bit)
            sum = sum >> 1 ^ (0xEDB88320u & (0u - (sum & 1)));
    }
    return ~sum;
}

static unsigned int     sum_of_save(const about *a, const unsigned char *data)
{
    return sum_of(sum_of(0, a, sizeof(*a)), data, a->size);
}

/* The path of a save's file. The Saturn's names tell "a" from "A", Windows' don't, and forbid some signs: all but
   capitals, digits, _ and - become %XX */
static void             path_of(const about *a, const char *end, char path[PC_PATH + 64])
{
    static const char   hex[] = "0123456789ABCDEF";
    int                 n = snprintf(path, PC_PATH + 64, "%s/save_", folder);

    for (size_t i = 0; i < sizeof(a->name) && a->name[i] != 0; ++i)
    {
        const unsigned char c = a->name[i];

        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')
            path[n++] = (char)c;
        else
        {
            path[n++] = '%';
            path[n++] = hex[c >> 4];
            path[n++] = hex[c & 15];
        }
    }
    strcpy(path + n, end);
}

/* A save on the disk: in a file beside, which then takes the old one's place. Cut off at any moment, one of the two is whole */
static bool             write_file(const about *a, const unsigned char *data)
{
    char                path[PC_PATH + 64], fresh[PC_PATH + 64];
    head                h = {{0}, sum_of_save(a, data), *a};
    FILE                *f;
    bool                ok;

    if (folder[0] == 0)
        return true;
    memcpy(h.magic, magic, sizeof(magic));
    pc_folder_make(folder);
    path_of(a, ".sav", path);
    path_of(a, ".tmp", fresh);
    f = pc_file_open(fresh, "wb");
    if (f == NULL)
        return false;
    ok = fwrite(&h, sizeof(h), 1, f) == 1 && fwrite(data, 1, a->size, f) == a->size;
    /* On the disk itself before it takes the old one's place: the power can go at any moment */
    ok = pc_file_to_disk(f) && ok;
    ok = fclose(f) == 0 && ok;
    ok = ok && pc_file_replace(fresh, path);
    if (!ok)
        pc_file_delete(fresh);
    return ok;
}

/* A file of the folder, read as the program starts. Damaged or not ours: left alone, and said */
static void             read_file(const char *name)
{
    const size_t        length = strlen(name);
    char                path[PC_PATH * 2];
    head                h;
    save                *s = NULL;
    unsigned char       *data = NULL;
    FILE                *f;

    if (length < 9 || strncmp(name, "save_", 5) != 0 || strcmp(name + length - 4, ".sav") != 0)
        return;
    snprintf(path, sizeof(path), "%s/%s", folder, name);
    f = pc_file_open(path, "rb");
    if (f == NULL)
        return;
    if (fread(&h, sizeof(h), 1, f) == 1 && memcmp(h.magic, magic, sizeof(magic)) == 0 && h.a.size <= BLOCKS * BLOCK_SIZE &&
        (data = malloc(h.a.size + 1)) != NULL && fread(data, 1, h.a.size, f) == h.a.size && sum_of_save(&h.a, data) == h.sum &&
        h.a.blocks == blocks_for(h.a.size) && h.a.blocks <= free_blocks() && find(h.a.name) == NULL)
        for (int i = 0; i < FREE_AT_FIRST && s == NULL; ++i)
            if (!saves[i].used)
                s = &saves[i];
    fclose(f);
    if (s == NULL)
    {
        /* (left there: whoever wants to can look at it. A save of that name takes its place) */
        fprintf(stderr, "PC: a save that can't be read: %s\n", path);
        free(data);
        return;
    }
    *s = (save){true, h.a, data};
}

static void             read_folder(void)
{
    if (folder[0] == 0)
        return;
    for (int i = 0; i < FREE_AT_FIRST; ++i)
        forget(&saves[i]);
    pc_folder_list(folder, read_file);
}

/*
** The functions of the BIOS, in the order of its table
*/
static void             bup_init(volatile unsigned int *lib, unsigned int *work, device devices[3])
{
    (void)lib;
    (void)work;
    memset(devices, 0, 3 * sizeof(*devices));
    pc_put16(&devices[0].unit, 1);
    pc_put16(&devices[0].partitions, 1);
    read_folder();
}

/* The functions of the BIOS, with its own answers (tests/backup compares them with a Saturn's). d: the device, 0: the inside
   memory, the only one here */
static unsigned int     bup_partition(unsigned int d, unsigned short partition)
{
    (void)partition;
    return d == 0 ? OK : NOT_CONNECTED;
}

static int              bup_format(unsigned int d)
{
    char                path[PC_PATH + 64];

    if (d != 0)
        return NOT_CONNECTED;
    for (int i = 0; i < FREE_AT_FIRST; ++i)
        if (saves[i].used)
        {
            path_of(&saves[i].a, ".sav", path);
            if (folder[0] != 0 && !pc_file_delete(path))
                return WRITE_PROTECTED;
            forget(&saves[i]);
        }
    return OK;
}

static int              bup_stat(unsigned int d, unsigned int size, stat *s)
{
    const unsigned int  left = free_blocks();

    if (d != 0)
        return NOT_CONNECTED;
    pc_put32(&s->total_size, BLOCKS * BLOCK_SIZE);
    pc_put32(&s->total_blocks, BLOCKS);
    pc_put32(&s->block_size, BLOCK_SIZE);
    pc_put32(&s->free_size, left * BLOCK_SIZE);
    pc_put32(&s->free_blocks, left);
    pc_put32(&s->more_files, left / blocks_for(size));
    return OK;
}

static int              bup_write(unsigned int d, const about *there, volatile unsigned char *contents, unsigned char keep_old)
{
    const about         given = about_of(there), *a = &given;
    save                *s = find(a->name);
    const unsigned int  blocks = blocks_for(a->size);
    about               clean = {{0}, {0}, a->language, a->date, a->size, 0};
    unsigned char       *data;

    if (d != 0)
        return NOT_CONNECTED;
    if (s != NULL && keep_old)
        return FOUND;
    if (a->size > BLOCKS * BLOCK_SIZE || blocks > free_blocks() + (s != NULL ? s->a.blocks : 0))
        return NO_ROOM;
    for (int i = 0; i < FREE_AT_FIRST && s == NULL; ++i)
        if (!saves[i].used)
            s = &saves[i];
    data = malloc(a->size + 1);
    if (s == NULL || data == NULL)
    {
        free(data);
        return NO_ROOM;
    }
    memcpy(data, (const void *)contents, a->size);
    /* (what's after the end of the names isn't set by jo: zeros in the file) */
    strncpy((char *)clean.name, (const char *)a->name, sizeof(clean.name) - 1);
    strncpy((char *)clean.comment, (const char *)a->comment, sizeof(clean.comment) - 1);
    clean.blocks = (unsigned short)blocks;
    if (!write_file(&clean, data))
    {
        fprintf(stderr, "PC: can't write the save %s in %s\n", clean.name, folder);
        free(data);
        return WRITE_PROTECTED;
    }
    forget(s);
    *s = (save){true, clean, data};
    return OK;
}

static int              bup_read(unsigned int d, unsigned char *name, volatile unsigned char *contents)
{
    const save          *s = find(name);

    if (d != 0)
        return NOT_CONNECTED;
    if (s == NULL)
        return NOT_FOUND;
    memcpy((void *)contents, s->data, s->a.size);
    return OK;
}

static int              bup_delete(unsigned int d, unsigned char *name)
{
    save                *s = find(name);
    char                path[PC_PATH + 64];

    if (d != 0)
        return NOT_CONNECTED;
    if (s == NULL)
        return NOT_FOUND;
    path_of(&s->a, ".sav", path);
    if (folder[0] != 0 && !pc_file_delete(path))
        return WRITE_PROTECTED;
    forget(s);
    return OK;
}

/* The files whose name starts with this one. How many, less than 0 if there are more than the room for them */
static int              bup_directory(unsigned int d, unsigned char *start, unsigned short room, about *out)
{
    int                 n = 0;

    if (d != 0)
        return 0;
    for (int i = 0; i < FREE_AT_FIRST; ++i)
        if (saves[i].used && strncmp((const char *)saves[i].a.name, (const char *)start, strlen((const char *)start)) == 0)
            if (n++ < room)
                about_to(&out[n - 1], saves[i].a);
    return n > room ? -n : n;
}

static int              bup_verify(unsigned int d, unsigned char *name, volatile unsigned char *contents)
{
    const save          *s = find(name);

    if (d != 0)
        return NOT_CONNECTED;
    if (s == NULL)
        return NOT_FOUND;
    return memcmp(s->data, (const void *)contents, s->a.size) == 0 ? OK : NO_MATCH;
}

/* A date is the minutes since the start of 1980 */
static const unsigned char month_days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

static unsigned int     days_in(unsigned int year, unsigned int month)
{
    return month_days[month] + (month == 1 && year % 4 == 0);     // (1980 to 2099: each fourth year)
}

static void             bup_get_date(unsigned int minutes, date *d)
{
    unsigned int        days = minutes / (24 * 60), year = 0, month = 0;

    d->minute = (unsigned char)(minutes % 60);
    d->hour = (unsigned char)(minutes / 60 % 24);
    d->week = (unsigned char)((days + 2) % 7);      // (1 January 1980: a Tuesday)
    while (days >= (year % 4 == 0 ? 366u : 365u))
        days -= year++ % 4 == 0 ? 366 : 365;
    while (days >= days_in(year, month))
        days -= days_in(year, month++);
    d->year = (unsigned char)year;
    d->month = (unsigned char)(month + 1);
    d->day = (unsigned char)(days + 1);
}

static unsigned int     bup_set_date(date *d)
{
    unsigned int        days = d->year * 365u + (d->year + 3u) / 4 + d->day - 1;

    for (unsigned int month = 0; month + 1 < d->month && month < 12; ++month)
        days += days_in(d->year, month);
    return (days * 24 + d->hour) * 60 + d->minute;
}

/* Where jo looks for them (all under 4 GB: jo/pc.h). in: the folder, "": nothing kept after the program */
void                    pc_backup_open(const char *in)
{
    static unsigned int table[11];

    snprintf(folder, sizeof(folder), "%s", in);
    pc_put32(&table[1], (unsigned int)(size_t)bup_partition);
    pc_put32(&table[2], (unsigned int)(size_t)bup_format);
    pc_put32(&table[3], (unsigned int)(size_t)bup_stat);
    pc_put32(&table[4], (unsigned int)(size_t)bup_write);
    pc_put32(&table[5], (unsigned int)(size_t)bup_read);
    pc_put32(&table[6], (unsigned int)(size_t)bup_delete);
    pc_put32(&table[7], (unsigned int)(size_t)bup_directory);
    pc_put32(&table[8], (unsigned int)(size_t)bup_verify);
    pc_put32(&table[9], (unsigned int)(size_t)bup_get_date);
    pc_put32(&table[10], (unsigned int)(size_t)bup_set_date);
    pc_put32(PC_AT(0x06000354), (unsigned int)(size_t)table);
    pc_put32(PC_AT(0x06000358), (unsigned int)(size_t)bup_init);
}
