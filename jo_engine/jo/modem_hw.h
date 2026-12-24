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

/** @file modem_hw.h
 *  @author Rudger, Farkus, port by Slinga (with Claude)
 *
 *  @brief Saturn modem, low level: the UART, AT commands and the modem's program loader
 *
 *  Works with both Saturn modems: the NetLink (US, 28.8 kbps) and the Sega Saturn Modem
 *  (Japan, HSS-0127, 14.4 kbps). Most games should use the high level API in jo/modem.h instead;
 *  this header is for programs that need the modem itself: any AT command, the UART registers,
 *  blocking transfers, or running a program on the modem's controller.
 *
 *  The modem exposes a 16550-compatible UART on the A-bus (cartridge slot). Its controller
 *  (Rockwell L39, an R65C19) answers Hayes AT commands over that UART.
 *
 *  Two Saturn quirks, both handled here:
 *  1. The modem is powered through the SMPC (EnableNetlink): call jo_modem_hw_power_on() before
 *     any register access.
 *  2. After each register read or write, 0xFF must be written to 0x2582503D (purpose unknown,
 *     required on real hardware). jo_modem_hw_reg_read() and jo_modem_hw_reg_write() do it.
 *
 *  Sources:
 *  - Yabause/Kronos netlink.c (register map, AT command handling)
 *  - CyberWarriorX (Theo Berkau), SegaXtreme "Yabause Netlink Code" (SMPC enable, quirk address)
 *  - SegaXtreme "NetLink ROM dumps" thread (controller and hardware details)
 *
 *  @bug Interrupt-driven operation (SCU external interrupt 12) is not wired up: call
 *       jo_modem_hw_service() (or jo_modem_hw_async_poll()) from a per-frame callback
 */

