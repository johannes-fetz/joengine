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
#include <jo/modem_hw.h>

#if (JO_MODEM_HW_RX_SIZE & (JO_MODEM_HW_RX_SIZE - 1)) || (JO_MODEM_HW_TX_SIZE & (JO_MODEM_HW_TX_SIZE - 1))
# error "JO_MODEM_HW_RX_SIZE and JO_MODEM_HW_TX_SIZE must be powers of two"
#endif

/* Saturn quirk: write 0xFF here after every UART register access */
#define JO_MODEM_HW_QUIRK_ADDR          (*(volatile uint8_t *)0x2582503D)
/* Register address without the quirk (detection, before the UART is known) */
#define JO_MODEM_HW_REG_RAW(u, n)       (*(volatile uint8_t *)((u)->base + (uint32_t)(n) * (u)->stride))

#define JO_MODEM_HW_BOOT_LOOPS          2000000   /* controller boot after power-on (~700 ms) */
#define JO_MODEM_HW_SETTLE_LOOPS        2000000   /* settle after UART setup (~700 ms) */
#define JO_MODEM_HW_PROBE_TIMEOUT       3000000   /* AT probe (~1 s) */
#define JO_MODEM_HW_GUARD_LOOPS         3500000   /* +++ guard time (S12 = 1 s, ~1.2 s here) */
#define JO_MODEM_HW_DTR_DROP_LOOPS      300000    /* ~100 ms DTR low (> S25 = 50 ms) */
#define JO_MODEM_HW_LOADER_START_LOOPS  600000    /* AT** loader starts 200 ms after its message */
#define JO_MODEM_HW_PUTC_TIMEOUT        200000
#define JO_MODEM_HW_ASYNC_HANGUP_FRAMES (5 * 60)  /* each hang-up phase gives up after ~5 s */
#define JO_MODEM_HW_SERVICE_RX_MAX      256       /* RX FIFO reads per jo_modem_hw_service() */

static void                         jo_modem_hw_delay(uint32_t loops)
{
    for (volatile uint32_t i = 0; i < loops; ++i)
        ;
}

/*
** Reply parsing
*/

static char                         __jo_modem_hw_response[JO_MODEM_HW_RESPONSE_MAX];
static int                          __jo_modem_hw_response_len;
static unsigned int                 __jo_modem_hw_connect_rate;

static void                         jo_modem_hw_response_clear(void)
{
    __jo_modem_hw_response_len = 0;
    __jo_modem_hw_response[0] = '\0';
}

/* Keep a reply line (lines separated by '\n'; a reply too long is cut) */
static void                         jo_modem_hw_response_add(const char *line)
{
    int                             len = jo_strlen(line);

    if (__jo_modem_hw_response_len > 0 && __jo_modem_hw_response_len < JO_MODEM_HW_RESPONSE_MAX - 1)
        __jo_modem_hw_response[__jo_modem_hw_response_len++] = '\n';

    if (len > JO_MODEM_HW_RESPONSE_MAX - 1 - __jo_modem_hw_response_len)
        len = JO_MODEM_HW_RESPONSE_MAX - 1 - __jo_modem_hw_response_len;

    jo_memcpy(__jo_modem_hw_response + __jo_modem_hw_response_len, line, len);

    __jo_modem_hw_response_len += len;
    __jo_modem_hw_response[__jo_modem_hw_response_len] = '\0';
}

static bool                         jo_modem_hw_starts_with(const char *s, const char *prefix)
{
    while (*prefix)
    {
        if (*s++ != *prefix++)
            return false;
    }

    return true;
}

/* Numeric (ATV0) CONNECT codes -> rate (ROM table 6CFC/6D78) */
static unsigned int                 jo_modem_hw_numeric_connect_rate(const int code)
{
    switch (code)
    {
        case 9:
            return 600;
        case 5:
            return 1200;
        case 10:
            return 2400;
        case 11:
            return 4800;
        case 13:
            return 7200;
        case 12:
            return 9600;
        case 14:
            return 12000;
        case 15:
            return 14400;
        case 59:
            return 16800;
        case 16:
            return 19200;
        case 61:
            return 21600;
        case 62:
            return 24000;
        case 63:
            return 26400;
        case 64:
            return 28800;
        case 17:
            return 38400;
        case 18:
            return 57600;
        case 19:
            return 115200;
        case 22:   /* 75TX/1200RX */
        case 23:   /* 1200TX/75RX */
            return 1200;
        default:
            return 0;
    }
}

/* Keep a reply line and map it to a result: only final result lines give one,
 * echo and informational lines give JO_MODEM_HW_UNKNOWN. Text (ATV1) and numeric (ATV0). */
