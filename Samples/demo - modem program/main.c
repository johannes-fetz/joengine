/*
** Jo Sega Saturn Engine
** Copyright (c) 2012-2020, Johannes Fetz (johannesfetz@gmail.com)
** All rights reserved.
**
** Redistribution and use in source and binary forms, with or without
** modification, are permitted provided that the following conditions are met:
**     * Redistributions of source code must retain the above copyright
**       notice, this list of conditions and the following disclaimer.
**     * Redistributions in binary form must reproduce the above copyright
**       notice, this list of conditions and the following disclaimer in the
**       documentation and/or other materials provided with the distribution.
**     * Neither the name of the Johannes Fetz nor the
**       names of its contributors may be used to endorse or promote products
**       derived from this software without specific prior written permission.
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AN
** ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
** WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
** DISCLAIMED. IN NO EVENT SHALL Johannes Fetz BE LIABLE FOR ANY
** DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
** (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
** LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
** ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
** (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
** SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/
#include <jo/jo.h>
#include <jo/modem_hw.h>

/*============================================================================
 * Running a program on the modem (low level API: jo/modem_hw.h)
 *
 * The modem has its own CPU (NetLink: a Rockwell L39 controller, an R65C19 from the 6502
 * family). Its firmware has an undocumented AT** command that loads a program sent as
 * S-records into the controller's RAM and jumps to it. jo_modem_hw_run_program() does that.
 *
 * THIS IS NOT HOW TO SEND OR RECEIVE DATA WITH THE MODEM. To dial, answer, send and receive,
 * use the high level API in jo/modem.h (jo_modem_init(), jo_modem_dial(), jo_modem_send(),
 * jo_modem_recv()) and see the "demo - modem" sample. A program on the modem replaces its
 * firmware until it gives control back: it is for tools (tests, diagnostics, reading the
 * modem's ROM), not for games.
 *
 * The program (g_program below, 40 bytes of 6502 code) sends the 4 bytes DE AD BE EF to the
 * Saturn, then restarts the modem's firmware. This sample:
 *   1. powers the modem on and finds it (jo_modem_hw_power_on(), jo_modem_hw_detect())
 *   2. waits for A (the modem needs a few seconds after power-on before it answers AT)
 *   3. checks that the modem answers AT at 14400 bps and turns the command echo off (ATE0)
 *   4. turns the program into S-records, uploads and starts it (jo_modem_hw_run_program())
 *   5. reads the 4 bytes the program sends (jo_modem_hw_getc())
 *   6. checks that the restarted firmware answers AT again
 *
 * This sample was tested on both the NetLink and the Japanese Sega Saturn Modem: the program
 * uses the same controller registers on both.
 *
 * Serial speed: this sample stays at 14400 bps, which both Saturn modems support. To go
 * faster, once the modem answered AT at 14400:
 *     jo_modem_hw_set_divisor(&g_uart, JO_MODEM_HW_DIVISOR_115200);
 *     wait a few frames: the firmware notices the new divisor and follows it
 *     jo_modem_hw_flush_rx(&g_uart);
 *     jo_modem_hw_command(&g_uart, JO_MODEM_HW_CMD_ATTENTION, JO_MODEM_HW_TIMEOUT) must return JO_MODEM_HW_OK
 * then run the program. The firmware only knows the JO_MODEM_HW_DIVISOR_* values. The NetLink
 * was tested at up to 115200 bps, also with a program running; the Japanese modem stops at 14400.
 *============================================================================*/

