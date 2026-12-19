/*
** Jo Sega Saturn Engine
** Copyright (c) 2012-2025, Johannes Fetz (johannesfetz@gmail.com)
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
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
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
#include <jo/modem.h>
#include <jo/modem_hw.h>

/* Set up after the probe (one at a time, blocking) */
static const char * const           __jo_modem_init_commands[] =
{
    JO_MODEM_HW_CMD_RESET,
    JO_MODEM_HW_CMD_ECHO_OFF,
    JO_MODEM_HW_CMD_TEXT_RESULTS,
    JO_MODEM_HW_CMD_EXTENDED_RESULTS,     /* jo_modem_dial() picks X3 or X4 per call */
    JO_MODEM_HW_CMD_FLOW_RTS_CTS,
    JO_MODEM_HW_CMD_NO_AUTO_ANSWER,       /* jo_modem_answer() answers on RING */
    JO_MODEM_HW_CMD_CONNECT_LINE_RATE,
};

/* Answering (ATA) gives up after the modem's own S7 = 50 s, plus a margin */
#define JO_MODEM_ANSWER_SECONDS         (60)

static jo_modem_hw_uart             __jo_modem_uart;
static jo_modem_status              __jo_modem_status = JO_MODEM_STATUS_NOT_PRESENT;
static jo_modem_error               __jo_modem_error = JO_MODEM_ERROR_NONE;
/* WAITING_FOR_CALL: ATA sent (else waiting for RING) */
static bool                         __jo_modem_answering;
/* jo_modem_cancel() while a command runs */
static bool                         __jo_modem_cancelled;
/* DCD seen since CONNECT */
static bool                         __jo_modem_carrier_seen;
/* jo_modem_detect() found it, jo_modem_init() not run yet */
static bool                         __jo_modem_detected;

static jo_modem_error               jo_modem_error_from_result(const jo_modem_hw_result result)
{
    if (__jo_modem_cancelled)
        return JO_MODEM_ERROR_CANCELLED;

    switch (result)
    {
        case JO_MODEM_HW_OK:
            return JO_MODEM_ERROR_NONE;
        case JO_MODEM_HW_BUSY:
            return JO_MODEM_ERROR_BUSY;
        case JO_MODEM_HW_NO_ANSWER:
            return JO_MODEM_ERROR_NO_ANSWER;
        case JO_MODEM_HW_NO_DIALTONE:
            return JO_MODEM_ERROR_NO_DIALTONE;
        case JO_MODEM_HW_NO_CARRIER:
            return JO_MODEM_ERROR_NO_CARRIER;
        case JO_MODEM_HW_TIMEOUT_ERROR:
            return JO_MODEM_ERROR_TIMEOUT;
        case JO_MODEM_HW_DELAYED:
        case JO_MODEM_HW_BLACKLISTED:
            return JO_MODEM_ERROR_REFUSED;
        default:
            return JO_MODEM_ERROR_OTHER;
    }
}

static void                         jo_modem_set_idle(const jo_modem_error error)
{
    __jo_modem_status = JO_MODEM_STATUS_IDLE;
    __jo_modem_error = error;
    __jo_modem_answering = false;
    __jo_modem_cancelled = false;
}

static void                         jo_modem_set_connected(void)
{
    __jo_modem_status = JO_MODEM_STATUS_CONNECTED;
    __jo_modem_error = JO_MODEM_ERROR_NONE;
    __jo_modem_answering = false;
    __jo_modem_cancelled = false;
    __jo_modem_carrier_seen = false;
}

bool                                jo_modem_detect(void)
{
    jo_modem_hw_async_abort();
    jo_modem_hw_async_reset();

    __jo_modem_status = JO_MODEM_STATUS_NOT_PRESENT;
    __jo_modem_error = JO_MODEM_ERROR_NO_MODEM;

    jo_modem_hw_power_on();

    __jo_modem_detected = jo_modem_hw_detect(&__jo_modem_uart);

    return __jo_modem_detected;
}