static jo_modem_hw_result           jo_modem_hw_parse_line(const char *line)
{
    int                             len;
    int                             code;
    int                             i;

    /* skip noise left in the FIFO (e.g. after power-on) */
    while (*line && (*line < ' ' || *line > '~'))
        ++line;

    if (!*line)
        return JO_MODEM_HW_UNKNOWN;

    jo_modem_hw_response_add(line);

    if (jo_modem_hw_starts_with(line, JO_MODEM_HW_REPLY_OK))
        return JO_MODEM_HW_OK;

    if (jo_modem_hw_starts_with(line, JO_MODEM_HW_REPLY_CONNECT))
    {
        unsigned int rate = 0;
        const char *p = line + sizeof(JO_MODEM_HW_REPLY_CONNECT) - 1;
        while (*p == ' ')
            ++p;
        while (*p >= '0' && *p <= '9')
            rate = rate * 10 + (unsigned int)(*p++ - '0');

        __jo_modem_hw_connect_rate = rate;   /* 0 for a bare "CONNECT" */
        return JO_MODEM_HW_CONNECT;
    }

    if (jo_modem_hw_starts_with(line, JO_MODEM_HW_REPLY_NO_CARRIER))
        return JO_MODEM_HW_NO_CARRIER;

    if (jo_modem_hw_starts_with(line, JO_MODEM_HW_REPLY_ERROR))
        return JO_MODEM_HW_ERROR;

    if (jo_modem_hw_starts_with(line, JO_MODEM_HW_REPLY_FAX_ERROR))
        return JO_MODEM_HW_ERROR;

    if (jo_modem_hw_starts_with(line, JO_MODEM_HW_REPLY_NO_DIALTONE))
        return JO_MODEM_HW_NO_DIALTONE;

    if (jo_modem_hw_starts_with(line, JO_MODEM_HW_REPLY_BUSY))
        return JO_MODEM_HW_BUSY;

    if (jo_modem_hw_starts_with(line, JO_MODEM_HW_REPLY_NO_ANSWER))
        return JO_MODEM_HW_NO_ANSWER;

    if (jo_modem_hw_starts_with(line, JO_MODEM_HW_REPLY_RING))
        return JO_MODEM_HW_RING;

    if (jo_modem_hw_starts_with(line, JO_MODEM_HW_REPLY_DELAYED))
        return JO_MODEM_HW_DELAYED;

    if (jo_modem_hw_starts_with(line, JO_MODEM_HW_REPLY_BLACKLISTED))
        return JO_MODEM_HW_BLACKLISTED;

    /* numeric result codes: the whole line is a number */
    len = jo_strlen(line);

    if (len < 1 || len > 3)
        return JO_MODEM_HW_UNKNOWN;

    code = 0;
    for (i = 0; i < len; ++i)
    {
        if (line[i] < '0' || line[i] > '9')
            return JO_MODEM_HW_UNKNOWN;

        code = code * 10 + (line[i] - '0');
    }
    switch (code)
    {
        case 0:
            return JO_MODEM_HW_OK;
        case 2:
            return JO_MODEM_HW_RING;
        case 3:
            return JO_MODEM_HW_NO_CARRIER;
        case 4:
            return JO_MODEM_HW_ERROR;
        case 6:
            return JO_MODEM_HW_NO_DIALTONE;
        case 7:
            return JO_MODEM_HW_BUSY;
        case 8:
            return JO_MODEM_HW_NO_ANSWER;
        case 24:
            return JO_MODEM_HW_DELAYED;
        case 32:
            return JO_MODEM_HW_BLACKLISTED;
        case 34:
            return JO_MODEM_HW_ERROR;   /* +FCERROR */
        default:
            break;
    }

    if (code == 1 || jo_modem_hw_numeric_connect_rate(code))
    {
        __jo_modem_hw_connect_rate = (code == 1) ? 0 : jo_modem_hw_numeric_connect_rate(code);
        return JO_MODEM_HW_CONNECT;
    }

    return JO_MODEM_HW_UNKNOWN;
}

const char                          *jo_modem_hw_get_response(void)
{
    return __jo_modem_hw_response;
}

unsigned int                        jo_modem_hw_get_connect_rate(void)
{
    return __jo_modem_hw_connect_rate;
}

/* "ATDT<number>" into cmd (size bytes); false if it does not fit */
static bool                         jo_modem_hw_build_dial(char *cmd, const unsigned int size, const char *number)
{
    static const char               prefix[] = JO_MODEM_HW_CMD_DIAL;
    unsigned int                    i;

    if (!number)
        return false;

    for (i = 0; prefix[i]; ++i)
        cmd[i] = prefix[i];
    for (; *number; ++number)
    {
        if (i >= size - 1)
            return false;

        cmd[i++] = *number;
    }
    cmd[i] = '\0';
    return true;
}

/*
** Power and detection
*/

void                                jo_modem_hw_power_on(void)
{
    __jo_smpc_command(DisableNetlink);
    jo_modem_hw_delay(100000);
    __jo_smpc_command(EnableNetlink);
    jo_modem_hw_delay(JO_MODEM_HW_BOOT_LOOPS);   /* the controller boots from its ROM */
}

void                                jo_modem_hw_power_off(void)
{
    __jo_smpc_command(DisableNetlink);
}

/* LSR not open bus (0xFF) and two scratch register write/readbacks */
static bool                         jo_modem_hw_uart_present(const jo_modem_hw_uart * const uart)
{
    if (JO_MODEM_HW_REG_RAW(uart, JO_MODEM_HW_LSR) == 0xFF)
        return false;

    JO_MODEM_HW_REG_RAW(uart, JO_MODEM_HW_SCR) = 0xA5;
    jo_modem_hw_delay(100);

    if (JO_MODEM_HW_REG_RAW(uart, JO_MODEM_HW_SCR) != 0xA5)
        return false;

    JO_MODEM_HW_REG_RAW(uart, JO_MODEM_HW_SCR) = 0x5A;
    jo_modem_hw_delay(100);
    return JO_MODEM_HW_REG_RAW(uart, JO_MODEM_HW_SCR) == 0x5A;
}