/*============================================================================
 * The program, for the modem's controller (NetLink: R65C19, 6502 family)
 *
 * It was written in 6502 assembly (cc65) and its 40 bytes are in g_program below. The source:
 *
 *             .org $BC00      ; controller RAM above everything the NetLink firmware uses
 *     HFIFO = $20             ; host FIFO: a byte written here arrives in the Saturn's UART RX FIFO
 *     GPFS  = $2E             ; bit 0 = the Saturn's RX FIFO is full
 *     FSR   = $30             ; bit 1 = the Saturn's RX FIFO is empty (it read everything)
 *     RESET = $FFFE           ; R65C19 reset vector
 *
 *     start:  sei             ; the firmware is not running anymore: no interrupts
 *             cld
 *             ldx #0
 *     send:   lda dword,x
 *             beq drain       ; 0 ends the message
 *             jsr putc
 *             inx
 *             bne send
 *     drain:  lda FSR         ; wait until the Saturn has read everything
 *             and #$02
 *             beq drain
 *             jmp (RESET)     ; restart the firmware
 *
 *     putc:   pha             ; send A to the Saturn, waiting while its RX FIFO is full
 *     wfull:  lda GPFS
 *             and #$01
 *             bne wfull
 *             pla
 *             sta HFIFO
 *             rts
 *
 *     dword:  .byte $DE, $AD, $BE, $EF, 0
 *
 * Only NMOS 6502 opcodes: the R65C19 reuses several 65C02 encodings for its own instructions.
 *============================================================================*/

#define PROGRAM_ADDRESS                     0xBC00  // where the loader puts the program and jumps to
#define PROGRAM_RECORD_BYTES                16      // data bytes per S3 record (the loader takes at most 32)

static const unsigned char          g_program[] =
{
    0x78,                   // BC00 start: sei
    0xD8,                   // BC01        cld
    0xA2, 0x00,             // BC02        ldx #0
    0xBD, 0x23, 0xBC,       // BC04 send:  lda dword,x    ($BC23)
    0xF0, 0x06,             // BC07        beq drain      ($BC0F)
    0x20, 0x18, 0xBC,       // BC09        jsr putc       ($BC18)
    0xE8,                   // BC0C        inx
    0xD0, 0xF5,             // BC0D        bne send       ($BC04)
    0xA5, 0x30,             // BC0F drain: lda FSR
    0x29, 0x02,             // BC11        and #$02
    0xF0, 0xFA,             // BC13        beq drain      ($BC0F)
    0x6C, 0xFE, 0xFF,       // BC15        jmp (RESET)
    0x48,                   // BC18 putc:  pha
    0xA5, 0x2E,             // BC19 wfull: lda GPFS
    0x29, 0x01,             // BC1B        and #$01
    0xD0, 0xFA,             // BC1D        bne wfull      ($BC19)
    0x68,                   // BC1F        pla
    0x85, 0x20,             // BC20        sta HFIFO
    0x60,                   // BC22        rts
    0xDE, 0xAD, 0xBE, 0xEF, // BC23 dword: the reply
    0x00,                   // BC27        end of the reply
};

// the 4 reply bytes start 5 bytes before the end (before the 0 that ends them)
#define PROGRAM_REPLY_OFFSET                (sizeof(g_program) - 5)

// S3 records (one per PROGRAM_RECORD_BYTES) and the S7 record, built by build_records()
#define PROGRAM_RECORD_COUNT                ((sizeof(g_program) + PROGRAM_RECORD_BYTES - 1) / PROGRAM_RECORD_BYTES + 1)
#define PROGRAM_RECORD_SIZE                 (4 + 2 * (5 + PROGRAM_RECORD_BYTES + 1) + 1)

static char                         g_records[PROGRAM_RECORD_COUNT][PROGRAM_RECORD_SIZE];
static const char                   *g_record_pointers[PROGRAM_RECORD_COUNT];

#define BOOT_WAIT_FRAMES        (3 * 60)    // AT right after power-on gets no answer on hardware
#define PROBE_ATTEMPTS          3
#define RESTART_WAIT_FRAMES     60          // let the restarted firmware boot before AT

typedef enum
{
    STATE_NO_MODEM = 0,
    STATE_BOOTING,          // waiting BOOT_WAIT_FRAMES after power-on
    STATE_READY,            // press A
    STATE_RUNNING,          // set up, upload, read the reply (blocking, a few seconds)
    STATE_RESTARTING,       // waiting for the firmware to restart
    STATE_DONE,
}                                   state_t;

static jo_modem_hw_uart             g_uart;
static state_t                      g_state = STATE_NO_MODEM;
static unsigned int                 g_state_frame = 0;      // VBLANK count when g_state was set