#ifndef __JO_MODEM_HW_H__
# define __JO_MODEM_HW_H__

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
** AT commands
**
** Every command the NetLink firmware parses, from the command table of the dumped controller ROM
** (letters at $141D, 36 records at $1441, then the &, %, \, *, - and " sub-tables). The command
** names and the argument ranges come from that table. The meanings come from the handler where
** the decompilation makes it clear; [R] marks the standard Rockwell meaning of a command whose
** ROM argument range matches it, and [?] marks a command whose purpose is still unknown.
** * marks the commands this code sends.
**
** Basic commands
**   AT       * Attention: answers OK
**   A/         Repeat the last command line (no AT, no CR)
**   ATA      * Answer an incoming call now
**   ATBn       0-1: CCITT or Bell modulation at 300/1200 bps [R]
**   ATCn       Only C1 accepted (carrier always on); C0 gives ERROR
**   ATD<n>   * Dial. ATDT tone, ATDP pulse, ATDL redial the last number, ';' returns to command mode;
**              any character sent while dialing aborts it
**   ATEn     * 0-1: command echo off/on
**   ATFn       0-19: accepted and ignored
**   ATHn     * 0: hang up (go on hook), 1: off hook
**   ATIn       0-8: identification. 0 highest rate (28800), 1 ROM checksum, 2 ROM test, 3 "INVENTEC",
**              4 "SEGA NetLink Adapter MP1.00", 5 country, 6 capabilities, 7 unknown, 8 build date
**   ATLn       0-3: speaker volume [R]
**   ATMn       0-3: speaker off, on until carrier, always on, on after dialing until carrier [R]
**   ATNn       0-1: handshake only at the S37 rate, or automode (falls back to slower modulations) [R]
**   ATOn       0-1: back to online data mode after +++; 1 retrains first [R]
**   ATP        Pulse dialing by default
**   ATQn       0-1: result codes on/off
**   ATSr=v   * Set S-register r; ATSr? reads it. AT=v and AT? use the last S-register named
**   ATT        Tone dialing by default
**   ATVn     * 0-1: numeric/text result codes
**   ATWn     * 0-2: CONNECT reports the serial (DTE) rate (0), adds protocol lines (1), or
**              reports the phone-line rate (2)
**   ATXn     * 0-4: result code set and dial tone/busy detection. X3: extended result codes, no
**              dial tone wait; X4: waits for a dial tone, reports NO DIALTONE and BUSY
**   ATYn       0-1: long space disconnect off/on [R]
**   ATZn     * 0-1: reset to stored profile 0 or 1
**   AT!        Undocumented [?] (bank 2 routine at $65BC)
**   AT#CID=n   Caller ID: 0 off, 1 formatted, 2 unformatted; #CID? reads it [R]
**   AT+MS      Modulation select; AT+H enables the Rockwell protocol interface [R]
**   AT)Mn      0-2: cellular power level adjustment [R]
**   AT@Mn      0-30: initial cellular transmit level [R]
**   AT:En      0-1: compromise equalizer on/off [R]
**   AT"?       Undocumented: prints 8 bytes from internal RAM $00E3 when enabled [?]
**
** & commands
**   AT&C1    * DCD follows the carrier (&C0: DCD always on)
**   AT&Dn    * 0-3: what dropping DTR for longer than S25 does: 0 ignore, 1 back to command mode,
**              2 hang up (default), 3 hang up and reset (ATZ). The action also depends on &Q
**              (table $5ACD in the ROM)
**   AT&Fn      0-1: restore the factory profile
**   AT&Gn      0-2: guard tone off, 550 Hz, 1800 Hz [R]
**   AT&Jn      0-1: telephone jack type [R]
**   AT&L0      Dial-up line only (leased line not supported) [R]
**   AT&Kn    * 0-6: flow control. 0 off, 3 RTS/CTS, 4 XON/XOFF [R]
**   AT&Mn      0-3: asynchronous or synchronous mode (same handler as &Q) [R]
**   AT&Pn      0-3: pulse dialing make/break ratio [R]
**   AT&Qn    * 0-6: async/sync and error control mode. 5 (default): buffered, error-correcting,
**              the UART rate is independent of the line rate
**   AT&Rn      0-1: CTS follows RTS, or CTS always on [R]
**   AT&Sn      0-1: DSR always on, or DSR follows the call [R]
**   AT&Tn      0-8: test modes (loopbacks) [R]
**   AT&V       Show the active and stored profiles
**   AT&Wn      0-1: save the active profile to NVRAM as profile 0 or 1
**   AT&Xn      0-2: synchronous transmit clock source [R]
**   AT&Yn      0-1: profile loaded at power-on
**   AT&Zn=x    0-3: store phone number x in slot n (dial it with ATDS=n) [R]
**
** \ commands (error control)
**   AT\An      0-3: MNP maximum block size (64, 128, 192, 256 bytes) [R]
**   AT\Bn      1-9: send a break of n x 100 ms [R]
**   AT\Gn      0-1: modem-to-modem XON/XOFF flow control off/on [R]
**   AT\Jn      0-1: adjust the UART rate to the line rate off/on [R]
**   AT\Kn      0-5: how a break from the Saturn is handled [R]
**   AT\Ln      0-1: MNP stream or block mode [R]
**   AT\Nn      0-5: error control mode (normal, direct, MNP reliable, V.42/MNP auto, ...) [R]
**   AT\Vn      0-1: single line CONNECT message off/on [R]
**
** % commands
**   AT%Cn      0-3: data compression (MNP 5 and V.42bis) [R]
**   AT%En      0-3: line quality monitor and auto retrain or fallback [R]
**   AT%L       Report the received line signal level [R]
**   AT%Qn      0-1: report the line signal quality [R]
**   AT%T...    Factory tests: %TT (tone test), %TL, %TH1, %TCB [?]
**   AT%%n      0-3: sets bits 6-7 of S31, next to the W bits [?]
**   AT%!aa[mmvv] Undocumented: print data-pump register $06aa in hex; with mmvv, first write
**              (old & mm) | vv to it
**   AT%7, AT%8 Plug and Play serial number / vendor and product id [R]
**
** * commands
**   AT*B       Show the blacklisted numbers [R]
**   AT*D       Show the delayed numbers [R]
**   AT*Hn      0-2: link negotiation speed [R]
**   AT*NCn     Country select [R]
**   AT*Zn      0-1: undocumented [?]
**   AT**     * Undocumented S-record loader (see jo_modem_hw_run_program())
**
** - commands
**   AT-B, AT-U Undocumented: each sets a flag, ERROR in some modes [?]
**   AT-Cn      0-3: data calling tone [R]
**   AT-Kn      0-2: MNP extended services (V.42 LAP-M to MNP 10 conversion) [R]
**   AT-Mn      Undocumented [?]
**   AT-Qn      0-1: fall back to 2400 (V.22bis) or 300 bps off/on [R]
**   AT-SDR=n   Distinctive ring; AT-SEC=n link protection [R]
**
**   +++      * Escape from a call to command mode (S12 guard time of silence before and after)
**
** S-registers used here:
**   S0   Rings before auto-answer (0 = never)
**   S2   Escape character (128 or more disables the +++ escape)
**   S7   Seconds to wait for a carrier after dialing (50)
**   S12  +++ guard time, in 1/50 s (1 s)
**   S25  DTR drop time, in 1/100 s (50 ms)
**
** Final result codes (text / ATV0 number): OK 0, CONNECT 1 (or CONNECT <rate>), RING 2,
** NO CARRIER 3, ERROR 4, NO DIALTONE 6, BUSY 7, NO ANSWER 8, DELAYED 24, BLACKLISTED 32, +FCERROR 34
*/