bool                                jo_modem_hw_detect(jo_modem_hw_uart * const uart)
{
    static const uint32_t           bases[] = { 0x25895001, 0x04895001 };
    unsigned int                    i;

    if (!uart)
        return false;

    for (i = 0; i < sizeof(bases) / sizeof(bases[0]); ++i)
    {
        uart->base = bases[i];
        uart->stride = 4;

        if (jo_modem_hw_uart_present(uart))
            return true;
    }

    return false;
}

/*
** UART access
*/

uint8_t                             jo_modem_hw_reg_read(const jo_modem_hw_uart * const uart, const int reg)
{
    uint8_t                         value = JO_MODEM_HW_REG_RAW(uart, reg);

    JO_MODEM_HW_QUIRK_ADDR = 0xFF;
    return value;
}

void                                jo_modem_hw_reg_write(const jo_modem_hw_uart * const uart, const int reg, const uint8_t value)
{
    JO_MODEM_HW_REG_RAW(uart, reg) = value;
    JO_MODEM_HW_QUIRK_ADDR = 0xFF;
}

void                                jo_modem_hw_set_divisor(const jo_modem_hw_uart * const uart, const uint16_t divisor)
{
    uint8_t                         lcr = jo_modem_hw_reg_read(uart, JO_MODEM_HW_LCR);

    jo_modem_hw_reg_write(uart, JO_MODEM_HW_LCR, lcr | JO_MODEM_HW_LCR_DLAB);
    jo_modem_hw_reg_write(uart, JO_MODEM_HW_DLL, (uint8_t)(divisor & 0xFF));
    jo_modem_hw_reg_write(uart, JO_MODEM_HW_DLM, (uint8_t)(divisor >> 8));
    jo_modem_hw_reg_write(uart, JO_MODEM_HW_LCR, lcr & ~JO_MODEM_HW_LCR_DLAB);
}

void                                jo_modem_hw_uart_init(const jo_modem_hw_uart * const uart, const uint16_t divisor)
{
    jo_modem_hw_reg_write(uart, JO_MODEM_HW_IER, 0x00);
    jo_modem_hw_reg_write(uart, JO_MODEM_HW_LCR, JO_MODEM_HW_LCR_8N1);

    if (divisor > 0)
        jo_modem_hw_set_divisor(uart, divisor);

    jo_modem_hw_reg_write(uart, JO_MODEM_HW_FCR, JO_MODEM_HW_FCR_INIT);
    /* the controller may need OUT2 as host-ready */
    jo_modem_hw_reg_write(uart, JO_MODEM_HW_MCR, JO_MODEM_HW_MCR_DTR | JO_MODEM_HW_MCR_RTS | JO_MODEM_HW_MCR_OUT2);
    jo_modem_hw_delay(50000);
}

bool                                jo_modem_hw_tx_ready(const jo_modem_hw_uart * const uart)
{
    return (jo_modem_hw_reg_read(uart, JO_MODEM_HW_LSR) & JO_MODEM_HW_LSR_THRE) != 0;
}

bool                                jo_modem_hw_rx_ready(const jo_modem_hw_uart * const uart)
{
    return (jo_modem_hw_reg_read(uart, JO_MODEM_HW_LSR) & JO_MODEM_HW_LSR_DR) != 0;
}

void                                jo_modem_hw_flush_rx(const jo_modem_hw_uart * const uart)
{
    while (jo_modem_hw_rx_ready(uart))
        (void)jo_modem_hw_reg_read(uart, JO_MODEM_HW_RBR);
}

bool                                jo_modem_hw_putc(const jo_modem_hw_uart * const uart, const uint8_t c)
{
    uint32_t                        timeout = JO_MODEM_HW_PUTC_TIMEOUT;

    while (!jo_modem_hw_tx_ready(uart))
    {
        if (--timeout == 0)
            return false;
    }

    jo_modem_hw_reg_write(uart, JO_MODEM_HW_THR, c);

    return true;
}

bool                                jo_modem_hw_puts(const jo_modem_hw_uart * const uart, const char *str)
{
    while (*str)
    {
        if (!jo_modem_hw_putc(uart, (uint8_t)*str++))
            return false;
    }
    return true;
}

int                                 jo_modem_hw_getc(const jo_modem_hw_uart * const uart, uint32_t timeout)
{
    while (timeout--)
    {
        if (jo_modem_hw_rx_ready(uart))
            return jo_modem_hw_reg_read(uart, JO_MODEM_HW_RBR);
    }
    return -1;
}

int                                 jo_modem_hw_write_burst(const jo_modem_hw_uart * const uart, const uint8_t *data, int len, const bool check_cts)
{
    int                             n;

    if (len <= 0)
        return 0;

    if (!jo_modem_hw_tx_ready(uart))
        return 0;

    if (check_cts && !jo_modem_hw_clear_to_send(uart))
        return 0;

    if (len > JO_MODEM_HW_FIFO_DEPTH)
        len = JO_MODEM_HW_FIFO_DEPTH;

    for (n = 0; n < len; ++n)
    {
        jo_modem_hw_reg_write(uart, JO_MODEM_HW_THR, data[n]);
    }

    return len;
}