bool                                jo_modem_init(void)
{
    unsigned int                    i;

    if (!__jo_modem_detected && !jo_modem_detect())
        return false;

    /* the next jo_modem_init() restarts the modem again */
    __jo_modem_detected = false;

    /* 14400: the highest UART rate the Sega Saturn Modem takes, fine for the NetLink too */
    if (jo_modem_hw_probe(&__jo_modem_uart, JO_MODEM_HW_DIVISOR_14400) != JO_MODEM_HW_OK)
        return false;

    for (i = 0; i < sizeof(__jo_modem_init_commands) / sizeof(__jo_modem_init_commands[0]); ++i)
    {
        if (jo_modem_hw_command(&__jo_modem_uart, __jo_modem_init_commands[i], JO_MODEM_HW_TIMEOUT) != JO_MODEM_HW_OK)
        {
            __jo_modem_error = JO_MODEM_ERROR_OTHER;
            return false;
        }
    }

    jo_modem_set_idle(JO_MODEM_ERROR_NONE);

    return true;
}

bool                                jo_modem_dial(const char * const number, const unsigned int timeout_frames, const bool ignore_dial_tone)
{
    /* NetLink firmware: X3 dials blind after S6 (4 s) and never reports NO DIALTONE, X4 waits for a dial tone.
       Both report BUSY. The X level is set on the dial line itself: "ATX3DT<number>" or "ATX4DT<number>" */
    char                            cmd[JO_MODEM_HW_LINE_MAX];
    const char                      *src;
    unsigned int                    i;

    if (__jo_modem_status != JO_MODEM_STATUS_IDLE || !number || !*number)
        return false;

    i = 0;

    for (src = ignore_dial_tone ? JO_MODEM_HW_CMD_DIAL_BLIND : JO_MODEM_HW_CMD_DIAL_WAIT_TONE; *src; ++src)
        cmd[i++] = *src;

    for (src = number; *src; ++src)
    {
        if (i >= sizeof(cmd) - 1)
            return false;

        cmd[i++] = *src;
    }

    cmd[i] = '\0';

    jo_modem_hw_async_reset();

    if (!jo_modem_hw_async_command(cmd, timeout_frames))
        return false;

    __jo_modem_status = JO_MODEM_STATUS_DIALING;
    __jo_modem_error = JO_MODEM_ERROR_NONE;
    __jo_modem_cancelled = false;

    return true;
}

bool                                jo_modem_answer(const unsigned int timeout_frames)
{
    if (__jo_modem_status != JO_MODEM_STATUS_IDLE)
        return false;

    jo_modem_hw_async_reset();

    if (!jo_modem_hw_async_wait(timeout_frames))
        return false;

    __jo_modem_status = JO_MODEM_STATUS_WAITING_FOR_CALL;
    __jo_modem_error = JO_MODEM_ERROR_NONE;
    __jo_modem_answering = false;
    __jo_modem_cancelled = false;

    return true;
}

void                                jo_modem_cancel(void)
{
    if (__jo_modem_status == JO_MODEM_STATUS_WAITING_FOR_CALL && !__jo_modem_answering)
    {
        /* nothing was sent to the modem: just stop waiting for RING */
        jo_modem_hw_async_abort();
        jo_modem_set_idle(JO_MODEM_ERROR_CANCELLED);
        return;
    }

    if (__jo_modem_status != JO_MODEM_STATUS_DIALING && __jo_modem_status != JO_MODEM_STATUS_WAITING_FOR_CALL)
        return;

    /* ATD or ATA: any character stops it, the result then comes back through jo_modem_update() */
    if (!__jo_modem_cancelled && jo_modem_hw_async_cancel())
        __jo_modem_cancelled = true;
}