/*
** AT command and reply strings
*/

/* Commands (without the final CR) */
#define JO_MODEM_HW_CMD_ATTENTION           "AT"        /* answers OK */
#define JO_MODEM_HW_CMD_RESET               "ATZ"       /* reset to the stored profile */
#define JO_MODEM_HW_CMD_ECHO_OFF            "ATE0"
#define JO_MODEM_HW_CMD_TEXT_RESULTS        "ATV1"
#define JO_MODEM_HW_CMD_EXTENDED_RESULTS    "ATX3"      /* extended result codes, no dial tone wait */
#define JO_MODEM_HW_CMD_FLOW_RTS_CTS        "AT&K3"
#define JO_MODEM_HW_CMD_NO_AUTO_ANSWER      "ATS0=0"
#define JO_MODEM_HW_CMD_CONNECT_LINE_RATE   "ATW2"      /* CONNECT reports the phone-line rate */
#define JO_MODEM_HW_CMD_ANSWER              "ATA"
#define JO_MODEM_HW_CMD_HANGUP              "ATH0"
#define JO_MODEM_HW_CMD_DIAL                "ATDT"      /* followed by the number */
#define JO_MODEM_HW_CMD_DIAL_BLIND          "ATX3DT"    /* dial without waiting for a dial tone */
#define JO_MODEM_HW_CMD_DIAL_WAIT_TONE      "ATX4DT"    /* wait for a dial tone, report NO DIALTONE */
#define JO_MODEM_HW_CMD_LOADER              "AT**"      /* S-record loader (jo_modem_hw_run_program()) */
#define JO_MODEM_HW_CMD_ESCAPE              "+++"       /* back to command mode, between guard times */
#define JO_MODEM_HW_CR                      "\r"
#define JO_MODEM_HW_CRLF                    "\r\n"

/* Reply lines (each matched as the start of a line) */
#define JO_MODEM_HW_REPLY_OK                "OK"
#define JO_MODEM_HW_REPLY_CONNECT           "CONNECT"   /* may be followed by " <rate>" */
#define JO_MODEM_HW_REPLY_NO_CARRIER        "NO CARRIER"
#define JO_MODEM_HW_REPLY_ERROR             "ERROR"
#define JO_MODEM_HW_REPLY_FAX_ERROR         "+FCERROR"
#define JO_MODEM_HW_REPLY_NO_DIALTONE       "NO DIALTONE"
#define JO_MODEM_HW_REPLY_BUSY              "BUSY"
#define JO_MODEM_HW_REPLY_NO_ANSWER         "NO ANSWER"
#define JO_MODEM_HW_REPLY_RING              "RING"
#define JO_MODEM_HW_REPLY_DELAYED           "DELAYED"
#define JO_MODEM_HW_REPLY_BLACKLISTED       "BLACKLISTED"
#define JO_MODEM_HW_REPLY_LOADER            "Download"  /* AT** loader: "Download initiated .." */

/*
** UART
*/

/** @brief UART instance: register base address and stride */
typedef struct
{
    /** @brief Register base address (0x25895001 or 0x04895001) */
    uint32_t                        base;
    /** @brief Bytes between registers (4) */
    uint32_t                        stride;
}                                   jo_modem_hw_uart;