void                                jo_modem_hw_set_dtr(const jo_modem_hw_uart * const uart, const bool on)
{
    jo_modem_hw_reg_write(uart, JO_MODEM_HW_MCR,
                          (on ? JO_MODEM_HW_MCR_DTR : 0) | JO_MODEM_HW_MCR_RTS | JO_MODEM_HW_MCR_OUT2);
}

bool                                jo_modem_hw_carrier_detected(const jo_modem_hw_uart * const uart)
{
    return (jo_modem_hw_reg_read(uart, JO_MODEM_HW_MSR) & JO_MODEM_HW_MSR_DCD) != 0;
}

bool                                jo_modem_hw_clear_to_send(const jo_modem_hw_uart * const uart)
{
    return (jo_modem_hw_reg_read(uart, JO_MODEM_HW_MSR) & JO_MODEM_HW_MSR_CTS) != 0;
}

/*
** Blocking modem functions
*/

/* Read a line up to CR/LF (leading CR/LF skipped)
 * @return its length, or -1 on timeout with nothing read */
static int                          jo_modem_hw_read_line(const jo_modem_hw_uart * const uart, char *buf, const int max_len, const uint32_t timeout)
{
    int                             len = 0;
    int                             c;

    while (len < max_len - 1)
    {
        c = jo_modem_hw_getc(uart, timeout);

        if (c < 0)
        {
            buf[len] = '\0';
            return len > 0 ? len : -1;
        }

        if (c == '\r' || c == '\n')
        {
            if (len > 0)
                break;
        }
        else
        {
            buf[len++] = (char)c;
        }
    }

    buf[len] = '\0';

    return len;
}

/* "ATDT...", "ATX3DT...": a D command that isn't &D (no ';' support: we never return to command mode) */
static bool                         jo_modem_hw_is_dial(const char *cmd)
{
    char                            prev = 0;

    for (; *cmd; prev = *cmd++)
    {
        if ((*cmd == 'D' || *cmd == 'd') && prev != '&')
            return true;
    }

    return false;
}

/* Wait for a final result line, keeping every line of the reply (a bare OK doesn't end a dial: see
 * jo_modem_hw_read_result()) */
static jo_modem_hw_result           jo_modem_hw_wait_result(const jo_modem_hw_uart * const uart, const uint32_t timeout, const bool dialing)
{
    char                            line[JO_MODEM_HW_LINE_MAX];
    jo_modem_hw_result              result;

    for (;;)
    {
        if (jo_modem_hw_read_line(uart, line, sizeof(line), timeout) < 0)
            return JO_MODEM_HW_TIMEOUT_ERROR;

        result = jo_modem_hw_parse_line(line);

        if (result != JO_MODEM_HW_UNKNOWN && !(dialing && result == JO_MODEM_HW_OK))
            return result;
    }
}

jo_modem_hw_result                  jo_modem_hw_command(const jo_modem_hw_uart * const uart, const char * const cmd, const uint32_t timeout)
{
    if (!cmd)
        return JO_MODEM_HW_ERROR;

    jo_modem_hw_response_clear();

    if (!jo_modem_hw_puts(uart, cmd) || !jo_modem_hw_puts(uart, JO_MODEM_HW_CR))
        return JO_MODEM_HW_TIMEOUT_ERROR;

    return jo_modem_hw_wait_result(uart, timeout, jo_modem_hw_is_dial(cmd));
}

jo_modem_hw_result                  jo_modem_hw_probe(const jo_modem_hw_uart * const uart, const uint16_t divisor)
{
    jo_modem_hw_uart_init(uart, divisor);
    jo_modem_hw_delay(JO_MODEM_HW_SETTLE_LOOPS);
    jo_modem_hw_flush_rx(uart);

    /* an echoed "AT" line may come first: jo_modem_hw_wait_result() skips it */
    if (jo_modem_hw_command(uart, JO_MODEM_HW_CMD_ATTENTION, JO_MODEM_HW_PROBE_TIMEOUT) != JO_MODEM_HW_OK)
        return JO_MODEM_HW_TIMEOUT_ERROR;

    return JO_MODEM_HW_OK;
}

jo_modem_hw_result                  jo_modem_hw_dial(const jo_modem_hw_uart * const uart, const char * const number, const uint32_t timeout)
{
    char                            cmd[JO_MODEM_HW_LINE_MAX];

    if (!jo_modem_hw_build_dial(cmd, sizeof(cmd), number))
        return JO_MODEM_HW_ERROR;

    return jo_modem_hw_command(uart, cmd, timeout);
}

void                                jo_modem_hw_escape(const jo_modem_hw_uart * const uart)
{
    jo_modem_hw_delay(JO_MODEM_HW_GUARD_LOOPS);
    jo_modem_hw_puts(uart, JO_MODEM_HW_CMD_ESCAPE);
    jo_modem_hw_delay(JO_MODEM_HW_GUARD_LOOPS);
}