static const char                   *g_result = "";         // last step's result
static unsigned char                g_reply[4];             // what the program sent
static int                          g_reply_len = 0;
static bool                         g_reply_ok = false;
static bool                         g_modem_back = false;

static void                         set_state(state_t state)
{
    g_state = state;
    g_state_frame = jo_core_get_vblank_count();
}

static unsigned int                 state_frames(void)
{
    return jo_core_get_vblank_count() - g_state_frame;
}

// the 4 bytes the program sends, most significant first
static unsigned char                expected_byte(int i)
{
    return g_program[PROGRAM_REPLY_OFFSET + i];
}

// appends a byte as 2 hex digits
static char                         *put_hex(char *out, unsigned char value)
{
    static const char               digits[] = "0123456789ABCDEF";

    *out++ = digits[value >> 4];
    *out++ = digits[value & 0x0F];
    return out;
}

// one Motorola S-record: "S<type>", the count, a 4-byte address, the data, the checksum
static void                         build_record(char *out, char type, unsigned int address, const unsigned char *data, int size)
{
    unsigned char                   field[5];
    unsigned char                   checksum = 0;
    int                             i;

    field[0] = (unsigned char)(size + 5);   // address (4), data and checksum (1)
    field[1] = (unsigned char)(address >> 24);
    field[2] = (unsigned char)(address >> 16);
    field[3] = (unsigned char)(address >> 8);
    field[4] = (unsigned char)address;
    *out++ = 'S';
    *out++ = type;

    for (i = 0; i < 5; i++)
    {
        out = put_hex(out, field[i]);
        checksum += field[i];
    }

    for (i = 0; i < size; i++)
    {
        out = put_hex(out, data[i]);
        checksum += data[i];
    }

    out = put_hex(out, (unsigned char)~checksum);
    *out = '\0';
}

// g_program as S3 records in order from PROGRAM_ADDRESS (the loader jumps to the first one's
// address), then an S7 record that starts it
static void                         build_records(void)
{
    unsigned int                    offset;
    int                             size;
    int                             n = 0;

    for (offset = 0; offset < sizeof(g_program); offset += PROGRAM_RECORD_BYTES)
    {
        size = (int)(sizeof(g_program) - offset);

        if (size > PROGRAM_RECORD_BYTES)
            size = PROGRAM_RECORD_BYTES;

        build_record(g_records[n], '3', PROGRAM_ADDRESS + offset, g_program + offset, size);
        g_record_pointers[n] = g_records[n];
        n++;
    }

    build_record(g_records[n], '7', PROGRAM_ADDRESS, JO_NULL, 0);
    g_record_pointers[n] = g_records[n];
}

// steps 3 to 5 (blocking)
static void                         run_program(void)
{
    jo_modem_hw_result              result = JO_MODEM_HW_TIMEOUT_ERROR;
    int                             attempt;
    int                             i;
    int                             c;

    g_reply_len = 0;
    g_reply_ok = false;
    g_modem_back = false;

    // 3. the modem must answer AT; 14400 works with both Saturn modems
    for (attempt = 0; attempt < PROBE_ATTEMPTS && result != JO_MODEM_HW_OK; attempt++)
    {
        result = jo_modem_hw_probe(&g_uart, JO_MODEM_HW_DIVISOR_14400);
    }

    if (result != JO_MODEM_HW_OK)
    {
        g_result = "The modem does not answer AT";
        return;
    }

    if (jo_modem_hw_command(&g_uart, JO_MODEM_HW_CMD_ECHO_OFF, JO_MODEM_HW_TIMEOUT) != JO_MODEM_HW_OK)
    {
        g_result = "ATE0 failed";
        return;
    }

    // 4. upload with AT** and start the program
    build_records();
    result = jo_modem_hw_run_program(&g_uart, g_record_pointers, (int)PROGRAM_RECORD_COUNT);

    if (result == JO_MODEM_HW_ERROR)
    {
        g_result = "AT** refused";
        return;
    }

    if (result != JO_MODEM_HW_OK)
    {
        g_result = "The loader stopped answering";
        return;
    }

    // 5. the program now owns the UART: read what it sends
    while (g_reply_len < 4)
    {
        c = jo_modem_hw_getc(&g_uart, JO_MODEM_HW_TIMEOUT);

        if (c < 0)
        {
            break;
        }

        g_reply[g_reply_len++] = (unsigned char)c;
    }

    g_reply_ok = (g_reply_len == 4);
    for (i = 0; i < g_reply_len; i++)
    {
        if (g_reply[i] != expected_byte(i))
        {
            g_reply_ok = false;
        }
    }

    if (g_reply_ok)
    {
        g_result = "The program ran";
    }
    else
    {
        g_result = "Wrong or missing reply";
    }
}