/* Register indices */
#define JO_MODEM_HW_RBR  0   /* Receive Buffer (read)           */
#define JO_MODEM_HW_THR  0   /* Transmit Holding (write)        */
#define JO_MODEM_HW_DLL  0   /* Divisor Latch Low (DLAB=1)      */
#define JO_MODEM_HW_IER  1   /* Interrupt Enable                */
#define JO_MODEM_HW_DLM  1   /* Divisor Latch High (DLAB=1)     */
#define JO_MODEM_HW_IIR  2   /* Interrupt Identification (read) */
#define JO_MODEM_HW_FCR  2   /* FIFO Control (write)            */
#define JO_MODEM_HW_LCR  3   /* Line Control                    */
#define JO_MODEM_HW_MCR  4   /* Modem Control                   */
#define JO_MODEM_HW_LSR  5   /* Line Status                     */
#define JO_MODEM_HW_MSR  6   /* Modem Status                    */
#define JO_MODEM_HW_SCR  7   /* Scratch                         */

/* IER */
#define JO_MODEM_HW_IER_RDA   0x01  /* RX data available / FIFO character timeout */
#define JO_MODEM_HW_IER_THRE  0x02  /* TX holding register (FIFO) empty */
#define JO_MODEM_HW_IER_RLS   0x04  /* Receiver line status */
#define JO_MODEM_HW_IER_MS    0x08  /* Modem status (CTS/DSR/RI/DCD change) */

/* IIR */
#define JO_MODEM_HW_IIR_NOINT    0x01  /* No interrupt pending */
#define JO_MODEM_HW_IIR_ID_MASK  0x0E
#define JO_MODEM_HW_IIR_MS       0x00  /* Modem status */
#define JO_MODEM_HW_IIR_THRE     0x02  /* TX FIFO empty */
#define JO_MODEM_HW_IIR_RDA      0x04  /* RX data at trigger level */
#define JO_MODEM_HW_IIR_RLS      0x06  /* Receiver line status */
#define JO_MODEM_HW_IIR_TIMEOUT  0x0C  /* RX character timeout (FIFO mode) */

/* FCR */
#define JO_MODEM_HW_FCR_ENABLE   0x01  /* Enable FIFOs (16550A mode) */
#define JO_MODEM_HW_FCR_RXRESET  0x02  /* Reset RX FIFO */
#define JO_MODEM_HW_FCR_TXRESET  0x04  /* Reset TX FIFO */
#define JO_MODEM_HW_FCR_TRIG_1   0x00  /* RX interrupt trigger level */
#define JO_MODEM_HW_FCR_TRIG_4   0x40
#define JO_MODEM_HW_FCR_TRIG_8   0x80
#define JO_MODEM_HW_FCR_TRIG_14  0xC0
#define JO_MODEM_HW_FCR_INIT     (JO_MODEM_HW_FCR_ENABLE | JO_MODEM_HW_FCR_RXRESET | JO_MODEM_HW_FCR_TXRESET)

/* LCR */
#define JO_MODEM_HW_LCR_WLS0  0x01  /* Word length select bit 0 */
#define JO_MODEM_HW_LCR_WLS1  0x02  /* Word length select bit 1 */
#define JO_MODEM_HW_LCR_STB   0x04  /* Stop bits (0 = 1, 1 = 2) */
#define JO_MODEM_HW_LCR_PEN   0x08  /* Parity enable */
#define JO_MODEM_HW_LCR_EPS   0x10  /* Even parity select */
#define JO_MODEM_HW_LCR_BRK   0x40  /* Break control */
#define JO_MODEM_HW_LCR_DLAB  0x80  /* Divisor latch access */
#define JO_MODEM_HW_LCR_8N1   (JO_MODEM_HW_LCR_WLS0 | JO_MODEM_HW_LCR_WLS1)

/* MCR */
#define JO_MODEM_HW_MCR_DTR   0x01  /* Data Terminal Ready */
#define JO_MODEM_HW_MCR_RTS   0x02  /* Request To Send: the modem only feeds the RX FIFO while it is set (AT&K3) */
#define JO_MODEM_HW_MCR_OUT1  0x04
#define JO_MODEM_HW_MCR_OUT2  0x08  /* Enables interrupts */
#define JO_MODEM_HW_MCR_LOOP  0x10  /* Loopback */