jo_modem_hw_result                  jo_modem_hw_hangup(const jo_modem_hw_uart * const uart)
{
    uint32_t                        i;

    if (jo_modem_hw_carrier_detected(uart))
    {
        jo_modem_hw_set_dtr(uart, false);
        jo_modem_hw_delay(JO_MODEM_HW_DTR_DROP_LOOPS);
        jo_modem_hw_set_dtr(uart, true);
        for (i = 0; i < JO_MODEM_HW_TIMEOUT_LONG && jo_modem_hw_carrier_detected(uart); ++i)
            ;

        if (jo_modem_hw_carrier_detected(uart))
            jo_modem_hw_escape(uart);   /* AT&D0: DTR ignored */

        jo_modem_hw_flush_rx(uart); /* OK / NO CARRIER of the hang-up */
    }

    return jo_modem_hw_command(uart, JO_MODEM_HW_CMD_HANGUP, JO_MODEM_HW_TIMEOUT);
}

int                                 jo_modem_hw_send(const jo_modem_hw_uart * const uart, const uint8_t *data, int len)
{
    int                             sent = 0;
    int                             n;
    uint32_t                        timeout = JO_MODEM_HW_PUTC_TIMEOUT;

    if (!data)
        return 0;

    while (sent < len)
    {
        n = jo_modem_hw_write_burst(uart, data + sent, len - sent, true);

        if (n > 0)
        {
            sent += n;
            timeout = JO_MODEM_HW_PUTC_TIMEOUT;
        }
        else if (--timeout == 0)
        {
            break;
        }
    }
    return sent;
}

/* Wait for the '.' the loader sends for each record */
static bool                         jo_modem_hw_wait_record_ack(const jo_modem_hw_uart * const uart)
{
    int                             c;

    for (;;)
    {
        c = jo_modem_hw_getc(uart, JO_MODEM_HW_TIMEOUT);

        if (c < 0)
            return false;

        if (c == '.')
            return true;
    }
}

jo_modem_hw_result                  jo_modem_hw_run_program(const jo_modem_hw_uart * const uart, const char * const * const records, const int count)
{
    char                            line[JO_MODEM_HW_LINE_MAX];
    int                             i;

    if (!records || count <= 0)
        return JO_MODEM_HW_ERROR;

    jo_modem_hw_flush_rx(uart);
    jo_modem_hw_response_clear();

    if (!jo_modem_hw_puts(uart, JO_MODEM_HW_CMD_LOADER JO_MODEM_HW_CR))
        return JO_MODEM_HW_TIMEOUT_ERROR;

    /* "Download initiated .." or ERROR (online, or not 8N1); the echo may come first */
    for (;;)
    {
        if (jo_modem_hw_read_line(uart, line, sizeof(line), JO_MODEM_HW_TIMEOUT) < 0)
            return JO_MODEM_HW_TIMEOUT_ERROR;

        if (jo_modem_hw_parse_line(line) == JO_MODEM_HW_ERROR)
            return JO_MODEM_HW_ERROR;

        if (jo_modem_hw_starts_with(line, JO_MODEM_HW_REPLY_LOADER))
            break;
    }
    jo_modem_hw_delay(JO_MODEM_HW_LOADER_START_LOOPS);
    jo_modem_hw_flush_rx(uart);
    for (i = 0; i < count; ++i)
    {
        if (!records[i] || !jo_modem_hw_puts(uart, records[i]))
            return JO_MODEM_HW_TIMEOUT_ERROR;

        if (records[i][0] == 'S' && records[i][1] == '7')
            return JO_MODEM_HW_OK;   /* the loader jumps to the program, no '.' */

        if (!jo_modem_hw_puts(uart, JO_MODEM_HW_CRLF) || !jo_modem_hw_wait_record_ack(uart))
            return JO_MODEM_HW_TIMEOUT_ERROR;
    }
    return JO_MODEM_HW_ERROR;   /* no S7 record */
}

/*
** Non-blocking transfers: single-producer/single-consumer rings
*/

static uint8_t                      __jo_modem_hw_rx_ring[JO_MODEM_HW_RX_SIZE];
static uint8_t                      __jo_modem_hw_tx_ring[JO_MODEM_HW_TX_SIZE];
/* head = next write, tail = next read; free-running, masked on access */
static volatile uint32_t            __jo_modem_hw_rx_head, __jo_modem_hw_rx_tail;
static volatile uint32_t            __jo_modem_hw_tx_head, __jo_modem_hw_tx_tail;

typedef enum
{
    JO_MODEM_HW_OP_NONE = 0,
    JO_MODEM_HW_OP_COMMAND,         /* waiting for the final result of a command (or of nothing: async_wait) */
    JO_MODEM_HW_OP_HANGUP_DTR_LOW,  /* DTR held low (AT&D2 hangs up) */
    JO_MODEM_HW_OP_HANGUP_DTR_WAIT, /* DTR back up, waiting for DCD to fall */
    JO_MODEM_HW_OP_HANGUP_DRAIN,    /* waiting for the TX FIFO to empty */
    JO_MODEM_HW_OP_HANGUP_GUARD,    /* silence before "+++" (S12) */
    JO_MODEM_HW_OP_HANGUP_ESCAPE    /* "+++" sent, waiting for OK */
}                                   jo_modem_hw_op;

typedef struct
{
    jo_modem_hw_op                  op;
    bool                            has_deadline;
    unsigned int                    deadline;   /* VBLANK count when the current phase times out */
    char                            line[JO_MODEM_HW_LINE_MAX];
    int                             line_len;
    bool                            dialing;    /* the command is a dial (ATD): a bare OK is not its result */
}                                   jo_modem_hw_async_state;