void                                jo_modem_hangup(void)
{
    if (__jo_modem_status == JO_MODEM_STATUS_CONNECTED)
    {
        if (jo_modem_hw_async_hangup(&__jo_modem_uart))
        {
            __jo_modem_status = JO_MODEM_STATUS_HANGING_UP;
            __jo_modem_error = JO_MODEM_ERROR_NONE;
        }
    }
    else
    {
        jo_modem_cancel();
    }
}

void                                jo_modem_update(void)
{
    jo_modem_hw_result              result;
    int                             service;

    switch (__jo_modem_status)
    {
        case JO_MODEM_STATUS_CONNECTED:
            service = jo_modem_hw_service(&__jo_modem_uart);

            /* the modem drives DCD from the carrier (AT&C1): only trust a drop once it was seen up */
            if (!(service & JO_MODEM_HW_SERVICE_NO_CARRIER))
                __jo_modem_carrier_seen = true;
            else if (__jo_modem_carrier_seen)
                jo_modem_set_idle(JO_MODEM_ERROR_CARRIER_LOST);   /* the modem is back in command mode by itself */

            return;

        case JO_MODEM_STATUS_DIALING:
        case JO_MODEM_STATUS_WAITING_FOR_CALL:
        case JO_MODEM_STATUS_HANGING_UP:
            result = jo_modem_hw_async_poll(&__jo_modem_uart);

            if (result == JO_MODEM_HW_IN_PROGRESS)
                return;

            break;

        default:
            return;
    }

    if (__jo_modem_status == JO_MODEM_STATUS_HANGING_UP)
    {
        /* jo_modem_error_from_result() keeps JO_MODEM_ERROR_CANCELLED for a call cancelled too late */
        jo_modem_set_idle(jo_modem_error_from_result(result));
        return;
    }

    if (__jo_modem_status == JO_MODEM_STATUS_WAITING_FOR_CALL && !__jo_modem_answering)
    {
        if (result != JO_MODEM_HW_RING)
        {
            jo_modem_set_idle(jo_modem_error_from_result(result));
            return;
        }

        /* the phone rings: pick up */
        if (!jo_modem_hw_async_command(JO_MODEM_HW_CMD_ANSWER, (unsigned int)(JO_MODEM_ANSWER_SECONDS * jo_core_get_refresh_rate())))
        {
            jo_modem_set_idle(JO_MODEM_ERROR_OTHER);
            return;
        }

        __jo_modem_answering = true;
        return;
    }

    /* end of ATD or ATA */
    if (result == JO_MODEM_HW_CONNECT && !__jo_modem_cancelled)
    {
        jo_modem_set_connected();
    }
    else if (result == JO_MODEM_HW_CONNECT)
    {
        /* cancelled too late: the call connected anyway, hang it up (__jo_modem_cancelled stays set) */
        if (jo_modem_hw_async_hangup(&__jo_modem_uart))
            __jo_modem_status = JO_MODEM_STATUS_HANGING_UP;
        else
            jo_modem_set_connected();
    }
    else
    {
        jo_modem_set_idle(jo_modem_error_from_result(result));
    }
}

jo_modem_status                     jo_modem_get_status(void)
{
    return __jo_modem_status;
}

jo_modem_error                      jo_modem_get_error(void)
{
    return __jo_modem_error;
}

int                                 jo_modem_send(const void * const data, const int size)
{
    if (__jo_modem_status != JO_MODEM_STATUS_CONNECTED || !data || size <= 0)
        return 0;

    return jo_modem_hw_async_write((const uint8_t *)data, size);
}

int                                 jo_modem_recv(void * const buffer, const int max_size)
{
    if (!buffer || max_size <= 0)
        return 0;

    return jo_modem_hw_async_read((uint8_t *)buffer, max_size);
}

int                                 jo_modem_send_pending(void)
{
    return jo_modem_hw_async_tx_pending();
}

int                                 jo_modem_recv_available(void)
{
    return jo_modem_hw_async_rx_available();
}

/*
** END OF FILE
*/