/* LSR */
#define JO_MODEM_HW_LSR_DR    0x01  /* Data ready */
#define JO_MODEM_HW_LSR_OE    0x02  /* Overrun error */
#define JO_MODEM_HW_LSR_PE    0x04  /* Parity error */
#define JO_MODEM_HW_LSR_FE    0x08  /* Framing error */
#define JO_MODEM_HW_LSR_BI    0x10  /* Break */
#define JO_MODEM_HW_LSR_THRE  0x20  /* TX FIFO empty */
#define JO_MODEM_HW_LSR_TEMT  0x40  /* Transmitter empty */
#define JO_MODEM_HW_LSR_ERR   0x80  /* Error in FIFO */
#define JO_MODEM_HW_LSR_ERRORS (JO_MODEM_HW_LSR_OE | JO_MODEM_HW_LSR_PE | JO_MODEM_HW_LSR_FE | JO_MODEM_HW_LSR_BI)

/* MSR (driven by the modem firmware) */
#define JO_MODEM_HW_MSR_DCTS  0x01  /* Delta CTS */
#define JO_MODEM_HW_MSR_DDSR  0x02  /* Delta DSR */
#define JO_MODEM_HW_MSR_TERI  0x04  /* Trailing edge RI */
#define JO_MODEM_HW_MSR_DDCD  0x08  /* Delta DCD */
/* Clear To Send (AT&K3): low when 362 bytes are queued for the line, high again below 150 */
#define JO_MODEM_HW_MSR_CTS   0x10
#define JO_MODEM_HW_MSR_DSR   0x20  /* Data Set Ready */
#define JO_MODEM_HW_MSR_RI    0x40  /* Ring Indicator */
#define JO_MODEM_HW_MSR_DCD   0x80  /* Data Carrier Detect (follows the carrier, AT&C1) */

/** @brief Depth of the TX and RX FIFOs (16550A mode) */
#define JO_MODEM_HW_FIFO_DEPTH  16

/*
** Divisors (1.8432 MHz reference). The firmware only knows these values and paces its emulated
** UART with them: any other value is treated as 2400 bps. In the default buffered mode (AT&Q5)
** the UART rate is independent of the phone-line rate.
*/
#define JO_MODEM_HW_DIVISOR_300      384
#define JO_MODEM_HW_DIVISOR_600      192
#define JO_MODEM_HW_DIVISOR_1200      96
#define JO_MODEM_HW_DIVISOR_2400      48
#define JO_MODEM_HW_DIVISOR_4800      24
#define JO_MODEM_HW_DIVISOR_7200      16
#define JO_MODEM_HW_DIVISOR_9600      12
#define JO_MODEM_HW_DIVISOR_12800      9
#define JO_MODEM_HW_DIVISOR_14400      8
#define JO_MODEM_HW_DIVISOR_19200      6
#define JO_MODEM_HW_DIVISOR_28800      4
#define JO_MODEM_HW_DIVISOR_38400      3
#define JO_MODEM_HW_DIVISOR_57600      2
#define JO_MODEM_HW_DIVISOR_115200     1

/*
** Timeouts of the blocking functions, in polling loops (not frames)
*/
#define JO_MODEM_HW_TIMEOUT        2000000   /* standard command timeout */
#define JO_MODEM_HW_TIMEOUT_LONG   5000000   /* hang-up, carrier drop */
#define JO_MODEM_HW_TIMEOUT_DIAL  60000000   /* dialing: the modem itself waits S7 = 50 s */

/** @brief Longest command or result line */
#define JO_MODEM_HW_LINE_MAX        128
/** @brief Size of the buffer that keeps every line of the last reply (jo_modem_hw_get_response()) */
#define JO_MODEM_HW_RESPONSE_MAX    1024