static jo_modem_hw_async_state      __jo_modem_hw_async;

void                                jo_modem_hw_async_reset(void)
{
    __jo_modem_hw_rx_head = __jo_modem_hw_rx_tail = 0;
    __jo_modem_hw_tx_head = __jo_modem_hw_tx_tail = 0;
}

int                                 jo_modem_hw_async_rx_available(void)
{
    return (int)(__jo_modem_hw_rx_head - __jo_modem_hw_rx_tail);
}

int                                 jo_modem_hw_async_tx_pending(void)
{
    return (int)(__jo_modem_hw_tx_head - __jo_modem_hw_tx_tail);
}

int                                 jo_modem_hw_async_tx_free(void)
{
    return JO_MODEM_HW_TX_SIZE - jo_modem_hw_async_tx_pending();
}

static int                          jo_modem_hw_ring_write(const uint8_t *data, int len)
{
    int                             n = 0;
    uint32_t                        head = __jo_modem_hw_tx_head;

    while (n < len && (head - __jo_modem_hw_tx_tail) < JO_MODEM_HW_TX_SIZE)
        __jo_modem_hw_tx_ring[head++ & (JO_MODEM_HW_TX_SIZE - 1)] = data[n++];
    __jo_modem_hw_tx_head = head;   /* publish after the bytes are stored */
    return n;
}

int                                 jo_modem_hw_async_write(const uint8_t *data, int len)
{
    if (!data)
        return 0;

    /* no data during a hang-up (the +++ fallback needs silence) */
    if (__jo_modem_hw_async.op >= JO_MODEM_HW_OP_HANGUP_DTR_LOW)
        return 0;

    return jo_modem_hw_ring_write(data, len);
}

int                                 jo_modem_hw_async_read(uint8_t *buf, int max_len)
{
    int                             n = 0;
    uint32_t                        tail = __jo_modem_hw_rx_tail;

    if (!buf)
        return 0;

    while (n < max_len && tail != __jo_modem_hw_rx_head)
    {
        buf[n++] = __jo_modem_hw_rx_ring[tail++ & (JO_MODEM_HW_RX_SIZE - 1)];
    }

    __jo_modem_hw_rx_tail = tail;

    return n;
}

int                                 jo_modem_hw_service(const jo_modem_hw_uart * const uart)
{
    int                             status = 0;
    int                             reads = 0;
    uint32_t                        head = __jo_modem_hw_rx_head;
    uint8_t                         lsr = jo_modem_hw_reg_read(uart, JO_MODEM_HW_LSR);
    uint8_t                         msr;

    /* RX: drain the FIFO while the ring has room (the modem keeps the rest) */
    while ((lsr & JO_MODEM_HW_LSR_DR) && reads < JO_MODEM_HW_SERVICE_RX_MAX)
    {
        if ((head - __jo_modem_hw_rx_tail) >= JO_MODEM_HW_RX_SIZE)
        {
            status |= JO_MODEM_HW_SERVICE_RX_FULL;
            break;
        }

        if (lsr & JO_MODEM_HW_LSR_ERRORS)
            status |= JO_MODEM_HW_SERVICE_LINE_ERROR;

        __jo_modem_hw_rx_ring[head++ & (JO_MODEM_HW_RX_SIZE - 1)] = jo_modem_hw_reg_read(uart, JO_MODEM_HW_RBR);
        ++reads;
        lsr = jo_modem_hw_reg_read(uart, JO_MODEM_HW_LSR);
    }

    if (reads)
    {
        __jo_modem_hw_rx_head = head;
        status |= JO_MODEM_HW_SERVICE_RX;
    }

    msr = jo_modem_hw_reg_read(uart, JO_MODEM_HW_MSR);

    if (!(msr & JO_MODEM_HW_MSR_DCD))
        status |= JO_MODEM_HW_SERVICE_NO_CARRIER;

    /* TX: one burst of up to 16 bytes into the empty FIFO, if CTS allows */
    if (__jo_modem_hw_tx_head != __jo_modem_hw_tx_tail && (lsr & JO_MODEM_HW_LSR_THRE))
    {
        if (!(msr & JO_MODEM_HW_MSR_CTS))
        {
            status |= JO_MODEM_HW_SERVICE_CTS_LOW;
        }
        else
        {
            uint32_t tail = __jo_modem_hw_tx_tail;
            int n = 0;
            while (n < JO_MODEM_HW_FIFO_DEPTH && tail != __jo_modem_hw_tx_head)
            {
                jo_modem_hw_reg_write(uart, JO_MODEM_HW_THR, __jo_modem_hw_tx_ring[tail++ & (JO_MODEM_HW_TX_SIZE - 1)]);
                ++n;
            }
            __jo_modem_hw_tx_tail = tail;
            status |= JO_MODEM_HW_SERVICE_TX;
        }
    }

    return status;
}

/*
** Non-blocking commands
*/

static unsigned int                 jo_modem_hw_now(void)
{
    return jo_core_get_vblank_count();
}

static void                         jo_modem_hw_set_deadline(const unsigned int frames)
{
    __jo_modem_hw_async.has_deadline = frames > 0;
    __jo_modem_hw_async.deadline = jo_modem_hw_now() + frames;
}