static void                         my_update(void)
{
    switch (g_state)
    {
        case STATE_NO_MODEM:
            break;

        case STATE_BOOTING:
            if (state_frames() >= BOOT_WAIT_FRAMES)
            {
                set_state(STATE_READY);
            }

            break;

        case STATE_READY:
        case STATE_DONE:
            if (jo_is_input_key_down(0, JO_KEY_A))
            {
                g_result = "Running...";
                g_reply_len = 0;
                set_state(STATE_RUNNING);
            }

            break;

        case STATE_RUNNING:
            // let "Running..." show before blocking
            if (state_frames() < 2)
            {
                break;
            }

            run_program();

            if (g_reply_len > 0)
            {
                set_state(STATE_RESTARTING);
            }
            else
            {
                set_state(STATE_DONE);
            }

            break;

        case STATE_RESTARTING:
            // 6. the program restarted the firmware: it should answer AT again
            if (state_frames() < RESTART_WAIT_FRAMES)
            {
                break;
            }

            g_modem_back = (jo_modem_hw_probe(&g_uart, JO_MODEM_HW_DIVISOR_14400) == JO_MODEM_HW_OK);
            set_state(STATE_DONE);
            break;
    }
}

static void                         my_draw(void)
{
    int                             i;

    jo_printf(7, 2, "Run a Program on the Modem");

    jo_printf(1, 4, "Uploads a 40-byte program to the");
    jo_printf(1, 5, "modem's own CPU (AT**). It sends back");
    jo_printf(1, 6, "DE AD BE EF and restarts the modem.");
    jo_printf(1, 8, "This is NOT how to send or receive");
    jo_printf(1, 9, "data: use jo/modem.h for that");
    jo_printf(1, 10, "(see the \"demo - modem\" sample).");

    switch (g_state)
    {
        case STATE_NO_MODEM:
            jo_printf(1, 13, "No modem found");
            break;

        case STATE_BOOTING:
            jo_printf(1, 13, "%-38s", "Waiting for the modem to start...");
            break;

        case STATE_READY:
            jo_printf(1, 13, "%-38s", "Press A to run the program");
            break;

        case STATE_RUNNING:
        case STATE_RESTARTING:
        case STATE_DONE:
            if (g_state == STATE_DONE)
            {
                jo_printf(1, 13, "%-38s", "Press A to run it again");
            }
            else
            {
                jo_printf(1, 13, "%-38s", "");
            }

            jo_printf(1, 15, "Result:   %-28s", g_result);
            jo_printf(1, 16, "Expected: %02X %02X %02X %02X", expected_byte(0), expected_byte(1), expected_byte(2), expected_byte(3));
            jo_printf(1, 17, "Received: %-28s", "");
            for (i = 0; i < g_reply_len; i++)
            {
                jo_printf(11 + i * 3, 17, "%02X", g_reply[i]);
            }

            if (g_state == STATE_DONE && g_reply_len > 0)
            {
                jo_printf(1, 18, "Modem answers AT again: %-3s", g_modem_back ? "yes" : "no");
            }
            else
            {
                jo_printf(1, 18, "%-38s", "");
            }

            break;
    }
}

void                                jo_main(void)
{
    jo_core_init(JO_COLOR_Black);

    // 1. power the modem on (about 0.7 s) and find its UART
    jo_modem_hw_power_on();

    if (jo_modem_hw_detect(&g_uart))
    {
        set_state(STATE_BOOTING);
    }

    jo_core_add_callback(my_draw);
    jo_core_add_callback(my_update);
    jo_core_run();
}
