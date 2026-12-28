/** @file pc_wav.c
 *  @brief The sound written on the disk (any system)
 */
#include <stdio.h>
#include <stdlib.h>
#include "pc_internal.h"

/* --wav: the sound of each VBLANK added to a file, in the game's time: the same at each run */
static FILE             *wav;
static unsigned int     wav_bytes;

static void             wav_header(void)
{
    const struct { char riff[4]; unsigned int size; char wave[8]; unsigned int format_size; unsigned short format, channels;
                   unsigned int rate, bytes_a_second; unsigned short bytes, bits; char data[4]; unsigned int data_size; }
                        head = {{'R', 'I', 'F', 'F'}, 36 + wav_bytes, {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '}, 16, 1, 2,
                                PC_SOUND_RATE, PC_SOUND_RATE * 4, 4, 16, {'d', 'a', 't', 'a'}, wav_bytes};

    fseek(wav, 0, SEEK_SET);
    fwrite(&head, sizeof(head), 1, wav);
}

static void             wav_close(void)
{
    wav_header();   // (the sizes, known now)
    fclose(wav);
}

_Bool                   pc_wav_open(const char *file)
{
    wav = fopen(file, "wb");
    if (wav == NULL)
        return 0;
    wav_header();
    atexit(wav_close);
    return 1;
}

void                    pc_wav_vblank(void)
{
    static double       owed = 0;       // 737.1 samples a VBLANK: the part after the point is kept for the next ones
    short               out[2 * 800];
    int                 count;

    if (wav == NULL)
        return;
    owed += PC_SOUND_RATE / PC_VBLANKS_A_SECOND;
    count = (int)owed;
    owed -= count;
    pc_sound_render(out, count);
    fwrite(out, 4, (size_t)count, wav);
    wav_bytes += (unsigned int)count * 4;
}