/* true once the deadline is reached (wrap-safe); never without a deadline */
static bool                         jo_modem_hw_expired(void)
{
    return __jo_modem_hw_async.has_deadline && (int)(jo_modem_hw_now() - __jo_modem_hw_async.deadline) >= 0;
}

/* ~100 ms DTR low: the firmware samples DTR every 10 ms and hangs up after S25 (50 ms) */
static unsigned int                 jo_modem_hw_dtr_frames(void)
{
    return (unsigned int)(jo_core_get_refresh_rate() / 10 + 1);
}

/* S12 guard time (1 s) plus a margin */
static unsigned int                 jo_modem_hw_guard_frames(void)
{
    return (unsigned int)(jo_core_get_refresh_rate() * 5 / 4);
}

static void                         jo_modem_hw_discard_rx(void)
{
    __jo_modem_hw_rx_tail = __jo_modem_hw_rx_head;
    __jo_modem_hw_async.line_len = 0;
}

/* Consume received bytes up to and including the first final result line;
 * bytes after it (e.g. data behind CONNECT) stay in the RX ring */
static jo_modem_hw_result           jo_modem_hw_read_result(void)
{
    uint32_t                        tail = __jo_modem_hw_rx_tail;
    jo_modem_hw_result              result = JO_MODEM_HW_IN_PROGRESS;
    char                            c;

    while (tail != __jo_modem_hw_rx_head)
    {
        c = (char)__jo_modem_hw_rx_ring[tail++ & (JO_MODEM_HW_RX_SIZE - 1)];

        if (c == '\r' || c == '\n')
        {
            if (__jo_modem_hw_async.line_len > 0)
            {
                __jo_modem_hw_async.line[__jo_modem_hw_async.line_len] = '\0';
                __jo_modem_hw_async.line_len = 0;

                result = jo_modem_hw_parse_line(__jo_modem_hw_async.line);
                /* a real modem never answers OK to ATD (only with a trailing ';'), but Yabause's
                   NetLink emulation sends OK right away, then CONNECT or NO ANSWER later */

                if (result == JO_MODEM_HW_OK && __jo_modem_hw_async.dialing)
                    result = JO_MODEM_HW_UNKNOWN;

                if (result != JO_MODEM_HW_UNKNOWN)
                    break;

                result = JO_MODEM_HW_IN_PROGRESS;   /* echo or information line */
            }
        }
        else if (__jo_modem_hw_async.line_len < JO_MODEM_HW_LINE_MAX - 1)
        {
            __jo_modem_hw_async.line[__jo_modem_hw_async.line_len++] = c;
        }
    }

    __jo_modem_hw_rx_tail = tail;

    return result;
}

/* Queue "<cmd>\r" (or nothing) and wait for the final result */
static bool                         jo_modem_hw_start_command(const char * const cmd, const unsigned int timeout_frames)
{
    int                             len = cmd ? jo_strlen(cmd) : 0;

    if (cmd && jo_modem_hw_async_tx_free() < len + 1)
        return false;

    jo_modem_hw_discard_rx();
    jo_modem_hw_response_clear();
    __jo_modem_hw_async.op = JO_MODEM_HW_OP_COMMAND;
    __jo_modem_hw_async.dialing = cmd && jo_modem_hw_is_dial(cmd);

    if (cmd)
    {
        jo_modem_hw_ring_write((const uint8_t *)cmd, len);
        jo_modem_hw_ring_write((const uint8_t *)JO_MODEM_HW_CR, sizeof(JO_MODEM_HW_CR) - 1);
    }

    jo_modem_hw_set_deadline(timeout_frames);

    return true;
}

bool                                jo_modem_hw_async_busy(void)
{
    return __jo_modem_hw_async.op != JO_MODEM_HW_OP_NONE;
}

bool                                jo_modem_hw_async_command(const char * const cmd, const unsigned int timeout_frames)
{
    if (!cmd || jo_modem_hw_async_busy())
        return false;

    return jo_modem_hw_start_command(cmd, timeout_frames);
}

bool                                jo_modem_hw_async_dial(const char * const number, const unsigned int timeout_frames)
{
    char                            cmd[JO_MODEM_HW_LINE_MAX];

    if (!jo_modem_hw_build_dial(cmd, sizeof(cmd), number))
        return false;

    return jo_modem_hw_async_command(cmd, timeout_frames);
}

bool                                jo_modem_hw_async_wait(const unsigned int timeout_frames)
{
    if (jo_modem_hw_async_busy())
        return false;

    return jo_modem_hw_start_command(JO_NULL, timeout_frames);
}

bool                                jo_modem_hw_async_cancel(void)
{
    if (__jo_modem_hw_async.op != JO_MODEM_HW_OP_COMMAND)
        return false;

    /* any character aborts a dial or ATA; the result line then ends the command */
    return jo_modem_hw_ring_write((const uint8_t *)JO_MODEM_HW_CR, sizeof(JO_MODEM_HW_CR) - 1) == 1;
}

void                                jo_modem_hw_async_abort(void)
{
    __jo_modem_hw_async.op = JO_MODEM_HW_OP_NONE;
}