/** @brief Result of a command (the final result line of the modem) */
typedef enum
{
    JO_MODEM_HW_OK = 0,
    JO_MODEM_HW_ERROR,
    JO_MODEM_HW_TIMEOUT_ERROR,
    JO_MODEM_HW_CONNECT,
    JO_MODEM_HW_NO_CARRIER,
    JO_MODEM_HW_BUSY,
    JO_MODEM_HW_NO_DIALTONE,
    JO_MODEM_HW_NO_ANSWER,
    JO_MODEM_HW_RING,
    /** @brief Not a final result line (echo, CARRIER/PROTOCOL/COMPRESSION, ATI text...) */
    JO_MODEM_HW_UNKNOWN,
    /** @brief Dial refused: too soon after failed attempts */
    JO_MODEM_HW_DELAYED,
    /** @brief Dial refused: number blacklisted */
    JO_MODEM_HW_BLACKLISTED,
    /** @brief jo_modem_hw_async_poll(): the operation is still running */
    JO_MODEM_HW_IN_PROGRESS
}                                   jo_modem_hw_result;

/*
** Power and detection
*/

/** @brief Power the modem on through the SMPC (off first, for a clean restart), then wait for its controller to boot
 *  @remarks Blocks about 0.7 s. Restarting the modem drops any call.
 */
void                                jo_modem_hw_power_on(void);

/** @brief Power the modem off through the SMPC */
void                                jo_modem_hw_power_off(void);

/** @brief Look for the modem's UART at its two known addresses (the modem must be powered on)
 *  @param uart Filled in when found
 *  @return true if found
 */
bool                                jo_modem_hw_detect(jo_modem_hw_uart * const uart);

/*
** UART access
*/

/** @brief Read a UART register (with the Saturn post-access write) */
uint8_t                             jo_modem_hw_reg_read(const jo_modem_hw_uart * const uart, const int reg);

/** @brief Write a UART register (with the Saturn post-access write) */
void                                jo_modem_hw_reg_write(const jo_modem_hw_uart * const uart, const int reg, const uint8_t value);

/** @brief Set up the UART: 8N1, FIFOs on, DTR, RTS and OUT2 up, interrupts off
 *  @param uart The UART found by jo_modem_hw_detect()
 *  @param divisor JO_MODEM_HW_DIVISOR_*, or 0 to keep the current rate
 */
void                                jo_modem_hw_uart_init(const jo_modem_hw_uart * const uart, const uint16_t divisor);

/** @brief Change the UART rate (JO_MODEM_HW_DIVISOR_*): the firmware follows the divisor the Saturn writes */
void                                jo_modem_hw_set_divisor(const jo_modem_hw_uart * const uart, const uint16_t divisor);

/** @brief True if the TX FIFO is empty */
bool                                jo_modem_hw_tx_ready(const jo_modem_hw_uart * const uart);

/** @brief True if a received byte is waiting */
bool                                jo_modem_hw_rx_ready(const jo_modem_hw_uart * const uart);

/** @brief Discard every received byte waiting in the RX FIFO */
void                                jo_modem_hw_flush_rx(const jo_modem_hw_uart * const uart);

/** @brief Send one byte (blocking, with a timeout)
 *  @return false on timeout
 */
bool                                jo_modem_hw_putc(const jo_modem_hw_uart * const uart, const uint8_t c);

/** @brief Send a string (blocking)
 *  @return false on timeout
 */
bool                                jo_modem_hw_puts(const jo_modem_hw_uart * const uart, const char *str);

/** @brief Receive one byte (blocking)
 *  @param uart The UART found by jo_modem_hw_detect()
 *  @param timeout Polling loops
 *  @return The byte (0-255), or -1 on timeout
 */
int                                 jo_modem_hw_getc(const jo_modem_hw_uart * const uart, uint32_t timeout);

/** @brief Write up to JO_MODEM_HW_FIFO_DEPTH bytes into the TX FIFO if it is empty (never waits)
 *  @param uart The UART found by jo_modem_hw_detect()
 *  @param data Bytes to send
 *  @param len Number of bytes
 *  @param check_cts Write nothing while the modem holds CTS low (AT&K3 flow control)
 *  @return Bytes written (0 if the FIFO was busy or CTS was low)
 */
int                                 jo_modem_hw_write_burst(const jo_modem_hw_uart * const uart, const uint8_t *data, int len, const bool check_cts);

/** @brief Set DTR (RTS and OUT2 stay on). With AT&D2 (default), a DTR drop longer than S25 (50 ms) hangs up.
 *  @remarks Keep RTS on: the modem resets its host interface when DTR and RTS are both low.
 */
void                                jo_modem_hw_set_dtr(const jo_modem_hw_uart * const uart, const bool on);

/** @brief True while the modem asserts DCD (carrier present, AT&C1) */
bool                                jo_modem_hw_carrier_detected(const jo_modem_hw_uart * const uart);

/** @brief True while the modem asserts CTS (it can take more data, AT&K3) */
bool                                jo_modem_hw_clear_to_send(const jo_modem_hw_uart * const uart);

/*
** Blocking modem functions
*/

/** @brief Set up the UART at the given rate, let the controller settle, then check that it answers AT
 *  @param uart The UART found by jo_modem_hw_detect()
 *  @param divisor JO_MODEM_HW_DIVISOR_* (JO_MODEM_HW_DIVISOR_14400 works with both modems)
 *  @return JO_MODEM_HW_OK if the modem answered
 */
jo_modem_hw_result                  jo_modem_hw_probe(const jo_modem_hw_uart * const uart, const uint16_t divisor);

/** @brief Send any AT command (without the trailing CR) and wait for its final result
 *  @param uart The UART found by jo_modem_hw_detect()
 *  @param cmd e.g. "ATI3", "AT&V", "ATS0?"
 *  @param timeout Polling loops without a byte before giving up (JO_MODEM_HW_TIMEOUT)
 *  @return The final result; every line of the reply is in jo_modem_hw_get_response()
 */
jo_modem_hw_result                  jo_modem_hw_command(const jo_modem_hw_uart * const uart, const char * const cmd, const uint32_t timeout);

/** @brief Dial (ATDT<number>) and wait for the result (JO_MODEM_HW_CONNECT on success) */
jo_modem_hw_result                  jo_modem_hw_dial(const jo_modem_hw_uart * const uart, const char * const number, const uint32_t timeout);

/** @brief Escape from a call to command mode: S12 guard time, "+++", guard time again
 *  @remarks Does nothing useful if S2 >= 128 (escape disabled)
 */
void                                jo_modem_hw_escape(const jo_modem_hw_uart * const uart);

/** @brief Hang up: drops DTR for ~100 ms (AT&D2), falls back to the +++ escape if the carrier stays up, then ATH0 */
jo_modem_hw_result                  jo_modem_hw_hangup(const jo_modem_hw_uart * const uart);

/** @brief Send data (blocking): fills the TX FIFO in bursts, waiting for CTS between them
 *  @return Bytes sent (less than len on timeout)
 */
int                                 jo_modem_hw_send(const jo_modem_hw_uart * const uart, const uint8_t *data, int len);

/** @brief Every line of the last reply, separated by '\n' (e.g. "Rockwell...\nOK") */
const char                          *jo_modem_hw_get_response(void);

/** @brief Rate from the last CONNECT line (0 if none). ATW2 makes it the phone-line rate. */
unsigned int                        jo_modem_hw_get_connect_rate(void);

/** @brief Upload and run a program on the modem's controller with the firmware's undocumented AT** S-record loader
 *  @param uart The UART found by jo_modem_hw_detect()
 *  @param records S-record lines, without line ends: S3 data records, then one S7 record
 *  @param count Number of records
 *  @return JO_MODEM_HW_OK once the S7 record is sent (the controller then jumps to the first record's address),
 *          JO_MODEM_HW_ERROR if AT** is refused (during a call, or the line isn't 8N1),
 *          JO_MODEM_HW_TIMEOUT_ERROR if the loader stops answering
 *  @remarks Blocking, command mode only. The loader copies S3 records to the controller's RAM and answers '.'
 *           per record. The program must use NMOS 6502 opcodes only: the R65C19 reuses several 65C02 encodings.
 *           After the jump, the program owns the UART: talk to it with the functions above.
 */
jo_modem_hw_result                  jo_modem_hw_run_program(const jo_modem_hw_uart * const uart, const char * const * const records, const int count);

/*
** Non-blocking transfers
**
** jo_modem_hw_async_write() and jo_modem_hw_async_read() only touch RAM ring buffers and never wait.
** jo_modem_hw_service() moves data between the rings and the UART: call it at least once per frame.
** Each call drains the RX FIFO and sends at most one 16-byte burst (about 960 bytes/s at 60 calls
** per second). If the RX ring is full it stops reading: the modem keeps the rest, nothing is lost.
*/