bool                                jo_modem_hw_async_hangup(const jo_modem_hw_uart * const uart)
{
    if (jo_modem_hw_async_busy())
        return false;

    __jo_modem_hw_tx_tail = __jo_modem_hw_tx_head;   /* drop queued data */

    if (!jo_modem_hw_carrier_detected(uart))
        return jo_modem_hw_start_command(JO_MODEM_HW_CMD_HANGUP, JO_MODEM_HW_ASYNC_HANGUP_FRAMES);   /* already in command mode */

    jo_modem_hw_set_dtr(uart, false);   /* with AT&D2 (default) the modem hangs up */
    __jo_modem_hw_async.op = JO_MODEM_HW_OP_HANGUP_DTR_LOW;
    jo_modem_hw_set_deadline(jo_modem_hw_dtr_frames());

    return true;
}

/* End the operation with ATH0 (confirms command mode, discards the hang-up's result line) */
static jo_modem_hw_result           jo_modem_hw_finish_hangup(void)
{
    __jo_modem_hw_async.op = JO_MODEM_HW_OP_NONE;

    if (!jo_modem_hw_start_command(JO_MODEM_HW_CMD_HANGUP, JO_MODEM_HW_ASYNC_HANGUP_FRAMES))
        return JO_MODEM_HW_ERROR;

    return JO_MODEM_HW_IN_PROGRESS;
}

jo_modem_hw_result                  jo_modem_hw_async_poll(const jo_modem_hw_uart * const uart)
{
    jo_modem_hw_result              result;

    if (__jo_modem_hw_async.op == JO_MODEM_HW_OP_NONE)
        return JO_MODEM_HW_UNKNOWN;

    jo_modem_hw_service(uart);

    switch (__jo_modem_hw_async.op)
    {
        case JO_MODEM_HW_OP_COMMAND:
            result = jo_modem_hw_read_result();

            if (result != JO_MODEM_HW_IN_PROGRESS)
            {
                __jo_modem_hw_async.op = JO_MODEM_HW_OP_NONE;
                return result;
            }

            break;

        case JO_MODEM_HW_OP_HANGUP_DTR_LOW:
            if (jo_modem_hw_expired())
            {
                jo_modem_hw_set_dtr(uart, true);
                __jo_modem_hw_async.op = JO_MODEM_HW_OP_HANGUP_DTR_WAIT;
                jo_modem_hw_set_deadline(JO_MODEM_HW_ASYNC_HANGUP_FRAMES);
            }

            return JO_MODEM_HW_IN_PROGRESS;

        case JO_MODEM_HW_OP_HANGUP_DTR_WAIT:
            if (!jo_modem_hw_carrier_detected(uart))
                return jo_modem_hw_finish_hangup();

            if (jo_modem_hw_expired())
            {
                /* DTR ignored (AT&D0): fall back to the +++ escape */
                __jo_modem_hw_async.op = JO_MODEM_HW_OP_HANGUP_DRAIN;
                jo_modem_hw_set_deadline(JO_MODEM_HW_ASYNC_HANGUP_FRAMES);
            }

            return JO_MODEM_HW_IN_PROGRESS;

        case JO_MODEM_HW_OP_HANGUP_DRAIN:
            /* the guard time starts once the modem has read the last byte */
            if (jo_modem_hw_tx_ready(uart))
            {
                __jo_modem_hw_async.op = JO_MODEM_HW_OP_HANGUP_GUARD;
                jo_modem_hw_set_deadline(jo_modem_hw_guard_frames());
            }
            else if (jo_modem_hw_expired())
            {
                __jo_modem_hw_async.op = JO_MODEM_HW_OP_NONE;
                return JO_MODEM_HW_TIMEOUT_ERROR;
            }

            return JO_MODEM_HW_IN_PROGRESS;

        case JO_MODEM_HW_OP_HANGUP_GUARD:
            /* after the guard time, "+++" in one burst into the empty FIFO (else retry next frame) */
            if (jo_modem_hw_expired() && jo_modem_hw_write_burst(uart, (const uint8_t *)JO_MODEM_HW_CMD_ESCAPE, sizeof(JO_MODEM_HW_CMD_ESCAPE) - 1, false) == sizeof(JO_MODEM_HW_CMD_ESCAPE) - 1)
            {
                jo_modem_hw_discard_rx();
                __jo_modem_hw_async.op = JO_MODEM_HW_OP_HANGUP_ESCAPE;
                /* the modem answers OK after another guard time of silence */
                jo_modem_hw_set_deadline(jo_modem_hw_guard_frames() + JO_MODEM_HW_ASYNC_HANGUP_FRAMES);
            }

            return JO_MODEM_HW_IN_PROGRESS;

        case JO_MODEM_HW_OP_HANGUP_ESCAPE:
            result = jo_modem_hw_read_result();

            if (result != JO_MODEM_HW_IN_PROGRESS)
                return jo_modem_hw_finish_hangup();   /* OK (escaped) or NO CARRIER (line dropped) */

            break;

        default:
            __jo_modem_hw_async.op = JO_MODEM_HW_OP_NONE;
            return JO_MODEM_HW_ERROR;
    }

    if (jo_modem_hw_expired())
    {
        __jo_modem_hw_async.op = JO_MODEM_HW_OP_NONE;
        return JO_MODEM_HW_TIMEOUT_ERROR;
    }

    return JO_MODEM_HW_IN_PROGRESS;
}

/*
** END OF FILE
*/