#ifndef JO_MODEM_HW_RX_SIZE
# define JO_MODEM_HW_RX_SIZE   1024      /* bytes, power of two */
#endif
#ifndef JO_MODEM_HW_TX_SIZE
# define JO_MODEM_HW_TX_SIZE   1024      /* bytes, power of two */
#endif

/* jo_modem_hw_service() status bits */
#define JO_MODEM_HW_SERVICE_RX           0x01  /* received at least one byte */
#define JO_MODEM_HW_SERVICE_TX           0x02  /* wrote at least one byte */
#define JO_MODEM_HW_SERVICE_LINE_ERROR   0x04  /* overrun/parity/framing/break seen */
#define JO_MODEM_HW_SERVICE_RX_FULL      0x08  /* RX ring full, data left in the modem */
#define JO_MODEM_HW_SERVICE_CTS_LOW      0x10  /* TX pending but the modem holds CTS low */
#define JO_MODEM_HW_SERVICE_NO_CARRIER   0x20  /* DCD is low */

/** @brief Empty both rings (does not touch the UART) */
void                                jo_modem_hw_async_reset(void);

/** @brief Move data between the UART and the rings. Never blocks.
 *  @return JO_MODEM_HW_SERVICE_* bits
 */
int                                 jo_modem_hw_service(const jo_modem_hw_uart * const uart);

/** @brief Queue bytes for sending
 *  @return Bytes queued (may be less than len)
 */
int                                 jo_modem_hw_async_write(const uint8_t *data, int len);

/** @brief Take received bytes
 *  @return Bytes copied (0 if none)
 */
int                                 jo_modem_hw_async_read(uint8_t *buf, int max_len);

/** @brief Bytes waiting in the RX ring */
int                                 jo_modem_hw_async_rx_available(void);

/** @brief Bytes still waiting in the TX ring */
int                                 jo_modem_hw_async_tx_pending(void);

/** @brief Free space in the TX ring */
int                                 jo_modem_hw_async_tx_free(void);

/*
** Non-blocking commands
**
** One operation at a time. Start it, then call jo_modem_hw_async_poll() once per frame (it calls
** jo_modem_hw_service() itself) until it returns something other than JO_MODEM_HW_IN_PROGRESS.
** Timeouts are in frames; 0 means no timeout (the modem's own limits still apply, e.g. S7 for a dial).
** Starting an operation discards unread received bytes. After JO_MODEM_HW_CONNECT, data that came
** right behind the CONNECT line stays in the RX ring.
*/

/** @brief Start any AT command (without the trailing CR)
 *  @return false if another operation is running or the TX ring is full
 */
bool                                jo_modem_hw_async_command(const char * const cmd, const unsigned int timeout_frames);

/** @brief Start dialing (ATDT<number>) */
bool                                jo_modem_hw_async_dial(const char * const number, const unsigned int timeout_frames);

/** @brief Wait for a final result line without sending anything (e.g. RING for an incoming call) */
bool                                jo_modem_hw_async_wait(const unsigned int timeout_frames);

/** @brief Abort a dial or ATA in progress: the modem stops when it receives any character.
 *         Keep polling: the command then ends with NO CARRIER (or OK).
 *  @return false if no command is running
 */
bool                                jo_modem_hw_async_cancel(void);

/** @brief Stop the running operation without telling the modem (e.g. stop a jo_modem_hw_async_wait()) */
void                                jo_modem_hw_async_abort(void);

/** @brief Start hanging up: DTR drop (AT&D2), wait for DCD to fall, ATH0; falls back to "+++" and ATH0
 *         if the carrier stays up (AT&D0). Queued TX data is dropped and jo_modem_hw_async_write() refuses
 *         data while it runs.
 *  @return false if another operation is running
 */
bool                                jo_modem_hw_async_hangup(const jo_modem_hw_uart * const uart);

/** @brief True while an operation is running */
bool                                jo_modem_hw_async_busy(void);

/** @brief Advance the running operation
 *  @return JO_MODEM_HW_IN_PROGRESS while it runs, then its final result (once); JO_MODEM_HW_UNKNOWN when nothing runs
 */
jo_modem_hw_result                  jo_modem_hw_async_poll(const jo_modem_hw_uart * const uart);

#ifdef __cplusplus
}
#endif

#endif /* !__JO_MODEM_HW_H__ */

/*
** END OF FILE
*/
